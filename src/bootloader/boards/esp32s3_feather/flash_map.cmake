# The Adafruit ESP32-S3 Feather's 4 MB flash (partitions.csv):
# - ESP-IDF 2nd-stage bootloader (Embr Boot's boot decision): 0x0
# - Partition table: 0x10000
# - nvs 0x11000, bl_info (the info block) 0x17000, bl_state (state sector) 0x18000
# - factory (update mode): 0x20000..0x8EFFF
# - App slot: 0x8FE00..0x28FFFF (header in embr_hdr, body = ota_0 at 0x90000)
# - RAM: internal SRAM 0x3FC88000..0x3FCEFFFF (ESP-IDF places the app; the mailbox is
#   RTC memory, embr/boot/port/espidf/handoff.h)

set(VMXDECK_FLASH_SLOT_ADDRESS 0x8FE00)
set(VMXDECK_FLASH_SLOT_SIZE    0x200200)
set(VMXDECK_FLASH_RAM_ADDRESS  0x3FC88000)
set(VMXDECK_FLASH_RAM_SIZE     0x68000)
set(VMXDECK_FLASH_INFO_BLOCK_ADDRESS 0x17000)
set(VMXDECK_FLASH_STATE_ADDRESS 0x18000)
# ESP-IDF's merged image (esptool merge_bin): the 2nd-stage bootloader's offset
# and the flash size.
set(VMXDECK_FLASH_ESP_BOOTLOADER_OFFSET 0x0)
set(VMXDECK_ESP_FLASH_SIZE "4MB")
set(VMXDECK_FLASH_BOARD_ID     0xE5325301)
