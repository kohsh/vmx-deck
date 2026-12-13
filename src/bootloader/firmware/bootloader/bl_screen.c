/**
 * @file bl_screen.c
 * @ingroup vmxdeck_bl_firmware
 * @brief What the VMX Deck's bootloader says on its screen: why it is in
 *        update mode, what it is doing, why an upload stopped, and a
 *        progress bar, on Embr Boot's STM32F4 display.
 */

/* ==== Application Includes ================================================ */
#include "bl_screen.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/core/bl_session.h>
#include <embr/boot/port/stm32f4/display.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>
#include <string.h>

/* ==== Private Variables =================================================== */

/** @brief Why the bootloader is in update mode, by #embrBootEntryReason_t. */
static const char *const kReasonText[] = {
    NULL,
    "UPDATE REQUESTED",
    "KNOB HELD AT START",
    "NO APP INSTALLED",
    "LAST UPDATE UNFINISHED",
    "APP IS DAMAGED",
    "NEW APP DID NOT START",
    "APP KEEPS CRASHING",
};

/** @brief What it is doing, by #embrBootState_t. */
static const char *const kStateText[] = {
    "WAITING FOR COMPUTER", "UNKNOWN SIGNER",         "ERASING",
    "INSTALLING",           "INSTALLED - RESTARTING",
};

/** @brief Why the last upload stopped, by #embrBootStatus_t. */
static const char *const kErrorText[] = {
    NULL,
    NULL,
    "ERROR: UNSUPPORTED",
    "ERROR: BAD DATA",
    "ERROR: OUT OF ORDER",
    "ERROR: BAD IMAGE",
    "ERROR: WRONG BOARD",
    "ERROR: IMAGE TOO LARGE",
    "ERROR: BOOTLOADER TOO OLD",
    "ERROR: OUT OF RANGE",
    "ERROR: NOT ERASED",
    "ERROR: FLASH FAILED",
    "ERROR: IMAGE CORRUPTED",
    "ERROR: BAD SIGNATURE",
    "REFUSED: NOT ACCEPTED",
    "ERROR: POWER UNSAFE",
};

/** @brief "BOOTLOADER <major>.<minor>.<patch>". */
static char s_footer[32];

#define BL_ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

/* ==== Private Function Implementations ==================================== */

static const char *
blTextAt
(
    const char *const *ppTable,
    size_t             count,
    uint8_t            index
)
{
    return (index < count) ? ppTable[index] : NULL;
}

static char *
blAppendNumber
(
    char    *pOut,
    uint32_t value
)
{
    char   digits[10];
    size_t n = 0U;
    do
    {
        digits[n++]  = (char)('0' + (value % 10U));
        value       /= 10U;
    } while (value != 0U);
    while (n > 0U)
    {
        *pOut++ = digits[--n];
    }
    return pOut;
}

static void
blFormatFooter
(
    void
)
{
    static const char kPrefix[] = "BOOTLOADER ";
    char             *p         = s_footer;
    memcpy(p, kPrefix, sizeof kPrefix - 1U);
    p = blAppendNumber(
        p + sizeof kPrefix - 1U, (VMXDECK_BL_VERSION >> 24U) & 0xFFU
    );
    *p++ = '.';
    p    = blAppendNumber(p, (VMXDECK_BL_VERSION >> 16U) & 0xFFU);
    *p++ = '.';
    p    = blAppendNumber(p, VMXDECK_BL_VERSION & 0xFFFFU);
    *p   = '\0';
}

/* ==== Public Function Implementations ===================================== */

void
vmxDeckBlScreenShow
(
    void                 *pCtx,
    const embrBootView_t *pView
)
{
    (void)pCtx;
    const bool  bBusy = (pView->state == (uint8_t)EMBR_BOOT_STATE_ERASING) ||
                        (pView->state == (uint8_t)EMBR_BOOT_STATE_RECEIVING);
    const bool  bAsk  = pView->state == (uint8_t)EMBR_BOOT_STATE_CONSENT;
    const char *pError =
        blTextAt(kErrorText, BL_ARRAY_LEN(kErrorText), pView->lastError);
    embrBootScreen_t screen = {
        .pTitle = "VMX DECK UPDATE",
        .pLine1 =
            blTextAt(kReasonText, BL_ARRAY_LEN(kReasonText), pView->reason),
        .pLine2  = blTextAt(kStateText, BL_ARRAY_LEN(kStateText), pView->state),
        .pNotice = bAsk ? "PRESS KNOB TO ACCEPT" : pError,
        .bAlert  = !bAsk && (pError != NULL),
        .percent =
            (bBusy && (pError == NULL)) ? (int8_t)pView->percent : (int8_t)-1,
        .pFooter = s_footer,
    };
    embrBootPortDisplayDraw(&screen);
}

void
vmxDeckBlScreenStart
(
    const embrBootBsp_t *pBsp,
    uint8_t              reason
)
{
    blFormatFooter();
    if (embrBootPortDisplayInit(pBsp->pLcd))
    {
        const embrBootView_t first = {
            .state  = (uint8_t)EMBR_BOOT_STATE_IDLE,
            .reason = reason,
        };
        vmxDeckBlScreenShow(NULL, &first);
    }
}

void
vmxDeckBlScreenStop
(
    void
)
{
    embrBootPortDisplayStop();
}
