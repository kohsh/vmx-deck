# The Waveshare ESP32-P4-Pico's 16 MB flash: ESP-IDF's 2nd-stage bootloader
# (Embr Boot's boot decision) at 0x2000, then the family's partitions
# (../esp32_common/flash_map.cmake). RAM: L2MEM 0x4FF00000..0x4FFBFFFF
# (ESP-IDF places the app).

set(VMXDECK_FLASH_RAM_ADDRESS  0x4FF00000)
set(VMXDECK_FLASH_RAM_SIZE     0xC0000)
# ESP-IDF's merged image (esptool merge_bin): the 2nd-stage bootloader's offset
# and the flash size.
set(VMXDECK_FLASH_ESP_BOOTLOADER_OFFSET 0x2000)
set(VMXDECK_ESP_FLASH_SIZE "16MB")
set(VMXDECK_FLASH_BOARD_ID     0xE5329401)
include("${CMAKE_CURRENT_LIST_DIR}/../esp32_common/flash_map.cmake")
