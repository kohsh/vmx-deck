#!/usr/bin/env python3
"""Makes the deck's full flash image: the bootloader, and an app already
installed in its slot, as one Intel HEX file (vmxdeck-firmware-<v>-...-full.hex).

Thin wrapper around `embr.boot.full_image` that reads VMX Deck's board flash
map (`src/bootloader/boards/<board>/flash_map.cmake`).

  python3 tools/firmware/full_image.py --bootloader vmxdeck_bootloader.bin \\
      --package client.embr --out vmx-deck-full.hex
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "sim"))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr.boot import full_image as _embr_full_image  # noqa: E402
from embr.boot.full_image import (  # noqa: E402, F401
    DEFAULT_BOOTLOADER_SIZE as BOOTLOADER_SIZE,
    DEFAULT_FLASH_BASE as FLASH_BASE,
    PACKAGE_HEADER_SIZE,
    SLOT_BODY_OFFSET,
    FlashLayout,
    to_intel_hex,
)

DEFAULT_BOARD = "stm32f411ce_blackpill"


def flash_map(board: str = DEFAULT_BOARD) -> dict[str, int]:
    """The board's flash map (src/bootloader/boards/<board>/flash_map.cmake)."""
    return _embr_full_image.parse_cmake_hex_vars(
        REPO / "src/bootloader/boards" / board / "flash_map.cmake",
        "VMXDECK_FLASH_",
    )


def flash_layout(board: str = DEFAULT_BOARD) -> FlashLayout:
    """The board's `FlashLayout` for `embr.boot.full_image`."""
    layout = flash_map(board)
    return FlashLayout(
        slot_address=layout["VMXDECK_FLASH_SLOT_ADDRESS"],
        slot_size=layout["VMXDECK_FLASH_SLOT_SIZE"],
        flash_base=FLASH_BASE,
        bootloader_size=BOOTLOADER_SIZE,
    )


def segments(bootloader: bytes, package: bytes, board: str = DEFAULT_BOARD) -> list[tuple[int, bytes]]:
    """The full image as (address, bytes) runs for @p board."""
    return _embr_full_image.segments(bootloader, package, flash_layout(board))


def make_full_hex(bootloader_bin: Path, package: Path, out: Path, board: str = DEFAULT_BOARD) -> None:
    """Writes @p out: the bootloader and @p package installed, as Intel HEX."""
    _embr_full_image.make_full_hex(bootloader_bin, package, out, flash_layout(board))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--bootloader", required=True, help="vmxdeck_bootloader.bin")
    parser.add_argument("--package", required=True, help="the app's package (client.embr)")
    parser.add_argument("--out", required=True, help="the .hex to write")
    parser.add_argument("--board", default=DEFAULT_BOARD)
    args = parser.parse_args(argv)
    try:
        make_full_hex(Path(args.bootloader), Path(args.package), Path(args.out), args.board)
    except (OSError, ValueError) as e:
        print(f"full_image: {e}", file=sys.stderr)
        return 1
    print(f"Wrote {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
