#!/usr/bin/env python3
"""The deck boards, for the Python tooling and the CI workflows: one row per
board, built from its family's defaults.

Everything a board's C, CMake and flash layout say lives in its board
packages (``src/client/boards/<board>/``, ``src/bootloader/boards/<board>/``:
the flash map is read from ``flash_map.cmake`` by ``tools/firmware/
full_image.py``); this table holds only what the tools need beyond that: the
board's CMake presets and release tag, how its full image is laid out and
installed, and how Renode runs it. ``vmxdeck.py``, ``sim/renode/``,
``sim/bootloader_packages.py``, ``tools/firmware/`` and ``tools/release/``
import it; the workflows run it:

  python3 tools/board/boards.py names          # ["stm32f411ce_blackpill", ...]
  python3 tools/board/boards.py default        # ["stm32f411ce_blackpill"]
  python3 tools/board/boards.py release-matrix # [{"board": ..., "tag": ..., "preset": ...}, ...]
  python3 tools/board/boards.py presets <board> # FW_DEBUG=..., FW_RELEASE=... ($GITHUB_ENV lines)

Release tags must match ``src/host_service/BoardCatalog.cpp``
(tests/tools/test_release_package.py checks).
"""

from __future__ import annotations

import json
import sys
from dataclasses import dataclass
from typing import Optional

#: The UF2 family IDs of the RP2350's two ISAs (picotool's).
RP2350_ARM_FAMILY_ID = 0xE48BFF59
RP2350_RISCV_FAMILY_ID = 0xE48BFF5A

_RENODE = "@sim/renode"


@dataclass(frozen=True)
class DeckBoard:
    """One deck board, as the tools see it."""

    name: str
    #: The workbench menu's label.
    label: str
    #: The board family: "stm32", "rp2350" or "esp32".
    family: str
    #: Its presets are <preset_prefix>-debug and <preset_prefix>-release.
    preset_prefix: str
    #: The release assets' tag (BoardCatalog.cpp's releaseTag).
    release_tag: str
    #: vmxdeck.py's prerequisite keys for building it.
    required_prereqs: tuple[str, ...]
    #: Where flash starts, and the bootloader's share of it, for the full image.
    flash_base: int
    bootloader_size: int
    #: The full image's format: ".hex" (SWD), ".uf2" (BOOTSEL) or ".bin" (esptool).
    full_image_suffix: str
    #: Renode: the board and its USB controller (sim/renode/), the debug UART.
    renode_board: str
    renode_usb: str
    renode_uart: str
    #: Renode: what loads an ELF alone, and the bootloader with the full image
    #: (None where the full image is one flash image the mask ROM boots).
    renode_elf_loader: str
    renode_slot_loader: Optional[str]
    #: The bootloader e2e (run_bootloader_e2e.py): the board whose packages it
    #: must refuse (E14), the option bytes it reports (None: none to check),
    #: where a pin reset is recorded, and how long the twin may take to answer.
    cross_board: str
    expected_option_bytes: Optional[str]
    reset_cause_address: str
    reset_cause_pin: str
    response_timeout_ms: Optional[int] = None
    #: UF2 family ID (RP2350), esptool's chip name (ESP32), OpenOCD's MCU.
    uf2_family_id: Optional[int] = None
    esp_chip: Optional[str] = None
    openocd_mcu: Optional[str] = None

    @property
    def debug_preset(self) -> str:
        return f"{self.preset_prefix}-debug"

    @property
    def release_preset(self) -> str:
        return f"{self.preset_prefix}-release"

    @property
    def is_esp(self) -> bool:
        """Whether its bootloader is an ESP-IDF merged flash image."""
        return self.family == "esp32"


def _stm32(name: str, label: str, preset_prefix: str, release_tag: str, chip: str,
           cross_board: str, expected_option_bytes: str | None) -> DeckBoard:
    """An STM32 board: SWD, a 48 KB bootloader, Renode's USART1."""
    return DeckBoard(
        name=name, label=label, family="stm32", preset_prefix=preset_prefix,
        release_tag=release_tag, required_prereqs=("cmake", "arm_gcc"),
        flash_base=0x08000000, bootloader_size=0xC000, full_image_suffix=".hex",
        renode_board=f"{_RENODE}/vmxdeck_board_{chip[5:]}.resc", renode_usb=f"{_RENODE}/vmxdeck_usb_{chip[5:]}.resc",
        renode_uart="sysbus.usart1",
        renode_elf_loader=f"{_RENODE}/load_elf.resc",
        renode_slot_loader=f"{_RENODE}/load_bootloader_slot.resc",
        cross_board=cross_board, expected_option_bytes=expected_option_bytes,
        # The FMC scratch the board scripts keep RCC_CSR's flags in.
        reset_cause_address="0x60000004", reset_cause_pin="0x04000000",
        openocd_mcu=chip[:7],
    )


def _rp2350(isa: str, label: str, uf2_family_id: int, toolchain: str, cross_board: str) -> DeckBoard:
    """A Pico 2 board, on one of the RP2350's ISAs: BOOTSEL UF2, a 64 KB bootloader."""
    # Hazard3 starts in the boot ROM, not at the ELF's entry point.
    loader_suffix = "_rp2350_riscv" if isa == "riscv" else ""
    return DeckBoard(
        name=f"rp2350_pico2_{isa}", label=label, family="rp2350",
        preset_prefix=f"firmware-pico2-{isa}", release_tag=f"pico2-rp2350-{isa}",
        required_prereqs=("cmake", toolchain, "picotool"),
        flash_base=0x10000000, bootloader_size=0x10000, full_image_suffix=".uf2",
        renode_board=f"{_RENODE}/vmxdeck_board_rp2350_{isa}.resc",
        renode_usb=f"{_RENODE}/vmxdeck_usb_rp2350_{isa}.resc", renode_uart="sysbus.uart0",
        renode_elf_loader=f"{_RENODE}/load_elf{loader_suffix}.resc",
        renode_slot_loader=f"{_RENODE}/load_bootloader_slot{loader_suffix}.resc",
        cross_board=cross_board, expected_option_bytes="0x3000000",
        # POWMAN's CHIP_RESET: the RUN pin.
        reset_cause_address="0x4010002C", reset_cause_pin="0x00040000",
        uf2_family_id=uf2_family_id, openocd_mcu="rp2350",
    )


def _esp32(name: str, label: str, chip: str, release_tag: str, cross_board: str,
           reset_cause_address: str, reset_cause_pin: str) -> DeckBoard:
    """An ESP32 board (ESP-IDF): one whole-flash image, booted by the twin's mask ROM."""
    return DeckBoard(
        name=name, label=label, family="esp32", preset_prefix=f"firmware-{chip}",
        release_tag=release_tag, required_prereqs=("cmake", "esp_idf"),
        # ESP-IDF's bootloader, partition table, info block and update mode:
        # all below the slot (the merged image spans the whole flash).
        flash_base=0x00000000, bootloader_size=0x8F000, full_image_suffix=".bin",
        renode_board=f"{_RENODE}/vmxdeck_board_{chip}.resc",
        renode_usb=f"{_RENODE}/vmxdeck_usb_{chip}.resc", renode_uart="sysbus.uart0",
        renode_elf_loader=f"{_RENODE}/load_flash_esp32.resc", renode_slot_loader=None,
        cross_board=cross_board, expected_option_bytes=None,
        # POWERON on both cores, through the twin's reset-cause register.
        reset_cause_address=reset_cause_address, reset_cause_pin=reset_cause_pin,
        # The real mask ROM and two cores in serial: on a loaded host the
        # twin falls well behind the Cortex-M twins (as in Embr's profile).
        response_timeout_ms=20000,
        esp_chip=chip,
    )


#: Every deck board, in release order (the first is the default).
BOARDS: tuple[DeckBoard, ...] = (
    _stm32("stm32f411ce_blackpill", "Black Pill STM32F411CE (ARM Cortex-M4F)", "firmware",
           "blackpill-f411", "stm32f411", cross_board="stm32g474ce_weact",
           expected_option_bytes="0xaa0007"),
    _stm32("stm32g474ce_weact", "WeAct STM32G474CE (ARM Cortex-M4F)", "firmware-g474",
           "weact-g474", "stm32g474", cross_board="stm32f411ce_blackpill",
           expected_option_bytes="0x3aa00ff"),
    _rp2350("arm", "Pico 2 RP2350 (ARM Cortex-M33)", RP2350_ARM_FAMILY_ID, "arm_gcc",
            cross_board="rp2350_pico2_riscv"),
    _rp2350("riscv", "Pico 2 RP2350 (Hazard3 RISC-V)", RP2350_RISCV_FAMILY_ID, "riscv_gcc",
            cross_board="rp2350_pico2_arm"),
    _esp32("esp32p4_pico", "Waveshare ESP32-P4-Pico (ESP32-P4 RISC-V, ESP-IDF)", "esp32p4",
           "esp32p4-pico", cross_board="stm32f411ce_blackpill",
           # LP_CLKRST_RESET_CAUSE, through the LP_AON twin.
           reset_cause_address="0x50111010", reset_cause_pin="0x4080"),
    _esp32("esp32s3_feather", "Adafruit ESP32-S3 Feather (ESP32-S3 Xtensa, ESP-IDF)", "esp32s3",
           "esp32s3-feather", cross_board="esp32p4_pico",
           # RTC_CNTL_RESET_STATE, through the RTC_CNTL twin.
           reset_cause_address="0x60008038", reset_cause_pin="0x41"),
)

BY_NAME: dict[str, DeckBoard] = {b.name: b for b in BOARDS}
DEFAULT_BOARD = BOARDS[0].name
NAMES: tuple[str, ...] = tuple(BY_NAME)


def board(name: str) -> DeckBoard:
    """The board named @p name; ValueError naming the known ones otherwise."""
    try:
        return BY_NAME[name]
    except KeyError:
        raise ValueError(f"Unknown board '{name}'. Known: {', '.join(sorted(BY_NAME))}") from None


def main(argv: list[str]) -> int:
    # $GITHUB_ENV and $GITHUB_OUTPUT lines end in LF on Windows runners too.
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(newline="\n")
    if argv[:1] == ["names"]:
        print(json.dumps(list(NAMES)))
    elif argv[:1] == ["default"]:
        print(json.dumps([DEFAULT_BOARD]))
    elif argv[:1] == ["release-matrix"]:
        print(json.dumps([{"board": b.name, "tag": b.release_tag, "preset": b.release_preset} for b in BOARDS]))
    elif argv[:1] == ["presets"] and len(argv) == 2:
        b = board(argv[1])
        print(f"FW_DEBUG={b.debug_preset}\nFW_RELEASE={b.release_preset}")
        # ESP-IDF builds with Ninja on every host (not Visual Studio).
        print(f"FW_GENERATOR={'-G Ninja' if b.is_esp else ''}")
    else:
        print(__doc__, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
