#!/usr/bin/env python3
"""
Builds the firmware packages the front panel's host controls offer
(client_front_panel_sim --packages): Embr Boot's package set
(embr.boot.packages) from the deck's test apps
(src/bootloader/firmware/test_app), its board ID, slot and test key.

  python3 sim/bootloader_packages.py [--board BOARD] [--out DIR]
"""

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr.boot.packages import PACKAGES, Board  # noqa: E402,F401
from embr.boot.packages import build as _build  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools/firmware"))
import full_image  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
TEST_KEY = REPO / "tests/bootloader/keys/test_signing_seed.hex"
DEFAULT_BOARD = full_image.DEFAULT_BOARD
BOARD_ID = "0x0F411B01"
LOAD_ADDRESS = "0x08010200"
SLOT_SIZE = 448 * 1024

BOARD_PRESET_PREFIX: dict[str, str] = {
    "stm32f411ce_blackpill": "firmware",
    "stm32g474ce_weact": "firmware-g474",
    "rp2350_pico2_arm": "firmware-pico2-arm",
    "rp2350_pico2_riscv": "firmware-pico2-riscv",
    "esp32p4_pico": "firmware-esp32p4",
    "esp32s3_feather": "firmware-esp32s3",
}


def board_spec(board: str = DEFAULT_BOARD, firmware: Path | None = None) -> Board:
    fmap = full_image.flash_map(board)
    fw = firmware or default_firmware(board)
    return Board(
        fw / "test_app",
        "vmxdeck_test_app_",
        TEST_KEY,
        f"0x{fmap['VMXDECK_FLASH_BOARD_ID']:08X}",
        f"0x{fmap['VMXDECK_FLASH_SLOT_ADDRESS'] + full_image.SLOT_BODY_OFFSET:08X}",
        fmap["VMXDECK_FLASH_SLOT_SIZE"],
    )


def build(fwtool: Path, firmware: Path, out: Path, board: str = DEFAULT_BOARD) -> list[Path]:
    """Packs Embr Boot's package set for the deck into @p out (@p firmware:
    the firmware build's src/bootloader/firmware)."""
    return _build(fwtool, board_spec(board, firmware), out)


def default_firmware(board: str = DEFAULT_BOARD) -> Path:
    prefix = BOARD_PRESET_PREFIX.get(board, "firmware")
    for cfg in ("release", "debug"):
        path = REPO / f"build/{prefix}-{cfg}/src/bootloader/firmware"
        if (path / "test_app/vmxdeck_test_app_good.bin").exists():
            return path
    return REPO / f"build/{prefix}-release/src/bootloader/firmware"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--board", default=DEFAULT_BOARD, choices=sorted(BOARD_PRESET_PREFIX))
    parser.add_argument("--fwtool", type=Path, default=REPO / "build/host-debug/_embr/src/boot/tool/embr_boot_tool")
    parser.add_argument("--firmware", type=Path, default=None,
                        help="the firmware build's src/bootloader/firmware")
    parser.add_argument("--out", type=Path, default=REPO / "build/bootloader-packages")
    args = parser.parse_args()
    firmware = args.firmware or default_firmware(args.board)
    try:
        for package in build(args.fwtool, firmware, args.out, board=args.board):
            print(package)
    except (OSError, RuntimeError) as ex:
        print(f"bootloader_packages: {ex}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
