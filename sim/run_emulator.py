#!/usr/bin/env python3
"""
One-command launcher for full-ELF STM32F411CE emulation in Renode:
  server (real OS audio or --mock-mixer) <-> USB CDC TCP bridge <-> Renode (the deck) <-> client_front_panel_sim (SDL2)

The deck runs as it ships: the USB bootloader with the app (client.bin) installed
in its slot (sim/renode/deck_firmware.py). Any other ELF built for the board runs
alone with --elf, e.g. the bootloader with an empty slot.

The deck runs on USB-C, as on the bench: an emulated computer (EmbrUsbOtgFs.cs)
enumerates it and opens its serial port. The panel's host sidebar is that computer:
it sleeps and wakes (or H), opens and closes the port, sends the 1200-baud touch,
resets or power-cycles the board, and updates firmware with faults on the way,
from the packages sim/bootloader_packages.py builds (when the bootloader's test
apps and embr_boot_tool are built). --uart runs the deck on USART1 instead.

Examples:
  python3 sim/run_emulator.py --mock-mixer
  python3 sim/run_emulator.py                     # live macOS CoreAudio / Windows WASAPI mixer
  python3 sim/run_emulator.py --no-server         # attach to an already-running server on 127.0.0.1:9000
  python3 sim/run_emulator.py --mock-mixer --uart  # deck on USART1 (no USB controller)
  python3 sim/run_emulator.py --mock-mixer \
      --elf build/firmware-release/src/bootloader/firmware/bootloader/vmxdeck_bootloader.elf  # an empty slot
"""

import argparse
import signal
import subprocess
import sys
import threading
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from embr_paths import import_embr, renode_path_add  # noqa: E402

import_embr()
from embr.e2e import find_renode, wait_tcp  # noqa: E402
from embr.emulator import SerialBridge, open_usb_port  # noqa: E402
import bootloader_packages  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent / "renode"))
import deck_firmware  # noqa: E402
from run_ports import RENODE, Listening  # noqa: E402


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Launch STM32F411CE full-ELF Renode emulator + SDL2 front panel")
    parser.add_argument("--board", default=deck_firmware.DEFAULT_BOARD,
                        choices=sorted(deck_firmware.boards.NAMES))
    parser.add_argument("--elf", default="", help="Run this ELF alone instead of the deck")
    parser.add_argument("--client-bin", default=None)
    parser.add_argument("--bootloader-elf", default=None)
    parser.add_argument("--server", default=str(repo_root / "build/host-debug/src/server/server"))
    parser.add_argument("--panel", default=str(repo_root / "build/host-debug/src/client_front_panel_sim/client_front_panel_sim"))
    parser.add_argument("--mock-mixer", action="store_true", help="Launch server with synthetic --mock-mixer")
    parser.add_argument("--no-server", action="store_true", help="Connect to an already-running server")
    parser.add_argument("--server-port", type=int, default=9000)
    parser.add_argument("--uart-port", type=int, default=9001)
    parser.add_argument("--uart", action="store_true", help="Run the deck on USART1 instead of USB-C")
    parser.add_argument("--usb-data-port", type=int, default=9011)
    parser.add_argument("--usb-cmd-port", type=int, default=9012)
    parser.add_argument("--fwtool", default=str(repo_root / "build/host-debug/_embr/src/boot/tool/embr_boot_tool"),
                        help="packs the sidebar's firmware packages")
    parser.add_argument("--panel-arg", action="append", default=[], metavar="ARG",
                        help="Pass ARG on to the panel (repeat), e.g. --panel-arg=--press --panel-arg=touch@5000")
    parser.add_argument("--packages", default=str(repo_root / "build/bootloader-packages"),
                        help="where the sidebar's firmware packages go")
    args = parser.parse_args()

    renode_bin = find_renode(repo_root)
    procs: list[subprocess.Popen] = []
    serial_port = args.uart_port if args.uart else args.usb_data_port
    bridge = SerialBridge(args.server_port, serial_port)

    def cleanup() -> None:
        bridge.stop()
        for p in reversed(procs):
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(timeout=3.0)
                except subprocess.TimeoutExpired:
                    p.kill()

    try:
        if not args.no_server:
            srv_cmd = [
                args.server,
                "--tcp", str(args.server_port),
                "--bind", "127.0.0.1",
                "--heartbeatTimeout", "15000",
            ]
            if args.mock_mixer:
                srv_cmd.append("--mock-mixer")
            print(f"[emu] Starting server: {' '.join(srv_cmd)}")
            procs.append(subprocess.Popen(srv_cmd, cwd=repo_root))
            if not wait_tcp("127.0.0.1", args.server_port, 10.0):
                print("[emu] ERROR: server did not start listening", file=sys.stderr)
                return 1

        if args.elf:
            firmware = deck_firmware.plain_elf_vars(Path(args.elf), board=args.board)
            print(f"[emu] Starting Renode with {args.elf}")
        else:
            fwtool = Path(args.fwtool)
            client_bin = (
                Path(args.client_bin)
                if args.client_bin
                else deck_firmware.default_client_bin(args.board, "debug")
            )
            bootloader_elf = (
                Path(args.bootloader_elf)
                if args.bootloader_elf
                else deck_firmware.default_bootloader_elf(args.board, "debug")
            )
            absent = deck_firmware.missing(fwtool, client_bin, bootloader_elf, board=args.board)
            if absent:
                print(f"[emu] ERROR: {deck_firmware.not_found(absent, args.board)}", file=sys.stderr)
                return 1
            work = Path(args.packages)
            work.mkdir(parents=True, exist_ok=True)
            firmware = deck_firmware.renode_vars(fwtool, client_bin, bootloader_elf, work, board=args.board)
            print(f"[emu] Starting Renode ({args.board}): the bootloader, with {client_bin.name} in its slot")
        if args.uart:
            resc_cmd = (
                f'{renode_path_add()}; {firmware}; $uartPort={args.uart_port}; '
                f'include @sim/renode/vmxdeck_client.resc'
            )
        else:
            resc_cmd = (
                f'{renode_path_add()}; {firmware}; $usbDataPort={args.usb_data_port}; '
                f'$usbCmdPort={args.usb_cmd_port}; include @sim/renode/vmxdeck_client_usb.resc'
            )
        renode = subprocess.Popen(
            [renode_bin, "--disable-xwt", "--console", "-e", resc_cmd],
            cwd=repo_root, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, errors="replace",
        )
        procs.append(renode)
        # The panel bridge takes any free port, and says which on Renode's output.
        panel_port = Listening(RENODE).read(renode.stdout).wait("EmbrPanelBridge", 20.0)
        if not panel_port:
            print("[emu] ERROR: Renode's EmbrPanelBridge did not open a port", file=sys.stderr)
            return 1

        bridge.start()
        panel_cmd = [args.panel, "--host", "127.0.0.1", "--port", str(panel_port)]
        if not args.uart:
            panel_cmd += ["--usb-port", str(args.usb_cmd_port), "--usb-data-port", str(args.usb_data_port)]
            try:
                bootloader_packages.build(
                    Path(args.fwtool),
                    bootloader_packages.default_firmware(args.board),
                    Path(args.packages),
                    board=args.board,
                )
                panel_cmd += ["--packages", args.packages]
            except (OSError, RuntimeError) as ex:
                print(f"[emu] No firmware packages for the sidebar ({ex})", file=sys.stderr)
            threading.Thread(
                target=lambda: open_usb_port(args.usb_cmd_port) or print(
                    "[emu] WARNING: the emulated computer did not enumerate the deck", file=sys.stderr
                ),
                daemon=True,
            ).start()
        panel_cmd += args.panel_arg
        print(f"[emu] Launching SDL2 Virtual Front Panel (127.0.0.1:{panel_port})")
        panel_proc = subprocess.Popen(panel_cmd, cwd=repo_root)
        procs.append(panel_proc)
        return panel_proc.wait()
    except KeyboardInterrupt:
        return 0
    finally:
        cleanup()


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    raise SystemExit(main())
