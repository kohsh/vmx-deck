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
from full_image import boards  # noqa: E402

DEFAULT_BOARD = boards.DEFAULT_BOARD
TEST_KEY = REPO / "tests/bootloader/keys/test_signing_seed.hex"

FIRMWARE_DEBUG = REPO / "build/firmware-debug"
#: Default inputs, from the firmware-debug and host-debug builds.
DEFAULT_CLIENT_BIN = FIRMWARE_DEBUG / "src/client/client.bin"
DEFAULT_BOOTLOADER_ELF = FIRMWARE_DEBUG / "src/bootloader/firmware/bootloader/vmxdeck_bootloader.elf"
DEFAULT_FWTOOL = REPO / "build/host-debug/_embr/src/boot/tool/embr_boot_tool"


def default_build_dir(board: str = DEFAULT_BOARD, config: str = "debug") -> Path:
    return REPO / f"build/{boards.board(board).preset_prefix}-{config}"


def default_client_bin(board: str = DEFAULT_BOARD, config: str = "debug") -> Path:
    return default_build_dir(board, config) / "src/client/client.bin"


def default_bootloader_elf(board: str = DEFAULT_BOARD, config: str = "debug") -> Path:
    return default_build_dir(board, config) / "src/bootloader/firmware/bootloader/vmxdeck_bootloader.elf"


def board_flash_params(board: str = DEFAULT_BOARD) -> tuple[str, str]:
    """Returns `(board_id_hex, load_address_hex)` from the board's flash_map.cmake."""
    fmap = full_image.flash_map(board)
    return (
        f"0x{fmap['VMXDECK_FLASH_BOARD_ID']:08X}",
        f"0x{fmap['VMXDECK_FLASH_SLOT_ADDRESS'] + full_image.SLOT_BODY_OFFSET:08X}",
    )


def board_renode_vars(board: str = DEFAULT_BOARD) -> str:
    """Renode variable assignments selecting the board and USB peripheral scripts."""
    b = boards.board(board)
    return (f"$boardResc={b.renode_board}; $usbResc={b.renode_usb}; "
            f"$uartPeriph={b.renode_uart}; $loader={b.renode_elf_loader}")


def bootloader_image(bootloader_elf: Path, board: str = DEFAULT_BOARD) -> Path:
    """What full_image.py takes as the bootloader: the raw .bin beside its ELF,
    or on ESP32 the merged flash image (<name>-full.bin)."""
    if full_image.is_esp_board(board):
        return bootloader_elf.with_name(f"{bootloader_elf.stem}-full.bin")
    return bootloader_elf.with_suffix(".bin")


def missing(fwtool: Path, client_bin: Path, bootloader_elf: Path,
            board: str = DEFAULT_BOARD) -> list[Path]:
    """The inputs that don't exist (the bootloader's image sits beside its ELF)."""
    needed = [fwtool, client_bin, bootloader_elf, bootloader_image(bootloader_elf, board)]
    return [p for p in needed if not p.is_file()]


def make_full_hex(fwtool: Path, client_bin: Path, bootloader_elf: Path, out: Path,
                  version: str = "0.0.1", board: str = DEFAULT_BOARD) -> Path:
    """Writes @p out: the full image with @p client_bin installed, unconfirmed
    (on ESP32 a raw flash image, whatever @p out's suffix)."""
    board_id, load_address = board_flash_params(board)
    package = out.with_suffix(".embr")
    subprocess.run(
        [str(fwtool), "pack", "--in", str(client_bin), "--out", str(package), "--version", version,
         "--key", str(TEST_KEY), "--key-id", "0", "--board-id", board_id,
         "--load-address", load_address],
        check=True, stdout=subprocess.DEVNULL,
    )
    if full_image.is_esp_board(board):
        full_image.make_full_bin(bootloader_image(bootloader_elf, board), package, out, board=board)
    else:
        full_image.make_full_hex(bootloader_elf.with_suffix(".bin"), package, out, board=board)
    return out


def renode_vars(fwtool: Path, client_bin: Path, bootloader_elf: Path, work: Path,
                board: str = DEFAULT_BOARD) -> str:
    """Renode variables that boot the deck: the bootloader and the full image
    (made in @p work), loaded by load_bootloader_slot.resc. On ESP32 the one
    flash image, loaded by load_flash_esp32.resc."""
    loader = boards.board(board).renode_slot_loader
    if loader is None:
        full_bin = make_full_hex(fwtool, client_bin, bootloader_elf, work / "vmx-deck-full.bin", board=board)
        return f"{board_renode_vars(board)}; $elf=@{full_bin.resolve().as_posix()}"
    full_hex = make_full_hex(fwtool, client_bin, bootloader_elf, work / "vmx-deck-full.hex", board=board)
    return (f"{board_renode_vars(board)}; $elf=@{bootloader_elf.resolve().as_posix()}; "
            f"$fullHex=@{full_hex.resolve().as_posix()}; $loader={loader}")


def plain_elf_vars(elf: Path, board: str = DEFAULT_BOARD) -> str:
    """Renode variables that run @p elf alone, from where it links (on ESP32,
    @p elf is a whole flash image)."""
    return f"{board_renode_vars(board)}; $elf=@{elf.resolve().as_posix()}"
