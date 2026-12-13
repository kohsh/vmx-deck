/**
 * @file main.c
 * @ingroup vmxdeck_bl_firmware
 * @brief The VMX Deck USB bootloader on the STM32F411CE.
 *
 * The fast path decides at the reset clock, with nothing started but the
 * watchdog, the CRC unit and the button input, and jumps to the app from
 * there (plan §4.7). Update mode starts the clocks and USB, then feeds the
 * host's bytes to the session until it asks for a reset.
 *
 * @defgroup vmxdeck_bl_firmware Bootloader Firmware (STM32F411)
 * @brief The bootloader image: Embr Boot's core wired to the STM32F4 port
 * (@ref embr_boot_port_stm32f4) and the Black Pill's BSP. All code but the reset handler
 * runs from RAM (bootloader.ld), so flash erases never stall it.
 * @{
 */

/* ==== Library Includes ==================================================== */
#include <embr/boot/contract/info_block.h>
#include <embr/boot/contract/mailbox.h>
#include <embr/boot/core/bl_boot.h>
#include <embr/boot/core/bl_session.h>
#include <embr/boot/port/stm32f4/button.h>
#include <embr/boot/port/stm32f4/chip.h>
#include <embr/boot/port/stm32f4/clock.h>
#include <embr/boot/port/stm32f4/display.h>
#include <embr/boot/port/stm32f4/flash.h>
#include <embr/boot/port/stm32f4/usb_cdc.h>
#include <embr/boot/protocol/bl_protocol.h>
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>
#include <vmxdeck/bootloader_board/bl_usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <string.h>

/* ==== Build Configuration ================================================= */

#ifndef VMXDECK_BL_VERSION
#error "VMXDECK_BL_VERSION must be defined by the build"
#endif
#ifndef VMXDECK_BL_INFO_CRC
#error "VMXDECK_BL_INFO_CRC must be defined by the build"
#endif
#ifndef VMXDECK_BL_REQUIRE_BOR
#define VMXDECK_BL_REQUIRE_BOR 1
#endif

/* ==== Private Macros ====================================================== */

/** @brief The watchdog timeout (plan §4.6: about 8 s nominal). */
#define BL_WATCHDOG_MS 8000U
/** @brief The test signing key's ID and public key (tests/bootloader/keys). */
#define BL_TEST_KEY_ID 0U

/* ==== Shared Memory ======================================================= */

/** @brief The mailbox, kept across resets (bootloader.ld: the top of RAM). */
__attribute__((
    section(".vmxdeck_mailbox"),
    used
)) static embrBootMailbox_t s_mailbox;

/** @brief The info block at 0x08000200 (plan §5.4). */
__attribute__((section(".vmxdeck_info_block"), used))
const embrBootInfoBlock_t gVmxDeckInfoBlock = {
    .magic             = EMBR_BOOT_INFO_BLOCK_MAGIC,
    .bootloaderVersion = VMXDECK_BL_VERSION,
    .protocolVersion =
        (EMBR_BOOT_PROTOCOL_MAJOR << 16U) | EMBR_BOOT_PROTOCOL_MINOR,
    .capabilities = EMBR_BOOT_CAP_ED25519 | EMBR_BOOT_CAP_RESUME |
                    EMBR_BOOT_CAP_CONSENT | EMBR_BOOT_CAP_CRASH_REPORT,
    .boardId      = VMXDECK_BL_BOARD_ID,
    .reserved     = {0U, 0U},
    .crc          = VMXDECK_BL_INFO_CRC,
};

/* ==== Private Variables =================================================== */

static embrBootConfig_t     s_config;
static embrBootBootResult_t s_boot;
static embrBootSession_t    s_session;
static const embrBootBsp_t *s_pBsp = NULL;

/** @brief Ed25519 public key of the test signing key. */
static const uint8_t kTestPublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE] = {
    0xed, 0x54, 0xa5, 0x9f, 0xb1, 0xac, 0x3a, 0x51, 0x23, 0x93, 0x51,
    0x36, 0x29, 0x41, 0xb8, 0x68, 0xe8, 0x5a, 0x60, 0xe3, 0xd7, 0xb2,
    0x48, 0x5d, 0x82, 0x88, 0x21, 0xdc, 0x7a, 0x69, 0xc2, 0x79,
};

/* ==== HAL Implementation ================================================== */

static void
halFlashRead
(
    void    *pCtx,
    uint32_t address,
    uint8_t *pOut,
    size_t   len
)
{
    (void)pCtx;
    (void)memcpy(pOut, (const void *)address, len);
}

static bool
halFlashProgramWord
(
    void    *pCtx,
    uint32_t address,
    uint32_t value
)
{
    (void)pCtx;
    return embrBootPortFlashProgramWord(s_pBsp->pLayout, address, value);
}

static bool
halFlashEraseStart
(
    void   *pCtx,
    uint8_t sectorIndex
)
{
    (void)pCtx;
    return embrBootPortFlashEraseStart(s_pBsp->pLayout, sectorIndex);
}

static embrBootEraseState_t
halFlashErasePoll
(
    void *pCtx
)
{
    (void)pCtx;
    return embrBootPortFlashErasePoll();
}

static uint32_t
halFlashCrc
(
    void    *pCtx,
    uint32_t address,
    uint32_t len
)
{
    (void)pCtx;
    return embrBootPortChipCrc(address, len);
}

static uint32_t
halNowMs
(
    void *pCtx
)
{
    (void)pCtx;
    return embrBootPortClockNowMs();
}

static void
halWatchdogKick
(
    void *pCtx
)
{
    (void)pCtx;
    embrBootPortChipWatchdogKick();
}

static bool
halButtonDown
(
    void *pCtx
)
{
    (void)pCtx;
    return embrBootPortButtonDown(&s_pBsp->button);
}

static void
halTransportWrite
(
    void          *pCtx,
    const uint8_t *pData,
    size_t         len
)
{
    (void)pCtx;
    (void)embrBootPortUsbWrite(pData, len);
}

static uint32_t
halOptionBytes
(
    void *pCtx
)
{
    (void)pCtx;
    return embrBootPortChipOptionBytes();
}

/* ==== Screen ============================================================== */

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

static void
halDisplay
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

static const embrBootHal_t kHal = {
    .pCtx             = NULL,
    .flashRead        = halFlashRead,
    .flashProgramWord = halFlashProgramWord,
    .flashEraseStart  = halFlashEraseStart,
    .flashErasePoll   = halFlashErasePoll,
    .flashCrc         = halFlashCrc,
    .nowMs            = halNowMs,
    .watchdogKick     = halWatchdogKick,
    .buttonDown       = halButtonDown,
    .transportWrite   = halTransportWrite,
    .display          = halDisplay,
    .optionBytes      = halOptionBytes,
};

/* ==== Private Function Implementations ==================================== */

static void
blConfigure
(
    void
)
{
    embrBootConfigDefaults(&s_config, s_pBsp->pLayout);
    s_config.boardId           = VMXDECK_BL_BOARD_ID;
    s_config.bootloaderVersion = VMXDECK_BL_VERSION;
    s_config.capabilities      = gVmxDeckInfoBlock.capabilities;
    s_config.bRequireBor       = (VMXDECK_BL_REQUIRE_BOR != 0);
    s_config.keyCount          = 1U;
    s_config.keyIds[0]         = BL_TEST_KEY_ID;
    (void)memcpy(
        s_config.publicKeys[0], kTestPublicKey, sizeof(kTestPublicKey)
    );
    embrBootPortChipUid(s_config.uid);
}

/** @brief Puts back what the fast path started, then starts the app. */
_Noreturn static void
blJumpToApp
(
    void
)
{
    embrBootPortButtonRelease(&s_pBsp->button);
    embrBootPortChipJump(
        VMXDECK_BL_APP_LOAD_ADDRESS, s_boot.stackPointer, s_boot.entry
    );
}

_Noreturn static void
blUpdateMode
(
    void
)
{
    static const embrBootUsbIdentity_t kIdentity = {
        .vid           = VMXDECK_BL_USB_VID,
        .pid           = VMXDECK_BL_USB_PID,
        .bcdDevice     = VMXDECK_BL_USB_BCD_DEVICE,
        .pManufacturer = VMXDECK_BL_USB_MANUFACTURER_STR,
        .pProduct      = VMXDECK_BL_USB_PRODUCT_STR,
        .pSerialPrefix = VMXDECK_BL_USB_SERIAL_PREFIX_STR,
    };
    const bool bClocks = embrBootPortClockInit(&s_pBsp->clock);
    /* The screen before USB: the panel's start-up (about 0.4 s) blocks, and a
     * computer must not find the port before it is served. The bootloader
     * works without a screen. */
    blFormatFooter();
    if (bClocks && embrBootPortDisplayInit(s_pBsp->pLcd))
    {
        const embrBootView_t first = {
            .state  = (uint8_t)EMBR_BOOT_STATE_IDLE,
            .reason = (uint8_t)s_boot.reason,
        };
        halDisplay(NULL, &first);
    }
    if (!bClocks || !embrBootPortUsbStart(&s_pBsp->usb, &kIdentity))
    {
        /* Without clocks or USB there is nothing to serve: let the watchdog
         * bring us round again (the mailbox counts the resets). */
        for (;;)
        {
        }
    }
    embrBootSessionInit(&s_session, &kHal, &s_config, &s_mailbox, &s_boot);

    uint8_t rx[64];
    for (;;)
    {
        embrBootPortChipWatchdogKick();
        const size_t n = embrBootPortUsbRead(rx, sizeof(rx));
        if (n > 0U)
        {
            embrBootSessionFeed(&s_session, rx, n);
        }
        if (embrBootSessionPoll(&s_session) == EMBR_BOOT_SESSION_RESET)
        {
            /* Let the last reply leave before the bus goes away. */
            embrBootPortClockDelayMs(20U);
            embrBootPortDisplayStop();
            embrBootPortUsbStop();
            embrBootPortChipReset();
        }
    }
}

/* ==== Entry Point ========================================================= */

int main(void);

int
main
(
    void
)
{
    embrBootPortChipWatchdogStart(BL_WATCHDOG_MS);
    embrBootPortChipVectorsToRam(VMXDECK_BL_FLASH_BASE);
    embrBootPortClockStartAtReset();

    s_pBsp = vmxDeckBlBsp();
    blConfigure();
    embrBootMailboxOnReset(&s_mailbox, embrBootPortChipTakeResetCause());
    embrBootPortButtonInit(&s_pBsp->button);
    const bool bHeld = embrBootButtonHeld(&kHal, &s_config);
    embrBootBoot(&kHal, &s_config, &s_mailbox, bHeld, &s_boot);

    if (s_boot.action == EMBR_BOOT_BOOT_JUMP)
    {
        blJumpToApp();
    }
    blUpdateMode();
}

/** @} */
