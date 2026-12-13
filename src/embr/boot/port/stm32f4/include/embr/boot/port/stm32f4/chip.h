/**
 * @file chip.h
 * @ingroup embr_boot_port_stm32f4
 * @brief The STM32F4 itself: reset causes, the unique ID, the CRC unit, the
 *        watchdog, option bytes, the vector table, resets and the jump to an
 *        app. Nothing here depends on the board.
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
 * @brief The reset causes since the last call (EMBR_BOOT_RESET_* in
 *        mailbox.h), clearing the flags.
 */
uint32_t embrBootPortChipTakeResetCause(void);

/** @brief Copies the 96-bit unique device ID. */
void embrBootPortChipUid(uint8_t uid[12]);

/**
 * @brief The CRC unit's CRC-32/MPEG-2 over @p len bytes (whole words) at
 *        @p address, feeding the watchdog as it goes.
 */
uint32_t embrBootPortChipCrc(uint32_t address, uint32_t len);

/** @brief Starts the independent watchdog (about @p timeoutMs, up to 8 s). */
void embrBootPortChipWatchdogStart(uint32_t timeoutMs);

/** @brief Feeds the watchdog (harmless if it isn't running). */
void embrBootPortChipWatchdogKick(void);

/** @brief The option-byte report (see EMBR_BOOT_OPT_* in bl_hal.h). */
uint32_t embrBootPortChipOptionBytes(void);

/**
 * @brief Copies the vector table at @p flashBase to RAM and points VTOR at
 *        it, so no interrupt fetches from flash during an erase.
 */
void embrBootPortChipVectorsToRam(uint32_t flashBase);

/** @brief Resets the chip (SYSRESETREQ). */
_Noreturn void embrBootPortChipReset(void);

/**
 * @brief Starts the app: interrupts off and cleared, VTOR at
 *        @p vectorTable, the stack at @p sp, then @p entry.
 */
_Noreturn void
embrBootPortChipJump(uint32_t vectorTable, uint32_t sp, uint32_t entry);

#ifdef __cplusplus
}
#endif
