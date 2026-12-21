# USB Bootloader

**Container group** (C11 firmware). The VMX Deck's USB bootloader, built on
[Embr](https://github.com/kohsh/embr#readme) Boot ([design](https://github.com/kohsh/embr/blob/main/docs/design/embr_boot_design.md)), and its
test apps. The deck's firmware runs from the bootloader's slot; nothing
outside `src/bootloader/` and `tests/bootloader/` links
`vmxdeck::bootloader_board` or `vmxdeck::bootloader_bsp` (the deck's `client`
links with `boards/<board>/flash_map.cmake` and links Embr's `embr::boot_app`,
while `host_service`, `app_core` and `client_front_panel_sim` link Embr's
`embr::boot_update` and `embr::boot_bench`).

Embr Boot's C11 libraries (host and firmware), and this deck's board:

- [Embr Boot Image](https://github.com/kohsh/embr/blob/main/src/boot/image/README.md): the image header, CRC, body hash, signatures
- [Embr Boot Protocol](https://github.com/kohsh/embr/blob/main/src/boot/protocol/README.md): the frozen wire protocol
- [Embr Boot Contract](https://github.com/kohsh/embr/blob/main/src/boot/contract/README.md): the slot words, mailbox and info block
- [Embr Boot Core](https://github.com/kohsh/embr/blob/main/src/boot/core/README.md): the boot decision and the update session
- Bootloader Boards (flash map and firmware BSP per board):
  - [WeAct STM32F411CE Black Pill](boards/stm32f411ce_blackpill/README.md)
  - [WeAct STM32G474CE](boards/stm32g474ce_weact/README.md)
  - [Raspberry Pi Pico 2 (ARM)](boards/rp2350_pico2_arm/README.md)
  - [Raspberry Pi Pico 2 (RISC-V)](boards/rp2350_pico2_riscv/README.md)
  - [Waveshare ESP32-P4-Pico](boards/esp32p4_pico/README.md)
  - [Adafruit ESP32-S3 Feather](boards/esp32s3_feather/README.md)

Embr Boot's host side (C++20):

- [Embr Boot Update](https://github.com/kohsh/embr/blob/main/src/boot/update/README.md): packages, the protocol client, the updater
- [Embr Boot Tool](https://github.com/kohsh/embr/blob/main/src/boot/tool/README.md): the test host CLI

Firmware:

- Embr Boot Ports: [STM32F4](https://github.com/kohsh/embr/blob/main/src/boot/port/stm32f4/README.md),
  [STM32G4](https://github.com/kohsh/embr/blob/main/src/boot/port/stm32g4/README.md),
  [RP2350](https://github.com/kohsh/embr/blob/main/src/boot/port/rp2350/README.md), and
  [ESP-IDF](https://github.com/kohsh/embr/blob/main/src/boot/port/espidf/README.md)
- [Bootloader Firmware](firmware/bootloader/README.md): the bootloader image
- [Bootloader Test Apps](firmware/test_app/README.md): five apps that exercise the boot contract

Each board's directory in `boards/` holds only its own values: its
`flash_map.cmake` (the map the deck's `client` and the test apps link with,
which the root CMakeLists.txt loads with the board), its
`bl_board_params.h` (board ID, sectors, clocks, pins) and its chip's port
headers. The code is its family's, built by `boards/CMakeLists.txt`:
`stm32_common/`, `rp2350_pico2_common/` or `esp32_common/` (`bl_board.c`,
which checks the flash map against `bl_board.h`, and `bl_bsp.c`).

Tested by the host simulator in [tests/bootloader](../../tests/bootloader/README.md)
and in Renode by `sim/renode/run_bootloader_e2e.py` (Embr Boot's scenarios on
this board, then the deck's own app installed through the bootloader).
