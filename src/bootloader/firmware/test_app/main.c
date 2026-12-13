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
#include <embr/boot/contract/mailbox.h>
#include <embr/boot/contract/slot_layout.h>
#include <embr/boot/image/image_header.h>
#include <embr/boot/port/stm32f4/chip.h>
#include <embr/boot/port/stm32f4/clock.h>
#include <embr/boot/port/stm32f4/flash.h>
#include <embr/boot/port/stm32f4/usb_cdc.h>
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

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

/** @brief The bootloader's mailbox (test_app.ld: the top of RAM). */
__attribute__((
    section(".vmxdeck_mailbox"),
    used
)) static embrBootMailbox_t s_mailbox;

/** @brief The startup file's vector table, linked at 0x08010200. */
extern const uint32_t g_pfnVectors[];

/* ==== Private Function Implementations ==================================== */

#ifdef TEST_APP_CONFIRM_MS
static uint32_t
appSlotWord
(
    uint32_t offset
)
{
    return *(const volatile uint32_t *)(VMXDECK_BL_SLOT_ADDRESS + offset);
}

static bool
appConfirmed
(
    void
)
{
    return appSlotWord(EMBR_BOOT_SLOT_OFF_CONFIRMED) ==
           EMBR_BOOT_SLOT_SET_CONFIRMED;
}
#endif

/** @brief Changes the mailbox through @p pChange, keeping it valid. */
static void
appMailboxUpdate
(
    void (*pChange)(embrBootMailbox_t *pMailbox)
)
{
    if (!embrBootMailboxIsValid(&s_mailbox))
    {
        embrBootMailboxReset(&s_mailbox);
    }
    pChange(&s_mailbox);
    embrBootMailboxSeal(&s_mailbox);
}

#ifdef TEST_APP_CONFIRM_MS
static void
appMailboxOnConfirm
(
    embrBootMailbox_t *pMailbox
)
{
    if (TEST_APP_CLEARS != 0)
    {
        pMailbox->crashCount = 0U;
    }
    pMailbox->requests &= ~EMBR_BOOT_MAILBOX_REQ_FIRST_BOOT_AFTER_UPDATE;
}

/** @brief Marks the running image good (its one flash write, plan K-10). */
static void
appConfirm
(
    void
)
{
    if (!appConfirmed())
    {
        (void)embrBootPortFlashProgramWord(
            vmxDeckBlBsp()->pLayout,
            VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_CONFIRMED,
            EMBR_BOOT_SLOT_SET_CONFIRMED
        );
    }
    appMailboxUpdate(appMailboxOnConfirm);
}
#endif

#if TEST_APP_USB
static void
appMailboxRequestBootloader
(
    embrBootMailbox_t *pMailbox
)
{
    pMailbox->requests |= EMBR_BOOT_MAILBOX_REQ_ENTER_BOOTLOADER;
}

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
    pos =
        appPutText(line, pos, appConfirmed() ? " confirmed=1" : " confirmed=0");
    pos = appPutText(line, pos, " crashes=");
    pos = appPutDecimal(
        line, pos,
        embrBootMailboxIsValid(&s_mailbox) ? s_mailbox.crashCount : 0U
    );
    pos = appPutText(line, pos, "\n");
    (void)embrBootPortUsbWrite((const uint8_t *)line, pos);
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
    const uint32_t start = embrBootPortClockNowMs();
    while ((uint32_t)(embrBootPortClockNowMs() - start) < ms)
    {
        embrBootPortChipWatchdogKick();
    }
}

#endif

/* ==== Fault Handler ======================================================= */

void HardFault_Handler(void);

static void
appMailboxRecordFault
(
    embrBootMailbox_t *pMailbox
)
{
    pMailbox->faultRecorded = 1U;
    pMailbox->lastFault     = SCB->CFSR;
}

/** @brief Records the fault for the bootloader's crash count, then resets. */
void
HardFault_Handler
(
    void
)
{
    appMailboxUpdate(appMailboxRecordFault);
    embrBootPortChipReset();
}

/* ==== Entry Point ========================================================= */

int main(void);

int
main
(
    void
)
{
    SCB->VTOR = (uint32_t)g_pfnVectors;
    __DSB();
    embrBootPortChipWatchdogKick();

#if TEST_APP_USB
    static const embrBootUsbIdentity_t kIdentity = {
        .vid           = 0x0483U,
        .pid           = 0x5740U,
        .bcdDevice     = 0x0200U,
        .pManufacturer = "VMXD",
        .pProduct      = "VMXD Test App",
        .pSerialPrefix = "VXT-",
    };
    const embrBootBsp_t *pBsp = vmxDeckBlBsp();
    if (!embrBootPortClockInit(&pBsp->clock) ||
        !embrBootPortUsbStart(&pBsp->usb, &kIdentity))
    {
        embrBootPortChipReset();
    }
    const uint32_t start = embrBootPortClockNowMs();
    bool           bDone = false;
    for (;;)
    {
        embrBootPortChipWatchdogKick();
        if (!bDone && ((uint32_t)(embrBootPortClockNowMs() - start) >=
                       TEST_APP_CONFIRM_MS))
        {
            appConfirm();
            bDone = true;
        }
        uint8_t rx[16];
        if (embrBootPortUsbRead(rx, sizeof(rx)) > 0U)
        {
            appReport();
        }
        if (embrBootPortUsbTakeTouch())
        {
            appMailboxUpdate(appMailboxRequestBootloader);
            embrBootPortUsbStop();
            embrBootPortChipReset();
        }
    }
#else
    embrBootPortClockStartAtReset();
#ifdef TEST_APP_CONFIRM_MS
    appWaitMs(TEST_APP_CONFIRM_MS);
    appConfirm();
#endif
#ifdef TEST_APP_CRASH_MS
    appWaitMs(TEST_APP_CRASH_MS);
    /* An undefined instruction: a UsageFault, escalated to HardFault. */
    __asm volatile("udf #0");
#endif
    /* HANG never feeds the watchdog again. */
    for (;;)
    {
#if VMXDECK_TEST_APP_KIND != TEST_APP_HANG
        embrBootPortChipWatchdogKick();
#endif
    }
#endif
}

/** @} */
