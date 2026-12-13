/**
 * @file bl_chip.h
 * @ingroup vmxdeck_bl_platform
 * @brief STM32F411 chip services for the bootloader and its test apps:
 *        reset causes, the unique ID, the CRC unit, the watchdog, the knob
 *        button, option bytes, resets and the jump to the app.
 *
 * @defgroup vmxdeck_bl_platform Bootloader Platform (STM32F411, C11)
 * @brief Register-level chip, flash and USB services shared by the
 * bootloader firmware and the test apps. Nothing here calls into flash
 * while it is being erased, so the bootloader can run it from RAM.
 * @{
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Reads and clears the reset flags.
 * @return EMBR_BOOT_RESET_* bits (boot_contract/mailbox.h).
 */
uint32_t vmxDeckBlChipTakeResetCause(void);

/** @brief Copies the 96-bit unique device ID. */
void vmxDeckBlChipUid(uint8_t uid[12]);

/**
 * @brief CRC-32/MPEG-2 of @p len bytes (a multiple of 4) at @p address,
 *        word by word on the CRC unit.
 */
uint32_t vmxDeckBlChipCrc(uint32_t address, uint32_t len);

/** @brief Starts the independent watchdog (about @p timeoutMs, up to 8 s). */
void vmxDeckBlChipWatchdogStart(uint32_t timeoutMs);

/** @brief Feeds the watchdog (harmless if it isn't running). */
void vmxDeckBlChipWatchdogKick(void);

/** @brief Sets up the knob button input (PB3, active low, pulled up). */
void vmxDeckBlChipButtonInit(void);

/** @brief True while the knob button is pressed. */
bool vmxDeckBlChipButtonDown(void);

/** @brief The option-byte report (see VMXDECK_BL_OPT_* in bl_hal.h). */
uint32_t vmxDeckBlChipOptionBytes(void);

/** @brief Resets the chip (SYSRESETREQ). */
_Noreturn void vmxDeckBlChipReset(void);

/**
 * @brief Starts the app: vector table at @p vectorTable, stack @p sp, entry
 *        @p entry. Call with interrupts and peripherals as at reset.
 */
_Noreturn void
vmxDeckBlChipJump(uint32_t vectorTable, uint32_t sp, uint32_t entry);

/** @brief A busy wait of about @p ms milliseconds at the reset clock (16 MHz HSI). */
void vmxDeckBlChipDelayAtResetClock(uint32_t ms);

#ifdef __cplusplus
}
#endif

/** @} */
