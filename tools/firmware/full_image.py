#!/usr/bin/env python3
"""Makes the deck's full flash image: the bootloader, and an app already
installed in its slot, as one Intel HEX file (vmxdeck-firmware-<v>-...-full.hex).

The one-time install (tools/firmware/install_bootloader.py) writes it over SWD;
the emulator and the e2e suite load it into the emulated deck
(sim/renode/deck_firmware.py).

  python3 tools/firmware/full_image.py --bootloader vmxdeck_bootloader.bin \\
      --package client.embr --out vmx-deck-full.hex

The slot holds what an update leaves there (Embr's boot_contract/slot_layout.h):
the package's 256-byte header at the slot's start, the state words after it
left erased (so the bootloader starts the app on trial and the app confirms
itself), then the body. Erased bytes aren't in the file, so a programmer
leaves them erased.
"""

import argparse
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEFAULT_BOARD = "stm32f411ce_blackpill"

FLASH_BASE = 0x08000000
#: Sectors 0-2, which the bootloader owns (write-protected once installed).
BOOTLOADER_SIZE = 0xC000
#: The package header's size, and where the body starts in the slot.
PACKAGE_HEADER_SIZE = 256
SLOT_BODY_OFFSET = 0x200


def flash_map(board: str = DEFAULT_BOARD) -> dict[str, int]:
    """The board's flash map (src/bootloader/boards/<board>/flash_map.cmake)."""
    text = (REPO / "src/bootloader/boards" / board / "flash_map.cmake").read_text()
    return {name: int(value, 16)
            for name, value in re.findall(r"set\((VMXDECK_FLASH_\w+)\s+(0x[0-9A-Fa-f]+)\)", text)}


def segments(bootloader: bytes, package: bytes, board: str = DEFAULT_BOARD) -> list[tuple[int, bytes]]:
    """The full image as (address, bytes) runs: @p bootloader (a raw image
    from the start of flash) and @p package (a .embr) in the slot."""
    layout = flash_map(board)
    slot = layout["VMXDECK_FLASH_SLOT_ADDRESS"]
    if not bootloader or len(bootloader) > BOOTLOADER_SIZE:
        raise ValueError(f"the bootloader is {len(bootloader)} bytes; it must fit sectors 0-2 "
                         f"({BOOTLOADER_SIZE} bytes)")
    if len(package) <= PACKAGE_HEADER_SIZE:
        raise ValueError("the package has no body")
    body = package[PACKAGE_HEADER_SIZE:]
    if SLOT_BODY_OFFSET + len(body) > layout["VMXDECK_FLASH_SLOT_SIZE"]:
        raise ValueError(f"the body ({len(body)} bytes) doesn't fit the slot")
    return [
        (FLASH_BASE, bootloader),
        (slot, package[:PACKAGE_HEADER_SIZE]),
        (slot + SLOT_BODY_OFFSET, body),
    ]


def _record(kind: int, address: int, data: bytes) -> str:
    raw = bytes([len(data), (address >> 8) & 0xFF, address & 0xFF, kind]) + data
    return ":" + (raw + bytes([(-sum(raw)) & 0xFF])).hex().upper()


def to_intel_hex(runs: list[tuple[int, bytes]]) -> str:
    """@p runs as Intel HEX: 16-byte data records, an extended linear address
    record at each 64 KB boundary, and the end record."""
    lines = []
    upper = None
    for start, data in runs:
        # Aligned runs keep each 16-byte record inside one 64 KB page.
        if start % 16:
            raise ValueError(f"run at 0x{start:08X} is not 16-byte aligned")
        for offset in range(0, len(data), 16):
            address = start + offset
            if address >> 16 != upper:
                upper = address >> 16
                lines.append(_record(0x04, 0, upper.to_bytes(2, "big")))
            lines.append(_record(0x00, address & 0xFFFF, data[offset:offset + 16]))
    lines.append(_record(0x01, 0, b""))
    return "\n".join(lines) + "\n"


def make_full_hex(bootloader_bin: Path, package: Path, out: Path, board: str = DEFAULT_BOARD) -> None:
    """Writes @p out: the bootloader and @p package installed, as Intel HEX."""
    out.write_text(to_intel_hex(segments(bootloader_bin.read_bytes(), package.read_bytes(), board)))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--bootloader", required=True, help="vmxdeck_bootloader.bin")
    parser.add_argument("--package", required=True, help="the app's package (client.embr)")
    parser.add_argument("--out", required=True, help="the .hex to write")
    parser.add_argument("--board", default=DEFAULT_BOARD)
    args = parser.parse_args()
    try:
        make_full_hex(Path(args.bootloader), Path(args.package), Path(args.out), args.board)
    except (OSError, ValueError) as e:
        print(f"full_image: {e}", file=sys.stderr)
        return 1
    print(f"Wrote {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
