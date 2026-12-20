/**
 * @file main.c
 * @ingroup vmxdeck_bl_test_app
 * @brief A test app for the bootloader, in one of five behaviours chosen at
 *        build time (VMXDECK_TEST_APP_KIND), the same five the host
 *        simulator models:
 *
 * | Kind | USB | Confirms | Then |
 * | :-- | :-- | :-- | :-- |
 * | GOOD | yes | after 500 ms; clears the crash count | runs, answers `?` |
 * | NUSB | no  | after 500 ms; clears the crash count | runs |
 * | HANG | no  | no | stops feeding the watchdog: a watchdog reset |
 * | CRSH | no  | no | a HardFault after 100 ms, recorded in the mailbox |
 * | LATE | no  | after 50 ms, crash count kept | a HardFault after 100 ms |
 *
 * GOOD answers any byte with one line: `kind=GOOD version=<hex>
 * confirmed=<0|1> crashes=<n>`. The 1200-baud touch asks the bootloader for
 * update mode through the mailbox and resets.
 *
 * @defgroup vmxdeck_bl_test_app Bootloader Test Apps (STM32F411)
 * @brief Apps linked at 0x08010200 that exercise the boot contract: the
 * watchdog, confirmation, the mailbox, the fault record and the touch.
 * @{
 */

/* ==== Library Includes ==================================================== */
#include <embr/boot/app/boot_app.h>
#include <embr/boot/contract/mailbox.h>
#include <embr/boot/contract/slot_layout.h>
#include <embr/boot/image/image_header.h>
#include <vmxdeck/bootloader_board/bl_app_platform.h>
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>
#include <vmxdeck/bootloader_board/bl_usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <string.h>

/* ==== Build Configuration ================================================= */

#define TEST_APP_GOOD 1
#define TEST_APP_NUSB 2
#define TEST_APP_HANG 3
#define TEST_APP_CRSH 4
#define TEST_APP_LATE 5

#ifndef VMXDECK_TEST_APP_KIND
#error "VMXDECK_TEST_APP_KIND must be defined by the build"
#endif

#if VMXDECK_TEST_APP_KIND == TEST_APP_GOOD
#define TEST_APP_NAME       "GOOD"
#define TEST_APP_USB        1
#define TEST_APP_CONFIRM_MS 500U
#define TEST_APP_CLEARS     1
#elif VMXDECK_TEST_APP_KIND == TEST_APP_NUSB
#define TEST_APP_NAME       "NUSB"
#define TEST_APP_CONFIRM_MS 500U
#define TEST_APP_CLEARS     1
#elif VMXDECK_TEST_APP_KIND == TEST_APP_HANG
#define TEST_APP_NAME "HANG"
#elif VMXDECK_TEST_APP_KIND == TEST_APP_CRSH
#define TEST_APP_NAME     "CRSH"
#define TEST_APP_CRASH_MS 100U
#elif VMXDECK_TEST_APP_KIND == TEST_APP_LATE
#define TEST_APP_NAME       "LATE"
#define TEST_APP_CONFIRM_MS 50U
#define TEST_APP_CLEARS     0
#define TEST_APP_CRASH_MS   100U
#else
#error "unknown VMXDECK_TEST_APP_KIND"
#endif

#ifndef TEST_APP_USB
#define TEST_APP_USB 0
#endif

/* ==== Shared Memory ======================================================= */

#ifdef VMXDECK_BL_APP_READS_THROUGH_PORT
/* The bootloader's mailbox lives where the platform keeps it (RTC memory on
 * ESP-IDF): vmxDeckBlAppMailbox(). */
#else
/** @brief The bootloader's mailbox (embr_boot_app_link(): the top of RAM). */
__attribute__((
    section(".embr_boot_mailbox"),
    used
)) static embrBootMailbox_t s_mailbox;
#endif

#ifndef VMXDECK_BL_APP_HAS_PLATFORM_HOOKS
/** @brief The startup file's vector table, linked at the app load address. */
extern const uint32_t g_pfnVectors[];
#endif

/* ==== Static Variables ==================================================== */

static embrBootApp_t s_bootApp;

/* ==== Private Function Implementations ==================================== */

#if TEST_APP_USB
static uint32_t
appSlotWord
(
    uint32_t offset
)
{
#ifdef VMXDECK_BL_APP_READS_THROUGH_PORT
    /* Flash is not mapped at its offsets: read through the port. */
    const embrBootAppPort_t *pPort    = vmxDeckBlAppPort();
    uint8_t                  bytes[4] = {0U, 0U, 0U, 0U};
    (void)pPort->pfnRead(
        pPort->pCtx, VMXDECK_BL_SLOT_ADDRESS + offset, bytes, sizeof bytes
    );
    return embrBootImageReadU32(bytes);
#else
    return *(const volatile uint32_t *)(VMXDECK_BL_SLOT_ADDRESS + offset);
#endif
}
#endif

#if TEST_APP_USB
/** @brief The bootloader's mailbox. */
static embrBootMailbox_t *
appMailbox
(
    void
)
{
#ifdef VMXDECK_BL_APP_READS_THROUGH_PORT
    return vmxDeckBlAppMailbox();
#else
    return &s_mailbox;
#endif
}
#endif

#ifdef TEST_APP_CONFIRM_MS
/** @brief Marks the running image good (its one flash write, plan K-10). */
static void
appConfirm
(
    void
)
{
    (void)embrBootAppConfirm(&s_bootApp);
#if TEST_APP_CLEARS != 0
    embrBootAppClearCrashes(&s_bootApp);
#endif
}
#endif

#if TEST_APP_USB
/** @brief Appends @p pText at @p pos; returns the new end. */
static size_t
appPutText
(
    char       *pLine,
    size_t      pos,
    const char *pText
)
{
    while (*pText != '\0')
    {
        pLine[pos++] = *pText++;
    }
    return pos;
}

/** @brief Appends @p value as eight hex digits. */
static size_t
appPutHex
(
    char    *pLine,
    size_t   pos,
    uint32_t value
)
{
    static const char kDigits[] = "0123456789abcdef";
    for (uint32_t shift = 32U; shift > 0U; shift -= 4U)
    {
        pLine[pos++] = kDigits[(value >> (shift - 4U)) & 0xFU];
    }
    return pos;
}

/** @brief Appends @p value in decimal. */
static size_t
appPutDecimal
(
    char    *pLine,
    size_t   pos,
    uint32_t value
)
{
    char   digits[10];
    size_t count = 0U;
    do
    {
        digits[count++]  = (char)('0' + (value % 10U));
        value           /= 10U;
    } while (value != 0U);
    while (count > 0U)
    {
        pLine[pos++] = digits[--count];
    }
    return pos;
}

static void
appReport
(
    void
)
{
    char   line[80];
    size_t pos = appPutText(line, 0U, "kind=" TEST_APP_NAME " version=");
    pos        = appPutHex(line, pos, appSlotWord(EMBR_BOOT_IMAGE_OFF_VERSION));
    pos        = appPutText(
        line, pos,
        embrBootAppIsConfirmed(&s_bootApp) ? " confirmed=1" : " confirmed=0"
    );
    pos                               = appPutText(line, pos, " crashes=");
    const embrBootMailbox_t *pMailbox = appMailbox();
    pos                               = appPutDecimal(
        line, pos, embrBootMailboxIsValid(pMailbox) ? pMailbox->crashCount : 0U
    );
    pos = appPutText(line, pos, "\n");
    (void)embrLiteUsbWrite((const uint8_t *)line, pos);
}
#endif

#if !TEST_APP_USB &&                                                           \
    (defined(TEST_APP_CONFIRM_MS) || defined(TEST_APP_CRASH_MS))
/** @brief A busy wait at the reset clock that keeps feeding the watchdog. */
static void
appWaitMs
(
    uint32_t ms
)
{
    const uint32_t start = embrLiteClockNowMs();
    while ((uint32_t)(embrLiteClockNowMs() - start) < ms)
    {
        embrLiteChipWatchdogKick();
    }
}

#endif

/* ==== Fault Handler ======================================================= */

#ifndef VMXDECK_BL_APP_HAS_PLATFORM_HOOKS
void HardFault_Handler(void);

/** @brief Records the fault for the bootloader's crash count, then resets. */
void
HardFault_Handler
(
    void
)
{
    embrBootAppFaultReset(&s_bootApp, SCB->CFSR);
}
#endif

/* ==== Entry Point ========================================================= */

int main(void);

#ifdef VMXDECK_BL_APP_READS_THROUGH_PORT
void app_main(void);

/** @brief ESP-IDF's entry point (its main task): the test app's main(). */
void
app_main
(
    void
)
{
    (void)main();
}
#endif

int
main
(
    void
)
{
#ifndef VMXDECK_BL_APP_HAS_PLATFORM_HOOKS
    SCB->VTOR = (uint32_t)g_pfnVectors;
    __DSB();
#endif
    embrLiteChipWatchdogKick();

    const embrBootBsp_t    *pBsp    = vmxDeckBlBsp();
    const embrBootLayout_t *pLayout = pBsp->pLayout;
    // NOLINTBEGIN(performance-no-int-to-ptr)
    const embrBootAppConfig_t bootCfg = {
        .pSlot = (const void *)VMXDECK_BL_SLOT_ADDRESS,
#ifdef VMXDECK_BL_APP_READS_THROUGH_PORT
        .pInfoBlock = vmxDeckBlAppInfoBlock(),
        .pMailbox   = vmxDeckBlAppMailbox(),
#else
        .pInfoBlock =
            (const embrBootInfoBlock_t *)VMXDECK_BL_INFO_BLOCK_ADDRESS,
        .pMailbox = &s_mailbox,
#endif
        .stateAddress        = pLayout->stateAddress,
        .stateWordStride     = pLayout->stateWordStride,
        .programGranuleBytes = pLayout->programGranuleBytes,
        .taskCount           = 0U,
        .pPort               = vmxDeckBlAppPort(),
    };
    // NOLINTEND(performance-no-int-to-ptr)
    (void)embrBootAppInit(&s_bootApp, &bootCfg);
#ifdef VMXDECK_BL_APP_HAS_PLATFORM_HOOKS
    vmxDeckBlAppInitPlatform(&s_bootApp);
#endif

#if TEST_APP_USB
    static const embrLiteUsbIdentity_t kIdentity = {
        .vid           = VMXDECK_BL_USB_VID,
        .pid           = VMXDECK_BL_USB_PID,
        .bcdDevice     = 0x0200U,
        .pManufacturer = "VMXD",
        .pProduct      = "VMXD Test App",
        .pSerialPrefix = "VXT-",
    };
    if (!embrLiteClockInit(&pBsp->clock) ||
        !embrLiteUsbStart(&pBsp->usb, &kIdentity))
    {
        embrLiteChipReset();
    }
    const uint32_t start = embrLiteClockNowMs();
    bool           bDone = false;
    for (;;)
    {
        embrLiteChipWatchdogKick();
        if (!bDone &&
            ((uint32_t)(embrLiteClockNowMs() - start) >= TEST_APP_CONFIRM_MS))
        {
            appConfirm();
            bDone = true;
        }
        uint8_t rx[16];
        if (embrLiteUsbRead(rx, sizeof(rx)) > 0U)
        {
            appReport();
        }
        if (embrLiteUsbTakeTouch())
        {
            embrLiteUsbStop();
            embrBootAppEnterBootloader(&s_bootApp);
        }
    }
#else
    embrLiteClockStartAtReset();
#ifdef TEST_APP_CONFIRM_MS
    appWaitMs(TEST_APP_CONFIRM_MS);
    appConfirm();
#endif
#ifdef TEST_APP_CRASH_MS
    appWaitMs(TEST_APP_CRASH_MS);
#ifdef VMXDECK_BL_APP_HAS_PLATFORM_HOOKS
    vmxDeckBlAppTriggerCrash();
#else
    /* An undefined instruction: a UsageFault, escalated to HardFault. */
    __asm volatile("udf #0");
#endif
#endif
    /* HANG never feeds the watchdog again. */
    for (;;)
    {
#if VMXDECK_TEST_APP_KIND != TEST_APP_HANG
        embrLiteChipWatchdogKick();
#endif
    }
#endif
}

/** @} */
