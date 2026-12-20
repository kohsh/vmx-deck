#!/usr/bin/env python3
"""Makes the deck's full flash image: the bootloader, and an app package
already installed in its slot, as Intel HEX (.hex), RP2350 UF2 (.uf2), or on
ESP32 boards a raw whole-flash image (16 MB P4, 4 MB S3) (.bin, for esptool or Renode).

Thin wrapper around `embr.boot.full_image` that reads VMX Deck's board flash
map (`src/bootloader/boards/<board>/flash_map.cmake`).

  python3 tools/firmware/full_image.py --bootloader vmxdeck_bootloader.bin \\
      --package client.embr --out vmx-deck-full.hex
  python3 tools/firmware/full_image.py --bootloader vmxdeck_bootloader.bin \\
      --package client.embr --board rp2350_pico2_arm --uf2 --out vmx-deck-full.uf2
  python3 tools/firmware/full_image.py --bootloader vmxdeck_bootloader-full.bin \\
      --package client.embr --board esp32p4_pico --out vmx-deck-full.bin

On ESP32 the "bootloader" is the build's merged flash image
(vmxdeck_bootloader-full.bin: ESP-IDF's 2nd-stage bootloader, the partition
table, the info block and update mode, from offset 0).
"""

from __future__ import annotations

import argparse
import struct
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

RP2350_ARM_FAMILY_ID = 0xE48BFF59
RP2350_RISCV_FAMILY_ID = 0xE48BFF5A

_UF2_MAGIC_START0 = 0x0A324655
_UF2_MAGIC_START1 = 0x9E5D5157
_UF2_MAGIC_END = 0x0AB16F30
_UF2_FLAG_FAMILY_ID_PRESENT = 0x00002000
_UF2_PAGE_SIZE = 256

BOARD_FLASH_BASE: dict[str, int] = {
    "stm32f411ce_blackpill": 0x08000000,
    "stm32g474ce_weact": 0x08000000,
    "rp2350_pico2_arm": 0x10000000,
    "rp2350_pico2_riscv": 0x10000000,
    "esp32p4_pico": 0x00000000,
    "esp32s3_feather": 0x00000000,
}

#: Boards whose bootloader is an ESP-IDF merged flash image (a raw .bin out).
ESP_BOARDS: frozenset[str] = frozenset({"esp32p4_pico", "esp32s3_feather"})

BOARD_BOOTLOADER_SIZE: dict[str, int] = {
    "stm32f411ce_blackpill": 0xC000,
    "stm32g474ce_weact": 0xC000,
    "rp2350_pico2_arm": 0x10000,
    "rp2350_pico2_riscv": 0x10000,
    # ESP-IDF's bootloader, partition table, info block and update mode: all
    # below the slot (the merged image spans the whole flash).
    "esp32p4_pico": 0x8F000,
    "esp32s3_feather": 0x8F000,
}

BOARD_UF2_FAMILY_ID: dict[str, int] = {
    "rp2350_pico2_arm": RP2350_ARM_FAMILY_ID,
    "rp2350_pico2_riscv": RP2350_RISCV_FAMILY_ID,
}

_FAMILY_ALIASES: dict[str, int] = {
    "rp2350-arm": RP2350_ARM_FAMILY_ID,
    "rp2350-riscv": RP2350_RISCV_FAMILY_ID,
}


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
        flash_base=BOARD_FLASH_BASE.get(board, FLASH_BASE),
        bootloader_size=BOARD_BOOTLOADER_SIZE.get(board, BOOTLOADER_SIZE),
    )


def uf2_family_id(board: str) -> int:
    """Return the default UF2 family ID for @p board."""
    if board not in BOARD_UF2_FAMILY_ID:
        raise ValueError(f"Board '{board}' does not define a UF2 family ID")
    return BOARD_UF2_FAMILY_ID[board]


def parse_family_id(value: str) -> int:
    """Parse a UF2 family ID from a board/ISA alias or hex/decimal integer."""
    if value in _FAMILY_ALIASES:
        return _FAMILY_ALIASES[value]
    return int(value, 0)


def segments(bootloader: bytes, package: bytes, board: str = DEFAULT_BOARD) -> list[tuple[int, bytes]]:
    """The full image as (address, bytes) runs for @p board."""
    return _embr_full_image.segments(bootloader, package, flash_layout(board))


def to_uf2(runs: list[tuple[int, bytes]], family_id: int) -> bytes:
    """Encode @p runs as a 512-byte-block UF2 image (256-byte payloads)."""
    if hasattr(_embr_full_image, "to_uf2"):
        return _embr_full_image.to_uf2(runs, family_id)
    blocks: list[tuple[int, bytes]] = []
    for start, data in runs:
        if start % _UF2_PAGE_SIZE:
            raise ValueError(f"run at 0x{start:08X} is not {_UF2_PAGE_SIZE}-byte aligned")
        for offset in range(0, len(data), _UF2_PAGE_SIZE):
            chunk = data[offset:offset + _UF2_PAGE_SIZE]
            if len(chunk) < _UF2_PAGE_SIZE:
                chunk = chunk + b"\xff" * (_UF2_PAGE_SIZE - len(chunk))
            blocks.append((start + offset, chunk))
    total = len(blocks)
    out = bytearray()
    for idx, (addr, payload) in enumerate(blocks):
        header = struct.pack(
            "<IIIIIIII",
            _UF2_MAGIC_START0,
            _UF2_MAGIC_START1,
            _UF2_FLAG_FAMILY_ID_PRESENT,
            addr,
            _UF2_PAGE_SIZE,
            idx,
            total,
            family_id,
        )
        out.extend(header)
        out.extend(payload)
        out.extend(b"\x00" * (476 - len(payload)))
        out.extend(struct.pack("<I", _UF2_MAGIC_END))
    return bytes(out)


def make_full_hex(bootloader_bin: Path, package: Path, out: Path, board: str = DEFAULT_BOARD) -> None:
    """Writes @p out: the bootloader and @p package installed, as Intel HEX."""
    _embr_full_image.make_full_hex(bootloader_bin, package, out, flash_layout(board))


def make_full_uf2(
    bootloader_bin: Path,
    package: Path,
    out: Path,
    board: str = DEFAULT_BOARD,
    family_id: int | None = None,
) -> None:
    """Writes @p out: the bootloader and @p package installed, as UF2."""
    resolved_family = uf2_family_id(board) if family_id is None else family_id
    if hasattr(_embr_full_image, "make_full_uf2"):
        _embr_full_image.make_full_uf2(
            bootloader_bin, package, out, flash_layout(board), resolved_family
        )
        return
    runs = segments(bootloader_bin.read_bytes(), package.read_bytes(), board=board)
    out.write_bytes(to_uf2(runs, resolved_family))


def is_esp_board(board: str) -> bool:
    """Whether @p board's bootloader is an ESP-IDF merged flash image."""
    return board in ESP_BOARDS


def make_full_bin(bootloader_bin: Path, package: Path, out: Path, board: str) -> None:
    """Writes @p out: the merged flash image @p bootloader_bin with @p package
    installed in the slot (state erased), as a raw image from offset 0."""
    if not is_esp_board(board):
        raise ValueError(f"Board '{board}' has no merged flash image (use .hex or .uf2)")
    _embr_full_image.make_full_bin(bootloader_bin, package, out, flash_layout(board))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--bootloader", required=True,
                        help="vmxdeck_bootloader.bin (ESP32: vmxdeck_bootloader-full.bin)")
    parser.add_argument("--package", required=True, help="the app's package (client.embr)")
    parser.add_argument("--out", required=True, help="the .hex, .uf2 or (ESP32) .bin to write")
    parser.add_argument("--board", default=DEFAULT_BOARD)
    parser.add_argument("--uf2", action="store_true", help="write UF2 instead of Intel HEX")
    parser.add_argument("--family-id", default=None, help="UF2 family ID (hex or rp2350-arm / rp2350-riscv)")
    args = parser.parse_args(argv)
    out_path = Path(args.out)
    use_uf2 = args.uf2 or out_path.suffix.lower() == ".uf2"
    try:
        if is_esp_board(args.board) or out_path.suffix.lower() == ".bin":
            make_full_bin(Path(args.bootloader), Path(args.package), out_path, args.board)
        elif use_uf2:
            fid = parse_family_id(args.family_id) if args.family_id is not None else None
            make_full_uf2(Path(args.bootloader), Path(args.package), out_path, args.board, family_id=fid)
        else:
            make_full_hex(Path(args.bootloader), Path(args.package), out_path, args.board)
    except (OSError, ValueError) as e:
        print(f"full_image: {e}", file=sys.stderr)
        return 1
    print(f"Wrote {out_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
