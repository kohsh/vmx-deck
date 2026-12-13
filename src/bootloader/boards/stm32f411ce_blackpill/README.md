# Bootloader Board (STM32F411CE Black Pill)

**Component** (C11, host and firmware). The board's flash map for the
bootloader: sectors 0-2 for the bootloader, the app slot in sectors 4-7 at
`0x08010000` (448 KB, body at `0x08010200`), the mailbox at
`0x2001FFC0` and the info block at `0x08000200`
(`vmxDeckBlBoardLayout()`). Pure data, so the host simulator uses the
same map as the firmware.

API: [`vmxdeck_bootloader_board`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bootloader__board.html).
