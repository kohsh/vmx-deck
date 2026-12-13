/**
 * @file mailbox.h
 * @ingroup embr_boot_contract
 * @brief The 64-byte RAM mailbox the bootloader and the app pass notes
 *        through. It survives a system or watchdog reset, not a power cut.
 *
 * It lives in the top 64 bytes of SRAM, outside every other section of both
 * images. It is valid only when its magic and CRC match; anything else
 * (power-up garbage) is replaced by an empty mailbox.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief Mailbox magic, `"EMMB"`. */
#define EMBR_BOOT_MAILBOX_MAGIC 0x424D4D45UL

/** @brief Request: enter update mode at the next boot (the 1200-baud touch). */
#define EMBR_BOOT_MAILBOX_REQ_ENTER_BOOTLOADER 0x00000001UL
/** @brief Note: this is the first boot after a host-driven update (D9). */
#define EMBR_BOOT_MAILBOX_REQ_FIRST_BOOT_AFTER_UPDATE 0x00000002UL

/** @name Reset causes (platform-independent; the bootloader maps RCC_CSR)
 *  @{ */
#define EMBR_BOOT_RESET_POWER    0x01UL
#define EMBR_BOOT_RESET_PIN      0x02UL
#define EMBR_BOOT_RESET_SOFTWARE 0x04UL
#define EMBR_BOOT_RESET_WATCHDOG 0x08UL
#define EMBR_BOOT_RESET_LOCKUP   0x10UL
/** @} */

/** @brief The number of crashes in a row that stop a confirmed app. */
#define EMBR_BOOT_MAILBOX_CRASH_LIMIT 5U

/* ==== Types =============================================================== */

/** @brief The mailbox. Every field is a 32-bit word; the CRC covers the rest. */
typedef struct embrBootMailbox
{
    /** @brief #EMBR_BOOT_MAILBOX_MAGIC. */
    uint32_t magic;
    /** @brief `EMBR_BOOT_MAILBOX_REQ_*` bits. */
    uint32_t requests;
    /** @brief Crashes of a confirmed app in a row; the app clears it when healthy. */
    uint32_t crashCount;
    /** @brief `EMBR_BOOT_RESET_*` of the last reset, for the app. */
    uint32_t resetCause;
    /** @brief The app's fault handler: the faulting address. */
    uint32_t lastFault;
    /** @brief The app's fault handler sets it to 1 before resetting. */
    uint32_t faultRecorded;
    /** @brief Resets of the bootloader itself (its own watchdog). */
    uint32_t bootloaderResets;
    /** @brief 1 while the bootloader runs update mode. */
    uint32_t inBootloader;
    /** @brief The last update-mode entry reason, for the app. */
    uint32_t lastEntryReason;
    /** @brief Reserved, 0. */
    uint32_t reserved[6];
    /** @brief CRC-32/MPEG-2 over the words above. */
    uint32_t crc;
} embrBootMailbox_t;

/* ==== Public Function Declarations ======================================== */

/** @brief True if @p pMailbox has its magic and a matching CRC. */
bool embrBootMailboxIsValid(const embrBootMailbox_t *pMailbox);

/** @brief Clears @p pMailbox to an empty, valid mailbox. */
void embrBootMailboxReset(embrBootMailbox_t *pMailbox);

/** @brief Recomputes the CRC after a change. */
void embrBootMailboxSeal(embrBootMailbox_t *pMailbox);

#ifdef __cplusplus
}
#endif
