# Bootloader Board (Raspberry Pi Pico 2 — RP2350 ARM Cortex-M33)

**Component** (C11, host and firmware). The board's flash map for the
bootloader: 4 KB sectors 0–15 (64 KB) for the bootloader (`PICOBIN` `IMAGE_DEF`
plus `embrBootInfoBlock_t` at `0x10000200`), dedicated state sector 16 at
`0x10010000` (4 KB, 256-byte page granule and stride), the app slot in sectors
17–1023 at `0x10011000` (`0x3EF000`, body at `0x10011200`), and the mailbox at
`0x20081FC0` (`vmxDeckBlBoardLayout()`), for
[Embr Boot](https://github.com/kohsh/embr#readme).

The code, `bootloader.ld` and the flash map are the Pico 2's
(`../rp2350_pico2_common/`, shared with the [RISC-V build](../rp2350_pico2_riscv/README.md));
this directory holds the ISA's board ID and architecture
(`bl_board_params.h`, `flash_map.cmake`).

API: [`vmxdeck_bootloader_board`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bootloader__board.html).
