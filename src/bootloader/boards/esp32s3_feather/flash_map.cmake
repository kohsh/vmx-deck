# The Adafruit ESP32-S3 Feather's 4 MB flash: ESP-IDF's 2nd-stage bootloader
# (Embr Boot's boot decision) at 0x0, then the family's partitions
# (../esp32_common/flash_map.cmake). RAM: internal SRAM 0x3FC88000..0x3FCEFFFF
# (ESP-IDF places the app).

set(VMXDECK_FLASH_RAM_ADDRESS  0x3FC88000)
set(VMXDECK_FLASH_RAM_SIZE     0x68000)
# ESP-IDF's merged image (esptool merge_bin): the 2nd-stage bootloader's offset
# and the flash size.
set(VMXDECK_FLASH_ESP_BOOTLOADER_OFFSET 0x0)
set(VMXDECK_ESP_FLASH_SIZE "4MB")
set(VMXDECK_FLASH_BOARD_ID     0xE5325301)
include("${CMAKE_CURRENT_LIST_DIR}/../esp32_common/flash_map.cmake")
