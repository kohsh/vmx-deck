#!/usr/bin/env python3
"""
Builds the firmware packages the front panel's host controls offer
(client_front_panel_sim --packages): Embr Boot's package set
(embr.boot.packages) from the deck's test apps
(src/bootloader/firmware/test_app), its board ID, slot and test key.

  python3 sim/bootloader_packages.py [--out DIR]
"""

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr.boot.packages import PACKAGES, Board  # noqa: E402,F401
from embr.boot.packages import build as _build  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
TEST_KEY = REPO / "tests/bootloader/keys/test_signing_seed.hex"
BOARD_ID = "0x0F411B01"
LOAD_ADDRESS = "0x08010200"
SLOT_SIZE = 448 * 1024


def build(fwtool: Path, firmware: Path, out: Path) -> list[Path]:
    """Packs Embr Boot's package set for the deck into @p out (@p firmware:
    the firmware build's src/bootloader/firmware)."""
    board = Board(firmware / "test_app", "vmxdeck_test_app_", TEST_KEY, BOARD_ID, LOAD_ADDRESS, SLOT_SIZE)
    return _build(fwtool, board, out)


def default_firmware() -> Path:
    for preset in ("firmware-release", "firmware-debug"):
        path = REPO / f"build/{preset}/src/bootloader/firmware"
        if (path / "test_app/vmxdeck_test_app_good.bin").exists():
            return path
    return REPO / "build/firmware-release/src/bootloader/firmware"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--fwtool", type=Path, default=REPO / "build/host-debug/_embr/src/boot/tool/embr_boot_tool")
    parser.add_argument("--firmware", type=Path, default=default_firmware(),
                        help="the firmware build's src/bootloader/firmware")
    parser.add_argument("--out", type=Path, default=REPO / "build/bootloader-packages")
    args = parser.parse_args()
    try:
        for package in build(args.fwtool, args.firmware, args.out):
            print(package)
    except (OSError, RuntimeError) as ex:
        print(f"bootloader_packages: {ex}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
