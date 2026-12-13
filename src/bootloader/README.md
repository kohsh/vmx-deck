# USB Bootloader

**Container group** (C11 firmware, C++20 host). The USB bootloader, its test
apps and the host-side updater, built and tested apart from the deck's own
firmware and apps until its test results are accepted
([plan](../../docs/future_work/usb_bootloader_plan.md)). Nothing outside
`src/bootloader/` and `tests/bootloader/` links these targets.

Shared C11 libraries (host and firmware):

- [Firmware Image](firmware_image/README.md): the image header, CRC, body hash, signatures
- [Bootloader Protocol](bootloader_protocol/README.md): the frozen wire protocol
- [Boot Contract](boot_contract/README.md): the slot words, mailbox and info block
- [Bootloader Core](bootloader_core/README.md): the boot decision and the update session
- [Bootloader Board](boards/stm32f411ce_blackpill/README.md): the Black Pill's flash map

Host (C++20):

- [Firmware Update](firmware_update/README.md): packages, the protocol client, the updater
- [fwtool](fwtool/README.md): the test host CLI

Firmware (STM32F411):

- [Bootloader Platform](firmware/platform/README.md): chip, flash and bare-metal USB services
- [Bootloader Firmware](firmware/bootloader/README.md): the bootloader image
- [Bootloader Test Apps](firmware/test_app/README.md): five apps that exercise the boot contract

Tested by the host simulator in [tests/bootloader](../../tests/bootloader/README.md)
and in Renode by `sim/renode/run_bootloader_e2e.py`.
