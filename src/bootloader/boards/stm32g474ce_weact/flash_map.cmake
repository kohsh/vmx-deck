# The WeAct STM32G474CE's flash map, for the apps the bootloader starts (the
# deck's client and the test apps): pages 0-23 (48 KB) are the bootloader, pages
# 24-255 (464 KB) at 0x0800C000 are the app slot, the bootloader's info block
# is at 0x08000200, and its mailbox is the top 64 bytes of RAM. bl_board.h
# holds the same values for C (VMXDECK_BL_*), and bl_board.c checks they agree.

set(VMXDECK_FLASH_SLOT_ADDRESS 0x0800C000)
set(VMXDECK_FLASH_SLOT_SIZE    0x74000)
set(VMXDECK_FLASH_RAM_ADDRESS  0x20000000)
set(VMXDECK_FLASH_RAM_SIZE     0x20000)
# The bootloader's info block, after its vector table.
set(VMXDECK_FLASH_INFO_BLOCK_ADDRESS 0x08000200)
# The board ID packages must carry for the bootloader to take them.
set(VMXDECK_FLASH_BOARD_ID     0x04740B01)
