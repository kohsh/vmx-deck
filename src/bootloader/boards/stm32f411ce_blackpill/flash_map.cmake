# The Black Pill's flash map, for the apps the bootloader starts (the deck's
# client_slot and the test apps): the app slot is sectors 4-7, and the
# bootloader's mailbox the top 64 bytes of RAM. bl_board.h holds the same
# values for C (VMXDECK_BL_*), and bl_board.c checks they agree.

set(VMXDECK_FLASH_SLOT_ADDRESS 0x08010000)
set(VMXDECK_FLASH_SLOT_SIZE    0x70000)
set(VMXDECK_FLASH_RAM_ADDRESS  0x20000000)
set(VMXDECK_FLASH_RAM_SIZE     0x20000)
# The board ID packages must carry for the bootloader to take them.
set(VMXDECK_FLASH_BOARD_ID     0x0F411B01)
