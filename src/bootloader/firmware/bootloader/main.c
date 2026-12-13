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
 * @brief The bootloader image: bootloader_core wired to the chip, flash and
 * USB services of @ref vmxdeck_bl_platform. All code but the reset handler
 * runs from RAM (bootloader.ld), so flash erases never stall it.
 * @{
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/bl_platform/bl_chip.h>
#include <vmxdeck/bl_platform/bl_display.h>
#include <vmxdeck/bl_platform/bl_flash.h>
#include <vmxdeck/bl_platform/bl_usb.h>
#include <vmxdeck/boot_contract/info_block.h>
#include <vmxdeck/boot_contract/mailbox.h>
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_core/bl_boot.h>
#include <vmxdeck/bootloader_core/bl_session.h>
#include <vmxdeck/bootloader_protocol/bl_protocol.h>
#include <vmxdeck/bootloader_protocol/bl_usb_identity.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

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

/** @brief Vector table entries on the F411 (16 core + 86 IRQs). */
#define BL_VECTOR_COUNT 102U
/** @brief The watchdog timeout (plan §4.6: about 8 s nominal). */
#define BL_WATCHDOG_MS 8000U
/** @brief The reset clock (HSI). */
#define BL_RESET_CLOCK_HZ 16000000U
/** @brief The test signing key's ID and public key (tests/bootloader/keys). */
#define BL_TEST_KEY_ID 0U

/* ==== Shared Memory ======================================================= */

/** @brief The mailbox, kept across resets (bootloader.ld: the top of RAM). */
__attribute__((
    section(".vmxdeck_mailbox"),
    used
)) static vmxDeckMailbox_t s_mailbox;

/** @brief The info block at 0x08000200 (plan §5.4). */
__attribute__((section(".vmxdeck_info_block"), used))
const vmxDeckInfoBlock_t gVmxDeckInfoBlock = {
    .magic             = VMXDECK_INFO_BLOCK_MAGIC,
    .bootloaderVersion = VMXDECK_BL_VERSION,
    .protocolVersion =
        (VMXDECK_BL_PROTOCOL_MAJOR << 16U) | VMXDECK_BL_PROTOCOL_MINOR,
    .capabilities = VMXDECK_BL_CAP_ED25519 | VMXDECK_BL_CAP_RESUME |
                    VMXDECK_BL_CAP_CONSENT | VMXDECK_BL_CAP_CRASH_REPORT,
    .boardId      = VMXDECK_BL_BOARD_ID,
    .reserved     = {0U, 0U},
    .crc          = VMXDECK_BL_INFO_CRC,
};

/* ==== Private Variables =================================================== */

/** @brief The vector table in RAM, so an interrupt never fetches from flash. */
__attribute__((aligned(512))) static uint32_t s_ramVectors[BL_VECTOR_COUNT];

static vmxDeckBlConfig_t     s_config;
static vmxDeckBlBootResult_t s_boot;
static vmxDeckBlSession_t    s_session;
static bool                  s_bClocksRunning = false;
static uint32_t              s_fastPathMs     = 0U;

/** @brief Ed25519 public key of the test signing key. */
static const uint8_t kTestPublicKey[VMXDECK_FW_PUBLIC_KEY_SIZE] = {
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
    return vmxDeckBlFlashProgramWord(address, value);
}

static bool
halFlashEraseStart
(
    void   *pCtx,
    uint8_t sectorIndex
)
{
    (void)pCtx;
    return vmxDeckBlFlashEraseStart(sectorIndex);
}

static vmxDeckBlEraseState_t
halFlashErasePoll
(
    void *pCtx
)
{
    (void)pCtx;
    return vmxDeckBlFlashErasePoll();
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
    return vmxDeckBlChipCrc(address, len);
}

/**
 * @brief Milliseconds: in the fast path, SysTick's wrap flag at the reset
 *        clock, counted as it's polled; in update mode, the HAL tick.
 */
static uint32_t
halNowMs
(
    void *pCtx
)
{
    (void)pCtx;
    if (s_bClocksRunning)
    {
        return vmxDeckBlNowMs();
    }
    if ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) != 0U)
    {
        ++s_fastPathMs;
    }
    return s_fastPathMs;
}

static void
halWatchdogKick
(
    void *pCtx
)
{
    (void)pCtx;
    vmxDeckBlChipWatchdogKick();
}

static bool
halButtonDown
(
    void *pCtx
)
{
    (void)pCtx;
    return vmxDeckBlChipButtonDown();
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
    (void)vmxDeckBlUsbWrite(pData, len);
}

static uint32_t
halOptionBytes
(
    void *pCtx
)
{
    (void)pCtx;
    return vmxDeckBlChipOptionBytes();
}

/* ==== Screen ============================================================== */

/** @brief Why the bootloader is in update mode, by #vmxDeckBlEntryReason_t. */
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

/** @brief What it is doing, by #vmxDeckBlState_t. */
static const char *const kStateText[] = {
    "WAITING FOR COMPUTER", "UNKNOWN SIGNER",         "ERASING",
    "INSTALLING",           "INSTALLED - RESTARTING",
};

/** @brief Why the last upload stopped, by #vmxDeckBlStatus_t. */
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
    void                  *pCtx,
    const vmxDeckBlView_t *pView
)
{
    (void)pCtx;
    const bool  bBusy = (pView->state == (uint8_t)VMXDECK_BL_STATE_ERASING) ||
                        (pView->state == (uint8_t)VMXDECK_BL_STATE_RECEIVING);
    const bool  bAsk  = pView->state == (uint8_t)VMXDECK_BL_STATE_CONSENT;
    const char *pError =
        blTextAt(kErrorText, BL_ARRAY_LEN(kErrorText), pView->lastError);
    vmxDeckBlScreen_t screen = {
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
    vmxDeckBlDisplayDraw(&screen);
}

static const vmxDeckBlHal_t kHal = {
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
blMoveVectorsToRam
(
    void
)
{
    (void)memcpy(
        s_ramVectors, (const void *)VMXDECK_BL_FLASH_BASE, sizeof(s_ramVectors)
    );
    SCB->VTOR = (uint32_t)s_ramVectors;
    __DSB();
    __ISB();
}

static void
blConfigure
(
    void
)
{
    vmxDeckBlConfigDefaults(&s_config, vmxDeckBlBoardLayout());
    s_config.boardId           = VMXDECK_BL_BOARD_ID;
    s_config.bootloaderVersion = VMXDECK_BL_VERSION;
    s_config.capabilities      = gVmxDeckInfoBlock.capabilities;
    s_config.bRequireBor       = (VMXDECK_BL_REQUIRE_BOR != 0);
    s_config.keyCount          = 1U;
    s_config.keyIds[0]         = BL_TEST_KEY_ID;
    (void)memcpy(
        s_config.publicKeys[0], kTestPublicKey, sizeof(kTestPublicKey)
    );
    vmxDeckBlChipUid(s_config.uid);
}

/** @brief Puts back what the fast path started, then starts the app. */
_Noreturn static void
blJumpToApp
(
    void
)
{
    SysTick->CTRL  = 0U;
    SysTick->LOAD  = 0U;
    SysTick->VAL   = 0U;
    RCC->AHB1RSTR |= RCC_AHB1RSTR_GPIOBRST;
    RCC->AHB1RSTR &= ~RCC_AHB1RSTR_GPIOBRST;
    RCC->AHB1ENR  &= ~RCC_AHB1ENR_GPIOBEN;
    vmxDeckBlChipJump(
        VMXDECK_BL_APP_LOAD_ADDRESS, s_boot.stackPointer, s_boot.entry
    );
}

_Noreturn static void
blUpdateMode
(
    void
)
{
    static const vmxDeckBlUsbIdentity_t kIdentity = {
        .vid           = VMXDECK_BL_USB_VID,
        .pid           = VMXDECK_BL_USB_PID,
        .bcdDevice     = VMXDECK_BL_USB_BCD_DEVICE,
        .pManufacturer = VMXDECK_BL_USB_MANUFACTURER_STR,
        .pProduct      = VMXDECK_BL_USB_PRODUCT_STR,
        .pSerialPrefix = VMXDECK_BL_USB_SERIAL_PREFIX_STR,
    };
    SysTick->CTRL    = 0U;
    s_bClocksRunning = vmxDeckBlClockInit();
    /* The screen before USB: the panel's start-up (about 0.4 s) blocks, and a
     * computer must not find the port before it is served. The bootloader
     * works without a screen. */
    blFormatFooter();
    if (s_bClocksRunning && vmxDeckBlDisplayInit())
    {
        const vmxDeckBlView_t first = {
            .state  = (uint8_t)VMXDECK_BL_STATE_IDLE,
            .reason = (uint8_t)s_boot.reason,
        };
        halDisplay(NULL, &first);
    }
    if (!s_bClocksRunning || !vmxDeckBlUsbStart(&kIdentity))
    {
        /* Without clocks or USB there is nothing to serve: let the watchdog
         * bring us round again (the mailbox counts the resets). */
        for (;;)
        {
        }
    }
    vmxDeckBlSessionInit(&s_session, &kHal, &s_config, &s_mailbox, &s_boot);

    uint8_t rx[64];
    for (;;)
    {
        vmxDeckBlChipWatchdogKick();
        const size_t n = vmxDeckBlUsbRead(rx, sizeof(rx));
        if (n > 0U)
        {
            vmxDeckBlSessionFeed(&s_session, rx, n);
        }
        if (vmxDeckBlSessionPoll(&s_session) == VMXDECK_BL_SESSION_RESET)
        {
            /* Let the last reply leave before the bus goes away. */
            const uint32_t start = vmxDeckBlNowMs();
            while ((uint32_t)(vmxDeckBlNowMs() - start) < 20U)
            {
            }
            vmxDeckBlDisplayStop();
            vmxDeckBlUsbStop();
            vmxDeckBlChipReset();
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
    vmxDeckBlChipWatchdogStart(BL_WATCHDOG_MS);
    blMoveVectorsToRam();

    SysTick->LOAD = (BL_RESET_CLOCK_HZ / 1000U) - 1U;
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    blConfigure();
    vmxDeckBlMailboxOnReset(&s_mailbox, vmxDeckBlChipTakeResetCause());
    vmxDeckBlChipButtonInit();
    const bool bHeld = vmxDeckBlButtonHeld(&kHal, &s_config);
    vmxDeckBlBoot(&kHal, &s_config, &s_mailbox, bHeld, &s_boot);

    if (s_boot.action == VMXDECK_BL_BOOT_JUMP)
    {
        blJumpToApp();
    }
    blUpdateMode();
}

/** @} */
