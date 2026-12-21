# An ESP32 board's flash map, the same on every one (partitions.csv), after
# its own flash_map.cmake has set its board ID, RAM, flash size and
# 2nd-stage bootloader offset:
# - Partition table: 0x10000
# - nvs 0x11000, bl_info (the info block) 0x17000, bl_state (state sector) 0x18000
# - factory (update mode): 0x20000..0x8EFFF
# - App slot: 0x8FE00..0x28FFFF (header in embr_hdr, body = ota_0 at 0x90000)
# The mailbox is RTC memory (embr/boot/port/espidf/handoff.h).

set(VMXDECK_FLASH_SLOT_ADDRESS 0x8FE00)
set(VMXDECK_FLASH_SLOT_SIZE    0x200200)
set(VMXDECK_FLASH_INFO_BLOCK_ADDRESS 0x17000)
set(VMXDECK_FLASH_STATE_ADDRESS 0x18000)
