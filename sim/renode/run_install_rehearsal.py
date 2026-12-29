#!/usr/bin/env python3
"""
The one-time install with a debug probe, rehearsed on the emulated deck (E-20 of Embr's
docs/design/embr_boot_design.md).

The Black Pill starts from the last firmware that had no bootloader, v0.4.0, with the factory's
option bytes. Then tools/firmware/install_bootloader.py runs as it does at the bench: OpenOCD runs
its script, and Embr's embr.renode.openocd_probe stands in for the debug probe. The checks, I1 to
I5, are Embr's (embr.renode.boot_install); "the app runs" means here that the deck says
CLIENT_HELLO over USB, started by the bootloader and confirmed.

v0.4.0 comes from its GitHub release, once, and has to have the checksum below.

Usage: python3 sim/renode/run_install_rehearsal.py [--board BOARD] [--image FULL.hex]
           [--firmware-dir DIR] [--client-bin PATH] [--fwtool PATH]

--image takes a release's full image instead of the one from the build.
"""

from __future__ import annotations

import argparse
import hashlib
import sys
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import deck_firmware  # noqa: E402
import run_bootloader_e2e as e2e  # noqa: E402  (puts Embr's Python on the path)

from embr.renode.boot_e2e import Bench, Renode  # noqa: E402
from embr.renode.boot_install import rehearse, run  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools/firmware"))
import install_bootloader as deck_install  # noqa: E402

#: The last firmware before the bootloader: where it is, and its SHA-256.
OLD_URL = ("https://github.com/kohsh/vmx-deck/releases/download/v0.4.0/"
           "vmxdeck-firmware-0.4.0-blackpill-f411.bin")
OLD_SHA256 = "652c72c34387b99d335de3f79b6c1587a554bdcdb9db7436b897062eae5e490c"
FAMILIES = {"stm32f411ce_blackpill": "stm32f4", "stm32g474ce_weact": "stm32g4"}


def old_firmware() -> Path:
    path = REPO / "build/install-rehearsal" / OLD_URL.rsplit("/", 1)[1]
    if not path.is_file():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(OLD_URL, timeout=60) as reply:
            data = reply.read()
        if hashlib.sha256(data).hexdigest() != OLD_SHA256:
            raise SystemExit(f"{OLD_URL} isn't what v0.4.0 shipped")
        path.write_bytes(data)
    if hashlib.sha256(path.read_bytes()).hexdigest() != OLD_SHA256:
        raise SystemExit(f"{path} isn't what v0.4.0 shipped: delete it")
    return path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    parser.add_argument("--board", default=deck_firmware.DEFAULT_BOARD, choices=sorted(FAMILIES))
    parser.add_argument("--image", type=Path, default=None, help="a full image (.hex), e.g. a release's")
    parser.add_argument("--firmware-dir", type=Path, default=None)
    parser.add_argument("--client-bin", type=Path, default=None)
    parser.add_argument("--fwtool", type=Path, default=deck_firmware.DEFAULT_FWTOOL)
    args = parser.parse_args()

    build = deck_firmware.default_build_dir(args.board, "release")
    firmware = args.firmware_dir or build / "src/bootloader/firmware"
    bootloader = firmware / "bootloader/vmxdeck_bootloader.elf"
    client = args.client_bin or build / "src/client/client.bin"
    missing = deck_firmware.missing(args.fwtool, client, bootloader, args.board)
    if missing:
        print("missing: " + ", ".join(map(str, missing)), file=sys.stderr)
        return 2
    board = e2e.boot_board(args.board, firmware)
    mcu = FAMILIES[args.board]
    # Only the Black Pill had a firmware before the bootloader.
    old = old_firmware() if mcu == "stm32f4" else None

    def scenario(bench: Bench, renode: Renode) -> None:
        image = args.image or deck_firmware.make_full_hex(
            args.fwtool, client, bootloader, bench.work / "full.hex", board=args.board)

        def deck_runs() -> bool:
            renode.open_port()
            want = e2e.CAP_BOOTLOADER | e2e.CAP_CONFIRMED
            caps = e2e.wait_caps(want, 240, renode.data_port)
            return caps >= 0 and (caps & want) == want

        def old_deck_runs() -> bool:
            renode.open_port()
            hello = e2e.read_hello(port=renode.data_port)
            return bool(hello) and (max(0, e2e.hello_caps(hello)) & e2e.CAP_BOOTLOADER) == 0

        rehearse(bench, renode, mcu, image.resolve(), deck_runs,
                 lambda arguments: deck_install.main([*arguments, "--mcu", mcu]), old,
                 old_deck_runs if old is not None else None)

    return run(REPO, board, args.fwtool, scenario)


if __name__ == "__main__":
    sys.exit(main())
