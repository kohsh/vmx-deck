#!/usr/bin/env python3
"""Moves a deck onto the USB bootloader, once, over SWD.

Thin wrapper around `embr.boot.install_bootloader` with VMX Deck's CLI defaults
and wording.

  python3 tools/firmware/install_bootloader.py --image vmxdeck-firmware-<v>-blackpill-f411-full.hex
  python3 tools/firmware/install_bootloader.py --image FULL.hex --probe stlink
  python3 tools/firmware/install_bootloader.py --image FULL.hex --dry-run   # print the OpenOCD script
"""

from __future__ import annotations

import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "sim"))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr.boot import install_bootloader as _embr_install  # noqa: E402
from embr.boot.install_bootloader import (  # noqa: E402, F401
    OPTCR_INSTALLED,
    OPTCR_UNPROTECTED,
    PROBES,
    openocd_command,
    program_options,
)


def openocd_script(image: Path, speed_khz: int) -> str:
    """The Tcl the install runs once OpenOCD has the probe and the target."""
    return _embr_install.openocd_script(image, speed_khz, device_label="deck")


def main(argv: list[str] | None = None) -> int:
    return _embr_install.main(
        argv,
        description=__doc__.splitlines()[0],
        image_help="the full image (vmxdeck-firmware-<v>-blackpill-f411-full.hex)",
        device_label="deck",
        temp_prefix="vmxdeck-install-",
    )


if __name__ == "__main__":
    raise SystemExit(main())
