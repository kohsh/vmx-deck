# The Raspberry Pi Pico 2 (RP2350)'s flash map, for both ISAs (each board's
# flash_map.cmake sets its board ID first):
# - Bootloader: 0x10000000..0x1000FFFF (64 KB, 4 KB sectors 0..15)
# - State sector: 0x10010000..0x10010FFF (4 KB, sector 16)
# - App slot: 0x10011000..0x103FFFFF (4028 KB, sectors 17..1023)
# - Info block: 0x10000200
# - RAM: 0x20000000..0x20081FFF (520 KB); mailbox at 0x20081FC0 (top 64 bytes)

set(VMXDECK_FLASH_SLOT_ADDRESS 0x10011000)
set(VMXDECK_FLASH_SLOT_SIZE    0x3EF000)
set(VMXDECK_FLASH_RAM_ADDRESS  0x20000000)
set(VMXDECK_FLASH_RAM_SIZE     0x82000)
set(VMXDECK_FLASH_INFO_BLOCK_ADDRESS 0x10000200)
