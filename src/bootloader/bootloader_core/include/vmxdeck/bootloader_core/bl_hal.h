/**
 * @file bl_hal.h
 * @ingroup vmxdeck_bootloader_core
 * @brief What the bootloader core needs from a platform, and how it is
 *        configured.
 *
 * The core never touches hardware: the STM32F4 bootloader implements these
 * functions on registers, and the host simulator on a strict fake flash. The
 * core never resets the chip or jumps either; it returns what to do and the
 * platform does it.
 *
 * @defgroup vmxdeck_bootloader_core Bootloader Core (C11)
 * @brief The platform-free bootloader: the boot decision and the update-mode session, over a HAL that the firmware or the host simulator supplies.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <vmxdeck/bootloader_core/bl_layout.h>
#include <vmxdeck/bootloader_protocol/bl_protocol.h>
#include <vmxdeck/firmware_image/image_crypto.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief The most public keys a bootloader holds. */
#define VMXDECK_BL_MAX_KEYS 2U

/*
 * The option-byte report (`INFO` offset 60, vmxDeckBlHal_t::optionBytes):
 * bits 0-7 one per write-protected sector, bits 8-9 the raw BOR_LEV field
 * (0b00 = level 3, about 2.7 V; 0b11 = off), bits 16-23 the RDP byte
 * (0xAA = level 0).
 */
/** @brief Option-byte report: write-protected sectors field. */
#define VMXDECK_BL_OPT_WRP_MASK 0xFFUL
/** @brief Option-byte report: raw BOR_LEV field position. */
#define VMXDECK_BL_OPT_BOR_SHIFT 8U
/** @brief Option-byte report: raw BOR_LEV field mask. */
#define VMXDECK_BL_OPT_BOR_MASK 0x3UL
/** @brief Option-byte report: RDP byte position. */
#define VMXDECK_BL_OPT_RDP_SHIFT 16U

/* ==== Types =============================================================== */

/** @brief The state of a background erase. */
typedef enum vmxDeckBlEraseState
{
    VMXDECK_BL_ERASE_DONE  = 0,
    VMXDECK_BL_ERASE_BUSY  = 1,
    VMXDECK_BL_ERASE_ERROR = 2,
} vmxDeckBlEraseState_t;

/** @brief What the bootloader's screen shows. */
typedef struct vmxDeckBlView
{
    /** @brief #vmxDeckBlState_t. */
    uint8_t state;
    /** @brief #vmxDeckBlEntryReason_t. */
    uint8_t reason;
    /** @brief 0–100 during an erase or upload. */
    uint8_t percent;
    /** @brief The last error, a #vmxDeckBlStatus_t (0 if none). */
    uint8_t lastError;
} vmxDeckBlView_t;

/** @brief The platform's functions. All are required unless marked optional. */
typedef struct vmxDeckBlHal
{
    /** @brief Passed to every function. */
    void *pCtx;

    /** @brief Reads flash (a weakly programmed bit may read either way). */
    void (*flashRead)(void *pCtx, uint32_t address, uint8_t *pOut, size_t len);
    /**
     * @brief Programs one aligned word (clearing bits only), blocking.
     * @return False on a flash error flag.
     */
    bool (*flashProgramWord)(void *pCtx, uint32_t address, uint32_t value);
    /** @brief Starts erasing the sector with controller number @p sectorIndex. */
    bool (*flashEraseStart)(void *pCtx, uint8_t sectorIndex);
    /** @brief Polls the erase started last. */
    vmxDeckBlEraseState_t (*flashErasePoll)(void *pCtx);
    /** @brief CRC-32/MPEG-2 of @p len bytes of flash at @p address, from the reset value. */
    uint32_t (*flashCrc)(void *pCtx, uint32_t address, uint32_t len);

    /** @brief Milliseconds since an arbitrary start (wraps). */
    uint32_t (*nowMs)(void *pCtx);
    /** @brief Refreshes the watchdog. */
    void (*watchdogKick)(void *pCtx);
    /** @brief True while the update button (the volume knob or KEY) is down. */
    bool (*buttonDown)(void *pCtx);
    /** @brief Sends bytes to the host. */
    void (*transportWrite)(void *pCtx, const uint8_t *pData, size_t len);
    /** @brief Optional: shows @p pView on the screen. */
    void (*display)(void *pCtx, const vmxDeckBlView_t *pView);
    /** @brief The option-byte report for `INFO` (vmxDeckBlInfo_t::optionBytes). */
    uint32_t (*optionBytes)(void *pCtx);
} vmxDeckBlHal_t;

/** @brief The bootloader's configuration. */
typedef struct vmxDeckBlConfig
{
    /** @brief The memory map. */
    const vmxDeckBlLayout_t *pLayout;
    /** @brief The board ID images must carry. */
    uint32_t boardId;
    /** @brief The bootloader's own version. */
    uint32_t bootloaderVersion;
    /** @brief `VMXDECK_BL_CAP_*` bits reported in `INFO`. */
    uint32_t capabilities;
    /** @brief The bootloader's git commit (for `INFO`). */
    uint8_t gitSha[20];
    /** @brief The MCU's unique ID. */
    uint8_t uid[VMXDECK_BL_UID_SIZE];
    /** @brief Number of public keys. */
    uint8_t keyCount;
    /** @brief The key ID of each public key. */
    uint8_t keyIds[VMXDECK_BL_MAX_KEYS];
    /** @brief Ed25519 public keys. */
    uint8_t publicKeys[VMXDECK_BL_MAX_KEYS][VMXDECK_FW_PUBLIC_KEY_SIZE];
    /** @brief Refuse writes unless BOR is at level 3 (raw BOR_LEV 0b00, D11). */
    bool bRequireBor;
    /** @brief How long the button must be held at reset. */
    uint32_t buttonHoldMs;
    /** @brief Update mode returns to a confirmed app after this long without `BEGIN`. */
    uint32_t idleTimeoutMs;
    /** @brief How long the consent prompt waits for a press. */
    uint32_t consentTimeoutMs;
} vmxDeckBlConfig_t;

/* ==== Public Function Declarations ======================================== */

/** @brief Fills @p pConfig with the plan's defaults for @p pLayout (no keys). */
void vmxDeckBlConfigDefaults(
    vmxDeckBlConfig_t       *pConfig,
    const vmxDeckBlLayout_t *pLayout
);

#ifdef __cplusplus
}
#endif
