"""The emulated deck's firmware as a deck runs it: the USB bootloader, with
client.bin packed (test key), signed and installed in its slot, loaded from
the full image a release ships (tools/firmware/full_image.py). The bootloader
starts the app on trial; the app feeds the watchdog and confirms itself.

Used by run_e2e.py, sim/run_emulator.py and tools/media/record_emulator_gif.py:

  vars = deck_firmware.renode_vars(fwtool, client_bin, bootloader_elf, work_dir)
  # "$elf=@...; $fullHex=@...; $loader=@sim/renode/load_bootloader_slot.resc"

Any other ELF for the board (the bootloader alone, say) runs with
`plain_elf_vars(elf)` instead.
"""

import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools/firmware"))
import full_image  # noqa: E402

TEST_KEY = REPO / "tests/bootloader/keys/test_signing_seed.hex"
DECK_BOARD_ID = "0x0F411B01"
SLOT_LOAD_ADDRESS = "0x08010200"

FIRMWARE_DEBUG = REPO / "build/firmware-debug"
#: Default inputs, from the firmware-debug and host-debug builds.
DEFAULT_CLIENT_BIN = FIRMWARE_DEBUG / "src/client/client.bin"
DEFAULT_BOOTLOADER_ELF = FIRMWARE_DEBUG / "src/bootloader/firmware/bootloader/vmxdeck_bootloader.elf"
DEFAULT_FWTOOL = REPO / "build/host-debug/_embr/src/boot/tool/embr_boot_tool"


def missing(fwtool: Path, client_bin: Path, bootloader_elf: Path) -> list[Path]:
    """The inputs that don't exist (the bootloader's .bin sits beside its ELF)."""
    needed = [fwtool, client_bin, bootloader_elf, bootloader_elf.with_suffix(".bin")]
    return [p for p in needed if not p.is_file()]


def make_full_hex(fwtool: Path, client_bin: Path, bootloader_elf: Path, out: Path,
                  version: str = "0.0.1") -> Path:
    """Writes @p out: the full image with @p client_bin installed, unconfirmed."""
    package = out.with_suffix(".embr")
    subprocess.run(
        [str(fwtool), "pack", "--in", str(client_bin), "--out", str(package), "--version", version,
         "--key", str(TEST_KEY), "--key-id", "0", "--board-id", DECK_BOARD_ID,
         "--load-address", SLOT_LOAD_ADDRESS],
        check=True, stdout=subprocess.DEVNULL,
    )
    full_image.make_full_hex(bootloader_elf.with_suffix(".bin"), package, out)
    return out


def renode_vars(fwtool: Path, client_bin: Path, bootloader_elf: Path, work: Path) -> str:
    """Renode variables that boot the deck: the bootloader and the full image
    (made in @p work), loaded by load_bootloader_slot.resc."""
    full_hex = make_full_hex(fwtool, client_bin, bootloader_elf, work / "vmx-deck-full.hex")
    return (f"$elf=@{bootloader_elf.resolve().as_posix()}; $fullHex=@{full_hex.resolve().as_posix()}; "
            "$loader=@sim/renode/load_bootloader_slot.resc")


def plain_elf_vars(elf: Path) -> str:
    """Renode variables that run @p elf alone, from where it links."""
    return f"$elf=@{elf.resolve().as_posix()}; $loader=@sim/renode/load_elf.resc"
