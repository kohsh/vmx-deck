#!/usr/bin/env python3
"""
Builds the firmware packages the front panel's host controls offer
(client_front_panel_sim --packages): the bootloader's test apps
(src/bootloader/firmware/test_app), packed and signed with vmxdeck_fwtool,
and the bad images an updater has to cope with.

  python3 sim/bootloader_packages.py [--out DIR]

Each package is named for what it tests, numbered in a sensible order:
good apps at three versions, the apps that hang or crash, an unsigned image
(the device asks for a knob press), one signed by a key it doesn't trust
under a key id it does (refused), and images for another board, another
load address, or too large for the slot.
"""

import argparse
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TEST_KEY = REPO / "tests/bootloader/keys/test_signing_seed.hex"
BOARD_ID = "0x0F411B01"
LOAD_ADDRESS = "0x08010200"
SLOT_SIZE = 448 * 1024
# A seed no bootloader holds: signatures with it are forged under key id 0.
STRANGER_SEED = "a5" * 32

# (name, test app, version, signing: "test" | "stranger" | None, extra pack options)
PACKAGES = [
    ("01-good-1.0.0", "good", "1.0.0", "test", []),
    ("02-good-1.1.0", "good", "1.1.0", "test", []),
    ("03-good-2.0.0", "good", "2.0.0", "test", []),
    ("04-nousb-1.0.0", "nusb", "1.0.0", "test", []),
    ("05-hang-2.1.0", "hang", "2.1.0", "test", []),
    ("06-crash-2.2.0", "crsh", "2.2.0", "test", []),
    ("07-late-crash-2.3.0", "late", "2.3.0", "test", []),
    ("08-unsigned-good-1.3.0", "good", "1.3.0", None, []),
    ("09-forged-good-1.4.0", "good", "1.4.0", "stranger", []),
    ("10-wrong-board-good-1.5.0", "good", "1.5.0", "test", ["--board-id", "0x0BADB0A2"]),
    ("11-wrong-address-good-1.6.0", "good", "1.6.0", "test", ["--load-address", "0x08020200"]),
    ("12-too-large-9.0.0", "too-large", "9.0.0", "test", []),
    ("13-needs-newer-bootloader-1.7.0", "good", "1.7.0", "test", ["--min-protocol-minor", "99"]),
]


def build(fwtool: Path, firmware: Path, out: Path) -> list[Path]:
    """Packs every package into @p out; returns them. Raises on failure."""
    out.mkdir(parents=True, exist_ok=True)
    stranger = out / "stranger_seed.hex"
    stranger.write_text(STRANGER_SEED + "\n")
    good = firmware / "test_app/vmxdeck_test_app_good.bin"
    too_large = out / "too_large.bin"
    # A good app padded past the slot (header included).
    too_large.write_bytes(good.read_bytes().ljust(SLOT_SIZE + 4096, b"\xff"))

    made = []
    for name, app, version, key, extra in PACKAGES:
        binary = too_large if app == "too-large" else firmware / f"test_app/vmxdeck_test_app_{app}.bin"
        target = out / f"{name}.vxfw"
        cmd = [str(fwtool), "pack", "--in", str(binary), "--out", str(target), "--version", version]
        if key is not None:
            cmd += ["--key", str(TEST_KEY if key == "test" else stranger), "--key-id", "0"]
        if "--board-id" not in extra:
            cmd += ["--board-id", BOARD_ID]
        if "--load-address" not in extra:
            cmd += ["--load-address", LOAD_ADDRESS]
        result = subprocess.run(cmd + extra, capture_output=True, text=True)
        if result.returncode != 0 or not target.exists():
            raise RuntimeError(f"packing {name} failed: {result.stdout}{result.stderr}")
        made.append(target)
    return made


def default_firmware() -> Path:
    for preset in ("firmware-release", "firmware-debug"):
        path = REPO / f"build/{preset}/src/bootloader/firmware"
        if (path / "test_app/vmxdeck_test_app_good.bin").exists():
            return path
    return REPO / "build/firmware-release/src/bootloader/firmware"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--fwtool", type=Path, default=REPO / "build/host-debug/src/bootloader/fwtool/vmxdeck_fwtool")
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
