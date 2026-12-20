# The Waveshare ESP32-P4-Pico's 16 MB flash (partitions.csv):
# - ESP-IDF 2nd-stage bootloader (Embr Boot's boot decision): 0x2000
# - Partition table: 0x10000
# - nvs 0x11000, bl_info (the info block) 0x17000, bl_state (state sector) 0x18000
# - factory (update mode): 0x20000..0x8EFFF
# - App slot: 0x8FE00..0x28FFFF (header in embr_hdr, body = ota_0 at 0x90000)
# - RAM: L2MEM 0x4FF00000..0x4FFBFFFF (ESP-IDF places the app; the mailbox is
#   RTC memory, embr/boot/port/espidf/handoff.h)

set(VMXDECK_FLASH_SLOT_ADDRESS 0x8FE00)
set(VMXDECK_FLASH_SLOT_SIZE    0x200200)
set(VMXDECK_FLASH_RAM_ADDRESS  0x4FF00000)
set(VMXDECK_FLASH_RAM_SIZE     0xC0000)
set(VMXDECK_FLASH_INFO_BLOCK_ADDRESS 0x17000)
set(VMXDECK_FLASH_STATE_ADDRESS 0x18000)
# ESP-IDF's merged image (esptool merge_bin): the 2nd-stage bootloader's offset
# and the flash size.
set(VMXDECK_FLASH_ESP_BOOTLOADER_OFFSET 0x2000)
set(VMXDECK_ESP_FLASH_SIZE "16MB")
set(VMXDECK_FLASH_BOARD_ID     0xE5329401)
