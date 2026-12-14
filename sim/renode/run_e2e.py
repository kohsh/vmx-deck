#!/usr/bin/env python3
"""
Headless Full-ELF End-to-End Integration Test (Renode + real server --mock-mixer).

Boots the exact STM32F411CE FreeRTOS binary (`client.elf`) inside Renode, bridges its
emulated USART1 to `server --mock-mixer`, drives real encoder detents and pushbutton
presses over `EmbrPanelBridge.cs`, and verifies:
  1. FreeRTOS boot + ST7789VW SPI1/DMA2 initial render, at the panel size the
     board's spec.h declares (Renode's frame headers must advertise it too)
  2. Handshake (`CLIENT_HELLO` -> `SERVER_HELLO` -> Snapshot) + PC13 LED solid ON
  3. Knob 2 turn -> `SET_DEVICE_VOLUME` received by server
  4. Knob 1 push -> `SET_DEVICE_MUTE` received by server
  5. Mode cycling across all 5 modes with distinct RGB565 framebuffers
  6. Settings mode Backlight adjustment -> real TIM2_CH2 PWM duty drops 100% -> 70%
  7. Long-press Knob 2 -> Display Sleep (0% PWM + all-black screen) & Wake (70% PWM)

Then boots `client.elf` again with the deck on USB-C: `EmbrUsbOtgFs.cs` (Embr) models the
STM32 OTG_FS controller and the computer on the other end of the cable, which
enumerates the deck, opens its serial port and suspends and resumes the bus:
  8. The firmware picks USB, and the emulated computer configures the CDC device
  9. Suspended while idle (before any app opened the port), then opened -> synced
 10. Suspended (computer asleep) for longer than the server's heartbeat timeout,
     then resumed -> the deck says hello again and resyncs

With --via-bootloader the same ten checks run on the slot image instead:
client_slot.bin, packed and signed with the test key by embr_boot_tool, sits
in the bootloader's slot (load_bootloader_slot.resc), and the bootloader
starts it on trial. The app must then feed the bootloader's 8 s watchdog
throughout, and confirm itself.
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

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from embr_paths import import_embr, renode_path_add  # noqa: E402

import_embr()
from embr.e2e import (  # noqa: E402
    PanelClient,
    Processes,
    TcpRelay,
    UsbHostControl,
    find_renode,
    save_rgb565_ppm,
    wait_tcp,
    wait_until,
)

# Panel geometry; set from the board's spec.h by configure_geometry().
LCD_W = 0
LCD_H = 0
FRAME_BYTES = 0
HEADER_STRIP_BYTES = 0


def configure_geometry(repo: Path, board: str) -> None:
    """Take the panel size from src/client/boards/<board>/include/vmxdeck/board/spec.h."""
    global LCD_W, LCD_H, FRAME_BYTES, HEADER_STRIP_BYTES
    spec = read_display_spec(repo, board)
    LCD_W, LCD_H = spec.width, spec.height
    FRAME_BYTES = spec.frame_bytes
    HEADER_STRIP_BYTES = LCD_W * spec.strip_height * 2


# The slot's layout (Embr's boot_contract/slot_layout.h): the package header,
# then the state words (erased), then the body.
PACKAGE_HEADER_SIZE = 256
SLOT_BODY_OFFSET = 0x200
SLOT_LOAD_ADDRESS = "0x08010200"
DECK_BOARD_ID = "0x0F411B01"


def make_slot_image(fwtool: Path, slot_bin: Path, key: Path, out: Path) -> None:
    """Writes @p out: @p slot_bin packed and signed, laid out as the slot holds
    an installed app that hasn't confirmed yet."""
    package = out.with_suffix(".embr")
    subprocess.run(
        [str(fwtool), "pack", "--in", str(slot_bin), "--out", str(package), "--version", "0.0.1",
         "--key", str(key), "--key-id", "0", "--board-id", DECK_BOARD_ID,
         "--load-address", SLOT_LOAD_ADDRESS],
        check=True, stdout=subprocess.DEVNULL,
    )
    data = package.read_bytes()
    erased = b"\xff" * (SLOT_BODY_OFFSET - PACKAGE_HEADER_SIZE)
    out.write_bytes(data[:PACKAGE_HEADER_SIZE] + erased + data[PACKAGE_HEADER_SIZE:])


def header_hash(fb: bytes) -> str:
    """Hash Strip 0 (top 24 rows: mode pill + index badge), invariant to peak animations."""
    return hashlib.sha256(fb[:HEADER_STRIP_BYTES]).hexdigest()


def run_usb_phase(repo: Path, renode_bin: str, firmware: str, server_path: Path) -> bool:
    """Checks 8-10: the deck on USB-C, and the computer suspending the bus."""
    srv_port = 19020
    data_port = 19021
    cmd_port = 19022
    heartbeat_ms = 3000
    run = Processes(repo)
    relay = TcpRelay(srv_port, data_port)
    usb = None
    ok = False

    def count(substr: str) -> int:
        return run.count("server", substr)

    try:
        # A short heartbeat timeout, so the host drops the session while the
        # computer sleeps, as it does on a real laptop.
        run.start("server", [
            str(server_path), "--mock-mixer", "--tcp", str(srv_port), "--bind", "127.0.0.1",
            "--heartbeatTimeout", str(heartbeat_ms),
        ])
        assert wait_tcp("127.0.0.1", srv_port, 15.0), "server failed to bind"
        resc = (
            f"{renode_path_add()}; {firmware}; $usbDataPort={data_port}; $usbCmdPort={cmd_port}; "
            "include @sim/renode/vmxdeck_client_usb.resc"
        )
        run.start("renode", [renode_bin, "--disable-xwt", "--console", "-e", resc])
        assert wait_tcp("127.0.0.1", cmd_port, 60.0), "Renode USB command port failed to bind"
        usb = UsbHostControl(cmd_port)

        # 8. The firmware finds the OTG_FS core (CID) and enumerates.
        assert wait_until(lambda: usb.send("state")["configured"], 30.0), "the deck never got configured over USB"
        print("[e2e] PASS 8/10: client.elf chose USB-C; the emulated computer configured its CDC device", flush=True)

        # 9. macOS suspends an idle device that no app has open; opening the
        #    port later wakes the bus and sets DTR, and the deck must answer.
        relay.start()
        assert usb.send("suspend")["suspended"]
        time.sleep(1.0)
        assert not usb.send("open")["suspended"], "opening the port did not wake the bus"
        assert wait_until(lambda: usb.send("state")["dtr"], 10.0), "the deck never accepted DTR"
        assert wait_until(lambda: count("TX SNAPSHOT") >= 1, 20.0), (
            "no snapshot after opening a port the computer had suspended while idle"
        )
        print("[e2e] PASS 9/10: Idle USB suspend, then the app opens the port -> deck syncs", flush=True)

        # 10. The computer sleeps for longer than the heartbeat timeout (the
        #     host drops the session), then wakes: the deck must resync.
        assert usb.send("suspend")["suspended"]
        assert wait_until(lambda: count("Client session closed") >= 1, heartbeat_ms / 1000.0 + 15.0), (
            "the server never dropped the session while the computer slept"
        )
        assert not usb.send("resume")["suspended"]
        assert wait_until(lambda: count("TX SNAPSHOT") >= 2, 20.0), "no resync after the computer woke"
        print("[e2e] PASS 10/10: Computer sleep (USB suspend) past the heartbeat, then wake -> deck resyncs", flush=True)
        ok = True
        return True
    except AssertionError as ex:
        print(f"[e2e] FAIL (USB): {ex}", file=sys.stderr, flush=True)
        return False
    finally:
        if not ok:
            for title in ("server", "renode"):
                if run.tail(title):
                    print(f"\n--- {title} log tail (USB phase) ---", file=sys.stderr)
                    for line in run.tail(title):
                        print(line, file=sys.stderr)
        relay.stop()
        if usb is not None:
            usb.close()
        run.stop_all()


def main() -> int:
    repo = Path(__file__).resolve().parent.parent.parent
    parser = argparse.ArgumentParser(description="Headless Renode E2E test for client.elf")
    parser.add_argument("--elf", default=str(repo / "build/firmware-debug/src/client/client.elf"))
    parser.add_argument("--server", default=str(repo / "build/host-debug/src/server/server"))
    parser.add_argument("--capture-dir", default="", help="Optional directory to dump PPM frames of all 5 modes")
    parser.add_argument("--board", default=DEFAULT_BOARD, help="Board package whose spec.h sets the panel size")
    parser.add_argument("--usb-only", action="store_true", help="Run only the USB-C checks (8-10)")
    parser.add_argument("--via-bootloader", action="store_true",
                        help="Run client_slot.bin from the bootloader's slot instead of client.elf")
    parser.add_argument("--slot-bin", default=str(repo / "build/firmware-debug/src/client/client_slot.bin"))
    parser.add_argument("--bootloader-elf", default=str(
        repo / "build/firmware-debug/src/bootloader/firmware/bootloader/vmxdeck_bootloader.elf"))
    parser.add_argument("--fwtool", default=str(repo / "build/host-debug/_embr/src/boot/tool/embr_boot_tool"))
    args = parser.parse_args()
    configure_geometry(repo, args.board)

    capture_dir = Path(args.capture_dir) if args.capture_dir else None
    if capture_dir:
        capture_dir.mkdir(parents=True, exist_ok=True)

    elf_path = Path(args.elf).resolve()
    server_path = Path(args.server).resolve()
    work = tempfile.TemporaryDirectory(prefix="vmxdeck-e2e-")
    if args.via_bootloader:
        needed = [Path(args.slot_bin), Path(args.bootloader_elf), Path(args.fwtool)]
        missing = [p for p in needed if not p.is_file()]
        if missing:
            print(f"[e2e] ERROR: not found: {', '.join(map(str, missing))}", file=sys.stderr)
            return 1
        slot_image = Path(work.name) / "client_slot.img"
        make_slot_image(Path(args.fwtool), Path(args.slot_bin),
                        repo / "tests/bootloader/keys/test_signing_seed.hex", slot_image)
        elf_path = Path(args.bootloader_elf).resolve()
        firmware = (f"$elf=@{elf_path.as_posix()}; $slotImage=@{slot_image.as_posix()}; "
                    "$loader=@sim/renode/load_bootloader_slot.resc")
        print("[e2e] Running client_slot.bin from the bootloader's slot", flush=True)
    else:
        firmware = f"$elf=@{elf_path.as_posix()}"
    if not elf_path.is_file():
        print(f"[e2e] ERROR: ELF not found: {elf_path}", file=sys.stderr)
        return 1
    if not server_path.is_file():
        print(f"[e2e] ERROR: server binary not found: {server_path}", file=sys.stderr)
        return 1

    renode_bin = find_renode(repo)
    if args.usb_only:
        return 0 if run_usb_phase(repo, renode_bin, firmware, server_path) else 1
    srv_port = 19000
    uart_port = 19001
    panel_port = 9100

    run = Processes(repo)

    def has_log(substr: str) -> bool:
        return run.count("server", substr) > 0

    relay = TcpRelay(srv_port, uart_port)
    panel = None
    passed = False

    try:
        # 1. Start real host server with --mock-mixer
        run.start(
            "server",
            [
                str(server_path),
                "--mock-mixer",
                "--tcp", str(srv_port),
                "--bind", "127.0.0.1",
                "--peakSamplingPeriod", "200",
                "--heartbeatTimeout", "30000",
            ],
        )
        assert wait_tcp("127.0.0.1", srv_port, 15.0), "server failed to bind"

        # 2. Start Renode executing exact client.elf
        resc = f"{renode_path_add()}; {firmware}; $uartPort={uart_port}; include @sim/renode/vmxdeck_client.resc"
        renode = run.start("renode", [renode_bin, "--disable-xwt", "--console", "-e", resc])
        assert wait_tcp("127.0.0.1", panel_port, 60.0), "Renode panel bridge failed to bind"

        panel = PanelClient("127.0.0.1", panel_port, LCD_W, LCD_H)

        # Wait for first frame from ST7789VW
        frame_ok = panel.wait_for(lambda n, led, bl, fb: n >= 1 and bl == 100, 25.0, "initial frame + 100% BL")
        assert panel.size_mismatch is None, (
            f"Renode panel sends {panel.size_mismatch[0]}x{panel.size_mismatch[1]} frames but "
            f"{args.board}/include/vmxdeck/board/spec.h declares {LCD_W}x{LCD_H}: fix the .repl panel width/height"
        )
        assert frame_ok, "no initial frame"
        _, _, _, fb_wait = panel.snapshot()
        h_wait = hashlib.sha256(fb_wait).hexdigest()
        print(f"[e2e] PASS 1/10: client.elf booted FreeRTOS and rendered initial {LCD_W}x{LCD_H} frame (BL=100%)", flush=True)

        # 3. Connect USART1 relay -> server handshake & snapshot
        relay.start()
        deadline = time.monotonic() + 20.0
        while time.monotonic() < deadline and not has_log("TX SNAPSHOT"):
            time.sleep(0.05)
        assert has_log("TX SNAPSHOT"), f"Missing TX SNAPSHOT in server logs: {run.tail('server')}"
        assert panel.wait_for(
            lambda n, led, bl, fb: led and hashlib.sha256(fb).hexdigest() != h_wait,
            15.0,
            "synced Mixer List framebuffer + PC13 LED ON",
        )
        time.sleep(0.5)  # Allow live peak bars to draw
        _, _, _, fb_mode1 = panel.snapshot()
        if capture_dir:
            save_rgb565_ppm(fb_mode1, LCD_W, LCD_H, capture_dir / "mode1_mixer.ppm")
        print("[e2e] PASS 2/10: CLIENT_HELLO -> SERVER_HELLO -> Snapshot synced (PC13 LED ON)", flush=True)

        # 4. Turn Encoder 2 (+5 detents) -> verify server receives SET_DEVICE_VOLUME
        panel.turn_encoder(2, 5)
        deadline = time.monotonic() + 10.0
        while time.monotonic() < deadline and not has_log("SET_DEVICE_VOLUME"):
            time.sleep(0.05)
        assert has_log("SET_DEVICE_VOLUME"), f"Missing SET_DEVICE_VOLUME in server logs: {run.tail('server', 10)}"
        print("[e2e] PASS 3/10: Encoder 2 rotation triggered real SET_DEVICE_VOLUME over USART1", flush=True)

        # 5. Push Encoder 2 -> verify server receives SET_DEVICE_MUTE
        panel.press_button(2, virtual_ms=80)
        deadline = time.monotonic() + 12.0
        while time.monotonic() < deadline and not has_log("SET_DEVICE_MUTE"):
            time.sleep(0.05)
        assert has_log("SET_DEVICE_MUTE"), f"Missing SET_DEVICE_MUTE in server logs: {run.tail('server', 10)}"
        # Unmute cleanly so Focus/Fader captures look vibrant
        panel.press_button(2, virtual_ms=80)
        deadline = time.monotonic() + 12.0
        while time.monotonic() < deadline and not has_log("muted=false"):
            time.sleep(0.05)
        assert has_log("muted=false"), f"Missing unmute ACK in server logs: {run.tail('server', 10)}"
        print("[e2e] PASS 4/10: Encoder 2 pushbutton triggered real SET_DEVICE_MUTE over USART1", flush=True)

        # 6. Cycle through Modes 2, 3, 4 (and dim BL to 70%), and Mode 5 via Encoder 1 pushbutton
        mode_header_hashes = {header_hash(fb_mode1)}
        mode_full_hashes = {hashlib.sha256(fb_mode1).hexdigest()}

        # Mode 2: Focus Big VU
        panel.press_button(1, virtual_ms=80)
        assert panel.wait_for(
            lambda n, led, bl, fb: header_hash(fb) not in mode_header_hashes,
            15.0,
            "Mode 2 (Focus Big VU) header transition",
        )
        time.sleep(0.4)
        _, _, _, fb_mode2 = panel.snapshot()
        mode_header_hashes.add(header_hash(fb_mode2))
        h2 = hashlib.sha256(fb_mode2).hexdigest()
        assert h2 not in mode_full_hashes, "Mode 2 framebuffer identical to Mode 1"
        mode_full_hashes.add(h2)
        if capture_dir:
            save_rgb565_ppm(fb_mode2, LCD_W, LCD_H, capture_dir / "mode2_focus.ppm")

        # Mode 3: Console Fader Bank
        panel.press_button(1, virtual_ms=80)
        assert panel.wait_for(
            lambda n, led, bl, fb: header_hash(fb) not in mode_header_hashes,
            15.0,
            "Mode 3 (Console Fader Bank) header transition",
        )
        time.sleep(0.4)
        _, _, _, fb_mode3 = panel.snapshot()
        mode_header_hashes.add(header_hash(fb_mode3))
        h3 = hashlib.sha256(fb_mode3).hexdigest()
        assert h3 not in mode_full_hashes, "Mode 3 framebuffer duplicate"
        mode_full_hashes.add(h3)
        if capture_dir:
            save_rgb565_ppm(fb_mode3, LCD_W, LCD_H, capture_dir / "mode3_faders.ppm")

        # Mode 4: Settings -> move K1 to Backlight (row 2), turn K2 (-3 -> 70%)
        panel.press_button(1, virtual_ms=80)
        assert panel.wait_for(
            lambda n, led, bl, fb: header_hash(fb) not in mode_header_hashes,
            15.0,
            "Mode 4 (Settings) header transition",
        )
        time.sleep(0.4)
        _, _, _, fb_settings_initial = panel.snapshot()
        h_settings_initial = hashlib.sha256(fb_settings_initial).hexdigest()
        mode_header_hashes.add(header_hash(fb_settings_initial))

        panel.turn_encoder(1, 2)
        assert panel.wait_for(
            lambda n, led, bl, fb: hashlib.sha256(fb).hexdigest() != h_settings_initial,
            10.0,
            "Settings cursor moved to Backlight row",
        )
        panel.turn_encoder(2, -3)
        assert panel.wait_for(lambda n, led, bl, fb: bl == 70, 15.0, "TIM2_CH2 PWM backlight == 70%")
        time.sleep(0.4)
        _, _, _, fb_mode4 = panel.snapshot()
        h4 = hashlib.sha256(fb_mode4).hexdigest()
        assert h4 not in mode_full_hashes, "Mode 4 framebuffer duplicate"
        mode_full_hashes.add(h4)
        if capture_dir:
            save_rgb565_ppm(fb_mode4, LCD_W, LCD_H, capture_dir / "mode4_settings.ppm")
        print("[e2e] PASS 5/10: Settings Backlight adjusted real TIM2_CH2 PWM duty 100% -> 70%", flush=True)

        # Mode 5: Link Diagnostics
        panel.press_button(1, virtual_ms=80)
        assert panel.wait_for(
            lambda n, led, bl, fb: header_hash(fb) not in mode_header_hashes,
            15.0,
            "Mode 5 (Link Diagnostics) header transition",
        )
        time.sleep(0.4)
        _, _, _, fb_mode5 = panel.snapshot()
        mode_header_hashes.add(header_hash(fb_mode5))
        h5 = hashlib.sha256(fb_mode5).hexdigest()
        assert h5 not in mode_full_hashes, "Mode 5 framebuffer duplicate"
        mode_full_hashes.add(h5)
        if capture_dir:
            save_rgb565_ppm(fb_mode5, LCD_W, LCD_H, capture_dir / "mode5_diag.ppm")
        print(f"[e2e] PASS 6/10: All 5 application modes rendered distinct {LCD_W}x{LCD_H} RGB565 frames", flush=True)

        # 7. Long-press Encoder 1 (>= 700ms virtual time) -> Display Sleep (0% BL + all black), then wake
        panel.press_button(1, virtual_ms=900)
        assert panel.wait_for(
            lambda n, led, bl, fb: bl == 0 and fb == bytes(FRAME_BYTES),
            15.0,
            "Display Sleep (BL=0% + all-black framebuffer)",
        )
        time.sleep(0.3)
        panel.turn_encoder(1, 1)
        assert panel.wait_for(lambda n, led, bl, fb: bl == 70, 15.0, "Wake from Sleep (BL restored to 70%)")
        print("[e2e] PASS 7/10: Long-press Sleep (0% PWM + blackout) and Wake (70% PWM) verified!", flush=True)

        # The USB phase boots its own Renode (same panel port): stop this one.
        relay.stop()
        panel.close()
        panel = None
        renode.terminate()
        renode.wait(timeout=10.0)
        if not run_usb_phase(repo, renode_bin, firmware, server_path):
            return 1
        print("\nALL 10 FULL-ELF RENODE E2E CHECKS PASSED!", flush=True)
        passed = True
        return 0
    finally:
        if not passed:
            for title in ("server", "renode"):
                if run.tail(title):
                    print(f"\n--- {title} log tail ---", file=sys.stderr)
                    for line in run.tail(title):
                        print(line, file=sys.stderr)
        relay.stop()
        if panel is not None:
            panel.close()
        run.stop_all()


if __name__ == "__main__":
    raise SystemExit(main())
