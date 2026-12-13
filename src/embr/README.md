# Embr

**Framework** (C11 firmware, C++20 host). Reusable embedded building blocks,
free of any one product or board: a product supplies its board's wiring and
memory map, its identity and its keys, and builds on these. Nothing in
`src/embr/` links a product's target.

Embr Boot, a signed single-slot USB bootloader:

- [Embr Boot Image](boot/image/README.md): the image header, CRC, body hash, signatures
- [Embr Boot Protocol](boot/protocol/README.md): the frozen wire protocol
- [Embr Boot Contract](boot/contract/README.md): the slot words, mailbox and info block
- [Embr Boot Core](boot/core/README.md): the boot decision and the update session
- [Embr Boot Update](boot/update/README.md) (host): packages, the protocol client, the updater
- [Embr Boot Tool](boot/tool/README.md) (host): the command-line host
- [Embr Boot Port: STM32F4](boot/port/stm32f4/README.md) (firmware): the lite HAL, configured by a board's BSP

The VMX Deck's bootloader ([USB Bootloader](../bootloader/README.md)) is the
first product built on it.
