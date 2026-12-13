/**
 * @file bl_session.h
 * @ingroup vmxdeck_bootloader_core
 * @brief Update mode: answers the host's requests, runs uploads (consent,
 *        erase, writes, the final check) and says when to reset.
 *
 * The platform feeds received bytes to vmxDeckBlSessionFeed() and calls
 * vmxDeckBlSessionPoll() from its main loop. Long work (erases, the blank
 * check, the consent wait) advances a step per poll, so `GET_INFO` and
 * `STATUS` keep answering. See `docs/future_work/usb_bootloader_plan.md` §4.5.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <vmxdeck/boot_contract/mailbox.h>
#include <vmxdeck/bootloader_core/bl_boot.h>
#include <vmxdeck/bootloader_core/bl_hal.h>
#include <vmxdeck/bootloader_protocol/bl_frame.h>
#include <vmxdeck/firmware_image/image_header.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief What the platform should do after a poll. */
typedef enum vmxDeckBlSessionAction
{
    /** @brief Keep polling. */
    VMXDECK_BL_SESSION_CONTINUE = 0,
    /**
     * @brief Let the last response drain, then reset the chip. The mailbox
     *        already says whether to stay in the bootloader.
     */
    VMXDECK_BL_SESSION_RESET = 1,
} vmxDeckBlSessionAction_t;

/** @brief Internal steps of BEGIN's erase sequence. */
typedef enum vmxDeckBlEraseStep
{
    VMXDECK_BL_STEP_ZERO_MAGIC = 0,
    VMXDECK_BL_STEP_ERASE_START,
    VMXDECK_BL_STEP_ERASE_WAIT,
    VMXDECK_BL_STEP_BLANK_CHECK,
    VMXDECK_BL_STEP_WRITE_HEADER,
    VMXDECK_BL_STEP_MARK_OPEN,
} vmxDeckBlEraseStep_t;

/** @brief Update-mode state. Treat as opaque. */
typedef struct vmxDeckBlSession
{
    const vmxDeckBlHal_t    *pHal;
    const vmxDeckBlConfig_t *pConfig;
    vmxDeckMailbox_t        *pMailbox;
    vmxDeckBlDecoder_t       decoder;
    uint8_t                  tx[VMXDECK_BL_MAX_ENCODED_FRAME];
    /** @brief The header of the upload in progress. */
    uint8_t header[VMXDECK_FW_HEADER_SIZE];

    vmxDeckBlState_t         state;
    vmxDeckBlEntryReason_t   reason;
    uint8_t                  appStatus;
    uint8_t                  uploadStatus;
    uint8_t                  lastError;
    vmxDeckBlSessionAction_t pendingAction;

    /** @brief The app was valid and confirmed at boot (for the idle timeout). */
    bool bAppConfirmedAtBoot;
    /** @brief A BEGIN has arrived (no idle timeout after one). */
    bool bBeginSeen;
    /** @brief The upload needs (or got) consent. */
    bool bNeedsConsent;
    /** @brief The button was down at the last poll (for press edges). */
    bool bButtonWasDown;
    /** @brief ABORT arrived during an erase. */
    bool bAbortPending;

    uint32_t             enteredMs;
    uint32_t             consentStartMs;
    vmxDeckBlEraseStep_t eraseStep;
    /** @brief Index into the layout's sectors of the sector being erased. */
    uint8_t eraseSector;
    /** @brief Index one past the last sector the body needs. */
    uint8_t eraseSectorEnd;
    /** @brief Next address to blank-check. */
    uint32_t blankCursor;
    /** @brief Bytes erased or written so far, for STATUS. */
    uint32_t progressDone;
    /** @brief Total for STATUS. */
    uint32_t progressTotal;
    /** @brief What the screen shows now. */
    vmxDeckBlView_t view;
} vmxDeckBlSession_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Starts update mode after the boot decision @p pBoot.
 * @param pSession The session to start.
 * @param pHal     The platform; must outlive the session.
 * @param pConfig  The configuration; must outlive the session.
 * @param pMailbox The mailbox, kept up to date and sealed.
 * @param pBoot    The boot decision that led here.
 */
void vmxDeckBlSessionInit(
    vmxDeckBlSession_t          *pSession,
    const vmxDeckBlHal_t        *pHal,
    const vmxDeckBlConfig_t     *pConfig,
    vmxDeckMailbox_t            *pMailbox,
    const vmxDeckBlBootResult_t *pBoot
);

/** @brief Feeds bytes received from the host; requests are answered at once. */
void vmxDeckBlSessionFeed(
    vmxDeckBlSession_t *pSession,
    const uint8_t      *pData,
    size_t              len
);

/** @brief Advances long work and timeouts. */
vmxDeckBlSessionAction_t vmxDeckBlSessionPoll(vmxDeckBlSession_t *pSession);

#ifdef __cplusplus
}
#endif
