# Bootloader Board (STM32F411CE Black Pill)

**Component** (C11, host and firmware). The board's flash map for the
bootloader: sectors 0-2 for the bootloader, the app slot in sectors 4-7 at
`0x08010000` (448 KB, body at `0x08010200`), the mailbox at
`0x2001FFC0` and the info block at `0x08000200`
(`vmxDeckBlBoardLayout()`), for [Embr Boot](../../../embr/README.md); and the
VMX Deck bootloader's identity on this board: its board ID and its USB
identity (`bl_usb_identity.h`, chosen so released deck hosts ignore its port).
Pure data, so the host simulator uses the same map as the firmware.

API: [`vmxdeck_bootloader_board`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bootloader__board.html).
