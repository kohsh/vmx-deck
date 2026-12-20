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

DEFAULT_BOARD = full_image.DEFAULT_BOARD
TEST_KEY = REPO / "tests/bootloader/keys/test_signing_seed.hex"
DECK_BOARD_ID = "0x0F411B01"
SLOT_LOAD_ADDRESS = "0x08010200"

BOARD_PRESET_PREFIX: dict[str, str] = {
    "stm32f411ce_blackpill": "firmware",
    "stm32g474ce_weact": "firmware-g474",
    "rp2350_pico2_arm": "firmware-pico2-arm",
    "rp2350_pico2_riscv": "firmware-pico2-riscv",
    "esp32p4_pico": "firmware-esp32p4",
    "esp32s3_feather": "firmware-esp32s3",
}

BOARD_RENODE_RESC: dict[str, tuple[str, str]] = {
    "stm32f411ce_blackpill": (
        "@sim/renode/vmxdeck_board.resc",
        "@sim/renode/vmxdeck_usb_f411.resc",
    ),
    "stm32g474ce_weact": (
        "@sim/renode/vmxdeck_board_g474.resc",
        "@sim/renode/vmxdeck_usb_g474.resc",
    ),
    "rp2350_pico2_arm": (
        "@sim/renode/vmxdeck_board_rp2350_arm.resc",
        "@sim/renode/vmxdeck_usb_rp2350_arm.resc",
    ),
    "rp2350_pico2_riscv": (
        "@sim/renode/vmxdeck_board_rp2350_riscv.resc",
        "@sim/renode/vmxdeck_usb_rp2350_riscv.resc",
    ),
    "esp32p4_pico": (
        "@sim/renode/vmxdeck_board_esp32p4.resc",
        "@sim/renode/vmxdeck_usb_esp32p4.resc",
    ),
    "esp32s3_feather": (
        "@sim/renode/vmxdeck_board_esp32s3.resc",
        "@sim/renode/vmxdeck_usb_esp32s3.resc",
    ),
}

#: Each board's debug UART, as the Renode platform names it.
BOARD_UART: dict[str, str] = {
    "rp2350_pico2_arm": "sysbus.uart0",
    "rp2350_pico2_riscv": "sysbus.uart0",
    "esp32p4_pico": "sysbus.uart0",
    "esp32s3_feather": "sysbus.uart0",
}

#: Boards whose firmware Renode loads as one flash image (the mask ROM boots
#: it): the bootloader's merged image, an app installed in its slot.
FLASH_IMAGE_LOADER: dict[str, str] = {
    "esp32p4_pico": "@sim/renode/load_flash_esp32p4.resc",
    "esp32s3_feather": "@sim/renode/load_flash_esp32s3.resc",
}

FIRMWARE_DEBUG = REPO / "build/firmware-debug"
#: Default inputs, from the firmware-debug and host-debug builds.
DEFAULT_CLIENT_BIN = FIRMWARE_DEBUG / "src/client/client.bin"
DEFAULT_BOOTLOADER_ELF = FIRMWARE_DEBUG / "src/bootloader/firmware/bootloader/vmxdeck_bootloader.elf"
DEFAULT_FWTOOL = REPO / "build/host-debug/_embr/src/boot/tool/embr_boot_tool"


def default_build_dir(board: str = DEFAULT_BOARD, config: str = "debug") -> Path:
    prefix = BOARD_PRESET_PREFIX.get(board)
    if prefix is None:
        raise ValueError(f"Unknown board '{board}'. Known: {', '.join(sorted(BOARD_PRESET_PREFIX))}")
    return REPO / f"build/{prefix}-{config}"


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
    resc = BOARD_RENODE_RESC.get(board)
    if resc is None:
        raise ValueError(f"Unknown board '{board}'. Known: {', '.join(sorted(BOARD_RENODE_RESC))}")
    board_resc, usb_resc = resc
    uart_periph = BOARD_UART.get(board, "sysbus.usart1")
    loader = _elf_loader(board)
    return f"$boardResc={board_resc}; $usbResc={usb_resc}; $uartPeriph={uart_periph}; $loader={loader}"


def _elf_loader(board: str) -> str:
    """The script that loads @c $elf and starts the board."""
    if board in FLASH_IMAGE_LOADER:
        return FLASH_IMAGE_LOADER[board]
    if board == "rp2350_pico2_riscv":
        return "@sim/renode/load_elf_rp2350_riscv.resc"
    return "@sim/renode/load_elf.resc"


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
    flash image, loaded by load_flash_esp32<chip>.resc."""
    if board in FLASH_IMAGE_LOADER:
        full_bin = make_full_hex(fwtool, client_bin, bootloader_elf, work / "vmx-deck-full.bin", board=board)
        return f"{board_renode_vars(board)}; $elf=@{full_bin.resolve().as_posix()}"
    full_hex = make_full_hex(fwtool, client_bin, bootloader_elf, work / "vmx-deck-full.hex", board=board)
    loader = (
        "@sim/renode/load_bootloader_slot_rp2350_riscv.resc"
        if board == "rp2350_pico2_riscv"
        else "@sim/renode/load_bootloader_slot.resc"
    )
    return (f"{board_renode_vars(board)}; $elf=@{bootloader_elf.resolve().as_posix()}; "
            f"$fullHex=@{full_hex.resolve().as_posix()}; $loader={loader}")


def plain_elf_vars(elf: Path, board: str = DEFAULT_BOARD) -> str:
    """Renode variables that run @p elf alone, from where it links (on ESP32,
    @p elf is a whole flash image)."""
    return f"{board_renode_vars(board)}; $elf=@{elf.resolve().as_posix()}; $loader={_elf_loader(board)}"
