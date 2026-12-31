#!/usr/bin/env python3
"""
Headless Full-ELF End-to-End Integration Test (Renode + real server --mock-mixer).

Boots the deck as it ships inside Renode: the USB bootloader, with the exact
STM32F411CE FreeRTOS app (`client.bin`) packed, signed (test key) and installed
in its slot, from the full image a release ships (sim/renode/deck_firmware.py,
tools/firmware/full_image.py). The bootloader starts the app on trial, so it
must feed the bootloader's 8 s watchdog throughout, and confirm itself. Bridges its
emulated USART1 to `server --mock-mixer`, drives real encoder detents and pushbutton
presses over `EmbrPanelBridge.cs`, and verifies:
  1. FreeRTOS boot + ST7789VW SPI1/DMA2 initial render, at the panel size the
     board's spec.h declares (Renode's frame headers must advertise it too)
  2. Handshake (`CLIENT_HELLO` -> `SERVER_HELLO` -> Snapshot) + PC13 LED solid ON
  3. Knob 2 turn -> `SET_DEVICE_VOLUME` received by server
  4. Knob 2 push -> `SET_DEVICE_MUTE` received by server
  5. Settings mode Backlight adjustment -> real TIM2_CH2 PWM duty drops 100% -> 70%
  6. Mode cycling across all 5 modes with distinct RGB565 framebuffers
  7. Long-press Knob 1 -> Display Sleep (0% PWM + all-black screen) & Wake (70% PWM)

Then boots the deck again on USB-C: `EmbrUsbOtgFs.cs` (Embr) models the
STM32 OTG_FS controller and the computer on the other end of the cable, which
enumerates the deck, opens its serial port and suspends and resumes the bus:
  8. The firmware picks USB, and the emulated computer configures the CDC device
  9. Suspended while idle (before any app opened the port), then opened -> synced
 10. Suspended (computer asleep) for longer than the server's heartbeat timeout,
     then resumed -> the deck says hello again and resyncs
"""

import argparse
import hashlib
import subprocess
import sys
import tempfile
import time
from pathlib import Path

# Import the shared board_spec module without leaving __pycache__/ in the tree.
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/board"))
from board_spec import DEFAULT_BOARD, read_display_spec  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent))
import deck_firmware  # noqa: E402
from run_ports import ANY_PORT, RENODE, SERVER, Listening, uart_socket_script  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from embr_paths import import_embr, renode_path_add  # noqa: E402

import_embr()
from embr.emulator import own_settings  # noqa: E402
from embr.e2e import (  # noqa: E402
    PanelClient,
    Processes,
    RenodeClock,
    TcpRelay,
    UsbHostControl,
    find_renode,
    save_rgb565_ppm,
    wait_until,
)

# Panel geometry; set from the board's spec.h by configure_geometry().
LCD_W = 0
LCD_H = 0
FRAME_BYTES = 0
HEADER_STRIP_BYTES = 0


def configure_geometry(repo: Path, board: str) -> None:
    """Take the panel size from src/board_spec/include/vmxdeck/board/spec.h."""
    global LCD_W, LCD_H, FRAME_BYTES, HEADER_STRIP_BYTES
    spec = read_display_spec(repo, board)
    LCD_W, LCD_H = spec.width, spec.height
    FRAME_BYTES = spec.frame_bytes
    HEADER_STRIP_BYTES = LCD_W * spec.strip_height * 2


def header_hash(fb: bytes) -> str:
    """Hash Strip 0 (top 24 rows: mode pill + index badge), invariant to peak animations."""
    return hashlib.sha256(fb[:HEADER_STRIP_BYTES]).hexdigest()


def frame_hash(fb: bytes) -> str:
    return hashlib.sha256(fb).hexdigest()


#: Seconds a new header must hold before a check trusts it: the bridge can send a frame mid-redraw, so a slow host can show
#: a half-drawn header that is merely "new" (EmbrPanelBridge.cs, wait_stable()).
QUIET_S = 0.6


#: The bars on the last Diagnostics page (s_drawDiagPageCpu() in client_ui.c): where they start, what is right of them,
#: and the colour of the last one, the whole load (VMXDECK_COL_GREEN).
BAR_X, RIGHT_OF_BAR, LOAD_COLOR = 176, 74, 0x3693


def load_percent(fb: bytes) -> int:
    """The CPU load that the page shows, from the length of its bar; -1 if there is no such bar."""
    full = LCD_W - RIGHT_OF_BAR - BAR_X
    filled = -1
    for y in range(LCD_H):
        start = 2 * (y * LCD_W + BAR_X)
        row = [int.from_bytes(fb[i:i + 2], "little") for i in range(start, start + 2 * full, 2)]
        if LOAD_COLOR in row:
            filled = row.count(LOAD_COLOR)
    return 100 * filled // full if filled >= 0 else -1


def wait_virtual(clock: RenodeClock, virtual_s: float) -> None:
    """Wait for @p virtual_s of emulated time (falling back to wall time)."""
    start = clock.now()
    if start is None:
        time.sleep(virtual_s)
        return
    wait_until(lambda: (clock.now() or start) - start >= virtual_s, virtual_s + 10.0, clock=clock)


def log_machine_state(run: Processes, board: str) -> None:
    """Asks Renode what the panel really got and where the CPUs are; the
    answers land in its log tail. Tells a firmware that never drew from a
    test that never saw it."""
    renode = run.by_name.get("renode")
    if renode is None or renode.poll() is not None or renode.stdin is None:
        return
    esp32 = board.startswith("esp32")
    panel = f"sysbus.{'spi2' if esp32 else 'spi1'}.panel"
    asks = [f"{panel} {ask}" for ask in ("IsDisplayOn", "GetPixelsWritten", "GetNonBlackPixels")]
    asks += ["sysbus.cpu PC"] + (["sysbus.cpu1 PC"] if esp32 else [])
    try:
        for ask in asks:
            renode.stdin.write(ask + "\n")
        renode.stdin.flush()
    except (OSError, ValueError):
        return
    time.sleep(3.0)


def start_renode(run: Processes, repo: Path, renode_bin: str, script: str, settings: Path) -> None:
    """Renode as "renode" in @p run, with settings of its own in @p settings, so that runs can go
    side by side (embr.emulator.own_settings())."""
    run.start("renode", [renode_bin, *own_settings(settings), "--disable-xwt", "--console", "-e", script])


def run_usb_phase(repo: Path, renode_bin: str, firmware: str, server_path: Path, work: Path) -> bool:
    """Checks 8-10: the deck on USB-C, and the computer suspending the bus."""
    # Wall-clock time on the server, against the deck's pings every 500 ms of
    # emulated time: the session holds while the emulator runs above 1/12 of
    # real time (CI runners manage about 1/3), and check 10 sees it drop.
    heartbeat_ms = 6000
    run = Processes(repo)
    relay: TcpRelay | None = None
    usb = None
    clock: RenodeClock | None = None
    ok = False

    def count(substr: str) -> int:
        return run.count("server", substr)

    try:
        # A short heartbeat timeout, so the host drops the session while the
        # computer sleeps, as it does on a real laptop.
        run.start("server", [
            str(server_path), "--mock-mixer", "--tcp", "0", "--bind", "127.0.0.1",
            "--heartbeatTimeout", str(heartbeat_ms),
        ])
        srv_port = Listening(SERVER).follow(run, "server").wait("LISTENING", 15.0)
        assert srv_port, "server failed to bind"
        resc = (
            f"{renode_path_add()}; {firmware}; $usbDataPort={ANY_PORT}; $usbCmdPort={ANY_PORT}; "
            "include @sim/renode/vmxdeck_client_usb.resc"
        )
        start_renode(run, repo, renode_bin, resc, work / "renode-usb")
        clock = RenodeClock(run, "renode")
        ports = Listening(RENODE).follow(run, "renode")
        cmd_port, data_port = ports.wait("EmbrUsbCommand", 60.0), ports.wait("EmbrUsbData", 5.0)
        assert cmd_port and data_port, "Renode USB ports failed to bind"
        usb = UsbHostControl(cmd_port)
        relay = TcpRelay(srv_port, data_port)

        # 8. The firmware finds the OTG_FS core (CID) and enumerates.
        assert wait_until(lambda: usb.send("state")["configured"], 30.0, clock=clock), (
            "the deck never got configured over USB"
        )
        print("[e2e] PASS 8/10: the deck chose USB-C; the emulated computer configured its CDC device", flush=True)

        # 9. macOS suspends an idle device that no app has open; opening the
        #    port later wakes the bus and sets DTR, and the deck must answer.
        relay.start()
        assert usb.send("suspend")["suspended"]
        time.sleep(1.0)
        assert not usb.send("open")["suspended"], "opening the port did not wake the bus"
        assert wait_until(lambda: usb.send("state")["dtr"], 10.0, clock=clock), "the deck never accepted DTR"
        assert wait_until(lambda: count("TX SNAPSHOT") >= 1, 20.0, clock=clock), (
            "no snapshot after opening a port the computer had suspended while idle"
        )
        print("[e2e] PASS 9/10: Idle USB suspend, then the app opens the port -> deck syncs", flush=True)

        # 10. The computer sleeps for longer than the heartbeat timeout (the
        #     host drops the session), then wakes: the deck must resync. The
        #     server's timeout is the host's time, so this wait is too.
        assert usb.send("suspend")["suspended"]
        assert wait_until(lambda: count("Client session closed") >= 1, heartbeat_ms / 1000.0 + 15.0), (
            "the server never dropped the session while the computer slept"
        )
        assert not usb.send("resume")["suspended"]
        assert wait_until(lambda: count("TX SNAPSHOT") >= 2, 20.0, clock=clock), "no resync after the computer woke"
        print("[e2e] PASS 10/10: Computer sleep (USB suspend) past the heartbeat, then wake -> deck resyncs", flush=True)
        print(f"[e2e] Emulator speed: {clock.speed()}", flush=True)
        ok = True
        return True
    except AssertionError as ex:
        print(f"[e2e] FAIL (USB): {ex}", file=sys.stderr, flush=True)
        return False
    finally:
        if not ok:
            if clock is not None:
                print(f"\n[e2e] Emulator speed: {clock.speed()}", file=sys.stderr)
            for title in ("server", "renode"):
                if run.tail(title):
                    print(f"\n--- {title} log tail (USB phase) ---", file=sys.stderr)
                    for line in run.tail(title):
                        print(line, file=sys.stderr)
        if relay is not None:
            relay.stop()
        if usb is not None:
            usb.close()
        run.stop_all()


def main() -> int:
    repo = Path(__file__).resolve().parent.parent.parent
    parser = argparse.ArgumentParser(description="Headless Renode E2E test for the deck (bootloader + client)")
    parser.add_argument("--client-bin", default=None,
                        help="The deck's app, packed into the bootloader's slot")
    parser.add_argument("--server", default=str(repo / "build/host-debug/src/server/server"))
    parser.add_argument("--capture-dir", default="", help="Optional directory to dump PPM frames of all 5 modes")
    parser.add_argument("--board", default=DEFAULT_BOARD,
                        choices=sorted(deck_firmware.boards.NAMES),
                        help="Board package whose spec.h and flash map drive the test")
    parser.add_argument("--usb-only", action="store_true", help="Run only the USB-C checks (8-10)")
    parser.add_argument("--bootloader-elf", default=None)
    parser.add_argument("--fwtool", default=str(deck_firmware.DEFAULT_FWTOOL))
    args = parser.parse_args()
    configure_geometry(repo, args.board)

    capture_dir = Path(args.capture_dir) if args.capture_dir else None
    if capture_dir:
        capture_dir.mkdir(parents=True, exist_ok=True)

    server_path = Path(args.server).resolve()
    work = tempfile.TemporaryDirectory(prefix="vmxdeck-e2e-")
    fwtool = Path(args.fwtool)
    client_bin = (
        Path(args.client_bin) if args.client_bin else deck_firmware.default_client_bin(args.board, "debug")
    )
    bootloader_elf = (
        Path(args.bootloader_elf) if args.bootloader_elf else deck_firmware.default_bootloader_elf(args.board, "debug")
    )
    absent = deck_firmware.missing(fwtool, client_bin, bootloader_elf, board=args.board)
    if absent:
        print(f"[e2e] ERROR: {deck_firmware.not_found(absent, args.board)}", file=sys.stderr)
        return 1
    firmware = deck_firmware.renode_vars(fwtool, client_bin, bootloader_elf, Path(work.name), board=args.board)
    print(f"[e2e] Board {args.board}: the bootloader, with {client_bin.name} in its slot", flush=True)
    if not server_path.is_file():
        print(f"[e2e] ERROR: server binary not found: {server_path}", file=sys.stderr)
        return 1

    renode_bin = find_renode(repo)
    if args.usb_only:
        return 0 if run_usb_phase(repo, renode_bin, firmware, server_path, Path(work.name)) else 1
    run = Processes(repo)

    def has_log(substr: str) -> bool:
        return run.count("server", substr) > 0

    relay: TcpRelay | None = None
    panel = None
    passed = False
    clock: RenodeClock | None = None

    try:
        # 1. Start real host server with --mock-mixer
        run.start(
            "server",
            [
                str(server_path),
                "--mock-mixer",
                "--tcp", "0",
                "--bind", "127.0.0.1",
                "--peakSamplingPeriod", "200",
                "--heartbeatTimeout", "30000",
            ],
        )
        srv_port = Listening(SERVER).follow(run, "server").wait("LISTENING", 15.0)
        assert srv_port, "server failed to bind"

        # 2. Start Renode: the bootloader, which starts the client from its slot
        uart = uart_socket_script(Path(work.name), deck_firmware.boards.board(args.board).renode_uart)
        resc = (f"{renode_path_add()}; {firmware}; $uartResc=@{uart.as_posix()}; "
                "include @sim/renode/vmxdeck_client.resc")
        start_renode(run, repo, renode_bin, resc, Path(work.name) / "renode")
        renode = run.by_name["renode"]
        # Emulated time, for the log: how fast this host ran the machine.
        clock = RenodeClock(run, "renode")
        ports = Listening(RENODE).follow(run, "renode")
        panel_port, uart_port = ports.wait("EmbrPanelBridge", 60.0), ports.wait("EmbrUartSocket", 10.0)
        assert panel_port, "Renode panel bridge failed to bind"
        assert uart_port, "Renode UART socket failed to bind"
        relay = TcpRelay(srv_port, uart_port)

        panel = PanelClient("127.0.0.1", panel_port, LCD_W, LCD_H, clock=clock)

        # Wait for first frame from ST7789VW
        frame_ok = panel.wait_for(lambda n, led, bl, fb: n >= 1 and bl == 100, 25.0, "initial frame + 100% BL")
        assert panel.size_mismatch is None, (
            f"Renode panel sends {panel.size_mismatch[0]}x{panel.size_mismatch[1]} frames but "
            f"src/board_spec/include/vmxdeck/board/spec.h declares {LCD_W}x{LCD_H}: fix the .repl panel width/height"
        )
        assert frame_ok, "no initial frame"
        _, _, _, fb_wait = panel.snapshot()
        h_wait = hashlib.sha256(fb_wait).hexdigest()
        print(f"[e2e] PASS 1/10: the client booted FreeRTOS and rendered initial {LCD_W}x{LCD_H} frame (BL=100%)", flush=True)

        # 3. Connect USART1 relay -> server handshake & snapshot
        relay.start()
        wait_until(lambda: has_log("TX SNAPSHOT"), 20.0, clock=clock)
        assert has_log("TX SNAPSHOT"), f"Missing TX SNAPSHOT in server logs: {run.tail('server')}"
        assert panel.wait_for(
            lambda n, led, bl, fb: led and hashlib.sha256(fb).hexdigest() != h_wait,
            15.0,
            "synced Mixer List framebuffer + Status LED ON",
        )

        def led_steady() -> bool:
            """The LED blinks (half a second on) until the deck is ready for input."""
            for _ in range(14):
                if not panel.snapshot()[1]:
                    return False
                wait_virtual(clock, 0.05)
            return True

        assert wait_until(led_steady, 15.0, clock=clock), "the deck never got ready (its Status LED kept blinking)"
        wait_virtual(clock, 0.25)  # Allow all strips + live peak bars to draw
        _, _, _, fb_mode1 = panel.snapshot()
        if capture_dir:
            save_rgb565_ppm(fb_mode1, LCD_W, LCD_H, capture_dir / "mode1_mixer.ppm")
        print("[e2e] PASS 2/10: CLIENT_HELLO -> SERVER_HELLO -> Snapshot synced (Status LED ON)", flush=True)

        # 4. Turn Encoder 2 (+5 detents) -> verify server receives SET_DEVICE_VOLUME
        panel.turn_encoder(2, 5)
        wait_until(lambda: has_log("SET_DEVICE_VOLUME"), 10.0, clock=clock)
        assert has_log("SET_DEVICE_VOLUME"), f"Missing SET_DEVICE_VOLUME in server logs: {run.tail('server', 10)}"
        print("[e2e] PASS 3/10: Encoder 2 rotation triggered real SET_DEVICE_VOLUME over USART1", flush=True)

        # 5. Push Encoder 2 -> verify server receives SET_DEVICE_MUTE
        panel.press_button(2, virtual_ms=80)
        wait_until(lambda: has_log("SET_DEVICE_MUTE"), 12.0, clock=clock)
        assert has_log("SET_DEVICE_MUTE"), f"Missing SET_DEVICE_MUTE in server logs: {run.tail('server', 10)}"
        # Unmute cleanly so Focus/Fader captures look vibrant
        panel.press_button(2, virtual_ms=80)
        wait_until(lambda: has_log("muted=false"), 12.0, clock=clock)
        assert has_log("muted=false"), f"Missing unmute ACK in server logs: {run.tail('server', 10)}"
        print("[e2e] PASS 4/10: Encoder 2 pushbutton triggered real SET_DEVICE_MUTE over USART1", flush=True)

        # 6. Cycle through Modes 2, 3, 4 (and dim BL to 70%), and Mode 5 via Encoder 1 pushbutton
        mode_header_hashes = {header_hash(fb_mode1)}
        mode_full_hashes = {hashlib.sha256(fb_mode1).hexdigest()}

        # Mode 2: Focus Big VU
        panel.press_button(1, virtual_ms=80)
        assert panel.wait_stable(
            header_hash, lambda h: h not in mode_header_hashes, QUIET_S, 15.0,
            "Mode 2 (Focus Big VU) header transition",
        ), "Mode 2 (Focus Big VU) header never settled"
        wait_virtual(clock, 0.25)
        _, _, _, fb_mode2 = panel.snapshot()
        mode_header_hashes.add(header_hash(fb_mode2))
        h2 = hashlib.sha256(fb_mode2).hexdigest()
        assert h2 not in mode_full_hashes, "Mode 2 framebuffer identical to Mode 1"
        mode_full_hashes.add(h2)
        if capture_dir:
            save_rgb565_ppm(fb_mode2, LCD_W, LCD_H, capture_dir / "mode2_focus.ppm")

        # Mode 3: Console Fader Bank
        panel.press_button(1, virtual_ms=80)
        assert panel.wait_stable(
            header_hash, lambda h: h not in mode_header_hashes, QUIET_S, 15.0,
            "Mode 3 (Console Fader Bank) header transition",
        ), "Mode 3 (Console Fader Bank) header never settled"
        wait_virtual(clock, 0.25)
        _, _, _, fb_mode3 = panel.snapshot()
        mode_header_hashes.add(header_hash(fb_mode3))
        h3 = hashlib.sha256(fb_mode3).hexdigest()
        assert h3 not in mode_full_hashes, "Mode 3 framebuffer duplicate"
        mode_full_hashes.add(h3)
        if capture_dir:
            save_rgb565_ppm(fb_mode3, LCD_W, LCD_H, capture_dir / "mode3_faders.ppm")

        # Mode 4: Settings -> move K1 to Backlight (row 2), turn K2 (-3 -> 70%)
        panel.press_button(1, virtual_ms=80)
        assert panel.wait_stable(
            header_hash, lambda h: h not in mode_header_hashes, QUIET_S, 15.0,
            "Mode 4 (Settings) header transition",
        ), "Mode 4 (Settings) header never settled"
        wait_virtual(clock, 0.25)
        _, _, _, fb_settings_initial = panel.snapshot()
        h_settings_initial = frame_hash(fb_settings_initial)
        mode_header_hashes.add(header_hash(fb_settings_initial))

        panel.turn_encoder(1, 2)
        assert panel.wait_for(
            lambda n, led, bl, fb: frame_hash(fb) != h_settings_initial,
            10.0,
            "Settings cursor moved to Backlight row",
        )
        panel.turn_encoder(2, -3)
        assert panel.wait_for(lambda n, led, bl, fb: bl == 70, 15.0, "TIM2_CH2 PWM backlight == 70%")
        wait_virtual(clock, 0.25)
        _, _, _, fb_mode4 = panel.snapshot()
        h4 = hashlib.sha256(fb_mode4).hexdigest()
        assert h4 not in mode_full_hashes, "Mode 4 framebuffer duplicate"
        mode_full_hashes.add(h4)
        if capture_dir:
            save_rgb565_ppm(fb_mode4, LCD_W, LCD_H, capture_dir / "mode4_settings.ppm")
        print("[e2e] PASS 5/10: Settings Backlight adjusted real TIM2_CH2 PWM duty 100% -> 70%", flush=True)

        # Mode 5: Link Diagnostics
        panel.press_button(1, virtual_ms=80)
        assert panel.wait_stable(
            header_hash, lambda h: h not in mode_header_hashes, QUIET_S, 15.0,
            "Mode 5 (Link Diagnostics) header transition",
        ), "Mode 5 (Link Diagnostics) header never settled"
        wait_virtual(clock, 0.25)
        _, _, _, fb_mode5 = panel.snapshot()
        mode_header_hashes.add(header_hash(fb_mode5))
        h5 = hashlib.sha256(fb_mode5).hexdigest()
        assert h5 not in mode_full_hashes, "Mode 5 framebuffer duplicate"
        mode_full_hashes.add(h5)
        if capture_dir:
            save_rgb565_ppm(fb_mode5, LCD_W, LCD_H, capture_dir / "mode5_diag.ppm")

        # Its last page: each task's share of the processor. It is measured, so there is some load, and
        # the deck isn't busy all the time.
        panel.turn_encoder(1, 3)
        wait_virtual(clock, 6.0)
        _, _, _, fb_cpu = panel.snapshot()
        load = load_percent(fb_cpu)
        assert 0 < load < 95, f"Diagnostics page 4 shows a CPU load of {load} %"
        print(f"[e2e] CPU load with the Diagnostics page open: {load} %", flush=True)
        if capture_dir:
            save_rgb565_ppm(fb_cpu, LCD_W, LCD_H, capture_dir / "mode5_cpu.ppm")

        # The page after it: how quick the deck is. All the turns until here were timed.
        panel.turn_encoder(1, 1)
        wait_virtual(clock, 1.0)
        _, _, _, fb_perf = panel.snapshot()
        assert load_percent(fb_perf) != load, "Diagnostics page 5 never came"
        written = sum(fb_perf[i:i + 2] == LOAD_COLOR.to_bytes(2, "little") for i in range(0, len(fb_perf), 2))
        assert written > 60, "Diagnostics page 5 shows no delay from the knob to the screen"  # More than a dash
        if capture_dir:
            save_rgb565_ppm(fb_perf, LCD_W, LCD_H, capture_dir / "mode5_perf.ppm")
        print(f"[e2e] PASS 6/10: All 5 application modes rendered distinct {LCD_W}x{LCD_H} RGB565 frames", flush=True)

        # 7. Long-press Encoder 1 (>= 700ms virtual time) -> Display Sleep (0% BL + all black), then wake
        panel.press_button(1, virtual_ms=900)
        assert panel.wait_for(
            lambda n, led, bl, fb: bl == 0 and fb == bytes(FRAME_BYTES),
            15.0,
            "Display Sleep (BL=0% + all-black framebuffer)",
        )
        wait_virtual(clock, 0.25)
        panel.turn_encoder(1, 1)
        assert panel.wait_for(lambda n, led, bl, fb: bl == 70, 15.0, "Wake from Sleep (BL restored to 70%)")
        print("[e2e] PASS 7/10: Long-press Sleep (0% PWM + blackout) and Wake (70% PWM) verified!", flush=True)
        print(f"[e2e] Emulator speed: {clock.speed()}", flush=True)

        # The USB phase boots its own Renode: stop this one.
        relay.stop()
        panel.close()
        panel = None
        renode.terminate()
        renode.wait(timeout=10.0)
        if not run_usb_phase(repo, renode_bin, firmware, server_path, Path(work.name)):
            return 1
        print("\nALL 10 FULL-ELF RENODE E2E CHECKS PASSED!", flush=True)
        passed = True
        return 0
    finally:
        if not passed:
            if clock is not None:
                print(f"\n[e2e] Emulator speed: {clock.speed()}", file=sys.stderr)
            log_machine_state(run, args.board)
            for title in ("server", "renode"):
                if run.tail(title):
                    print(f"\n--- {title} log tail ---", file=sys.stderr)
                    for line in run.tail(title):
                        print(line, file=sys.stderr)
        if relay is not None:
            relay.stop()
        if panel is not None:
            panel.close()
        run.stop_all()


if __name__ == "__main__":
    raise SystemExit(main())
