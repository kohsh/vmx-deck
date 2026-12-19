# Future Work

Plans that haven't been executed yet, ready to hand off to an agent. Once a
plan is complete, move it to [`../agent_archive/`](../agent_archive/).

| Plan | Status | What's left |
| :-- | :-- | :-- |
| [`bootloader_validation_plan.md`](bootloader_validation_plan.md) | Proposed | The bootloader checks still open after 0.5.0: the rest of the crash simulator, the fuzzers, coverage, size and soak gates in Embr, and the bench checks on the deck's board (HW-01, HW-04 to HW-14; HW-02 and HW-03 passed) |
| [`multi_board_plan.md`](multi_board_plan.md) | Proposed | Extending Embr (`v2.0.0+`) and VMX Deck to support STM32G474CEU6, Raspberry Pi Pico 2 (RP2350 ARM & RISC-V), ESP32-P4, and ESP32-S3 as first-class USB-C boards (HAL, Embr Boot, CMake/SDKs, Renode/QEMU, workbench, multi-board desktop app updates & releases) |
