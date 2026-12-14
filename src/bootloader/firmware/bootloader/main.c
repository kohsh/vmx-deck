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
 * (@ref embr_boot_port_stm32f4), the Black Pill's BSP and the deck's status
 * screen (bl_screen.c). All code but the reset handler
 * runs from RAM (bootloader.ld), so flash erases never stall it.
 * @{
 */

/* ==== Library Includes ==================================================== */
#include <embr/boot/contract/info_block.h>
#include <embr/boot/contract/mailbox.h>
#include <embr/boot/core/bl_boot.h>
#include <embr/boot/core/bl_session.h>
#include <embr/boot/port/stm32f4/hal.h>
#include <embr/boot/protocol/bl_protocol.h>
#include <embr/lite/stm32f4/button.h>
#include <embr/lite/stm32f4/chip.h>
#include <embr/lite/stm32f4/clock.h>
#include <embr/lite/stm32f4/usb_cdc.h>
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>
#include <vmxdeck/bootloader_board/bl_usb_identity.h>

/* ==== Application Includes ================================================ */
#include "bl_screen.h"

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
/** @brief The test signing key's ID (tests/bootloader/keys). Release
 *         bootloaders trust it too, so anyone can build firmware for their
 *         own deck (the deck still asks for its button). */
#define BL_TEST_KEY_ID 0U
/** @brief The release signing key's ID; the release workflow signs with it
 *         (docs/topics/releasing.md). */
#define BL_RELEASE_KEY_ID 1U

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
static const embrBootHal_t *s_pHal = NULL;

/** @brief Ed25519 public key of the test signing key. */
static const uint8_t kTestPublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE] = {
    0xed, 0x54, 0xa5, 0x9f, 0xb1, 0xac, 0x3a, 0x51, 0x23, 0x93, 0x51,
    0x36, 0x29, 0x41, 0xb8, 0x68, 0xe8, 0x5a, 0x60, 0xe3, 0xd7, 0xb2,
    0x48, 0x5d, 0x82, 0x88, 0x21, 0xdc, 0x7a, 0x69, 0xc2, 0x79,
};

/** @brief Ed25519 public key of the release signing key (its seed is kept
 *         offline and in the release workflow's secrets, never here). */
static const uint8_t kReleasePublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE] = {
    0x87, 0x10, 0xba, 0x06, 0xd6, 0x84, 0x40, 0xce, 0x9e, 0xea, 0x0f,
    0x44, 0x71, 0x01, 0xcb, 0x9c, 0x22, 0xfc, 0x4d, 0x48, 0x5c, 0x98,
    0x8f, 0x52, 0x79, 0xd7, 0x20, 0x4f, 0x36, 0xa6, 0xf6, 0x3c,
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
    s_config.keyCount          = 2U;
    s_config.keyIds[0]         = BL_TEST_KEY_ID;
    (void)memcpy(
        s_config.publicKeys[0], kTestPublicKey, sizeof(kTestPublicKey)
    );
    s_config.keyIds[1] = BL_RELEASE_KEY_ID;
    (void)memcpy(
        s_config.publicKeys[1], kReleasePublicKey, sizeof(kReleasePublicKey)
    );
    embrLiteChipUid(s_config.uid);
}

/** @brief Puts back what the fast path started, then starts the app. */
_Noreturn static void
blJumpToApp
(
    void
)
{
    embrLiteButtonRelease(&s_pBsp->button);
    embrLiteChipJump(
        VMXDECK_BL_APP_LOAD_ADDRESS, s_boot.stackPointer, s_boot.entry
    );
}

_Noreturn static void
blUpdateMode
(
    void
)
{
    static const embrLiteUsbIdentity_t kIdentity = {
        .vid           = VMXDECK_BL_USB_VID,
        .pid           = VMXDECK_BL_USB_PID,
        .bcdDevice     = VMXDECK_BL_USB_BCD_DEVICE,
        .pManufacturer = VMXDECK_BL_USB_MANUFACTURER_STR,
        .pProduct      = VMXDECK_BL_USB_PRODUCT_STR,
        .pSerialPrefix = VMXDECK_BL_USB_SERIAL_PREFIX_STR,
    };
    const bool bClocks = embrLiteClockInit(&s_pBsp->clock);
    /* The screen before USB: the panel's start-up (about 0.4 s) blocks, and a
     * computer must not find the port before it is served. The bootloader
     * works without a screen. */
    if (bClocks)
    {
        vmxDeckBlScreenStart(s_pBsp, (uint8_t)s_boot.reason);
    }
    if (!bClocks || !embrLiteUsbStart(&s_pBsp->usb, &kIdentity))
    {
        /* Without clocks or USB there is nothing to serve: let the watchdog
         * bring us round again (the mailbox counts the resets). */
        for (;;)
        {
        }
    }
    embrBootSessionInit(&s_session, s_pHal, &s_config, &s_mailbox, &s_boot);

    uint8_t rx[64];
    for (;;)
    {
        embrLiteChipWatchdogKick();
        const size_t n = embrLiteUsbRead(rx, sizeof(rx));
        if (n > 0U)
        {
            embrBootSessionFeed(&s_session, rx, n);
        }
        if (embrBootSessionPoll(&s_session) == EMBR_BOOT_SESSION_RESET)
        {
            /* Let the last reply leave before the bus goes away. */
            embrLiteClockDelayMs(20U);
            vmxDeckBlScreenStop();
            embrLiteUsbStop();
            embrLiteChipReset();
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
    embrLiteChipWatchdogStart(BL_WATCHDOG_MS);
    embrLiteChipVectorsToRam(VMXDECK_BL_FLASH_BASE);
    embrLiteClockStartAtReset();

    s_pBsp = vmxDeckBlBsp();
    s_pHal = embrBootPortHal(s_pBsp, vmxDeckBlScreenShow);
    blConfigure();
    embrBootMailboxOnReset(&s_mailbox, embrLiteChipTakeResetCause());
    embrLiteButtonInit(&s_pBsp->button);
    const bool bHeld = embrBootButtonHeld(s_pHal, &s_config);
    embrBootBoot(s_pHal, &s_config, &s_mailbox, bHeld, &s_boot);

    if (s_boot.action == EMBR_BOOT_BOOT_JUMP)
    {
        blJumpToApp();
    }
    blUpdateMode();
}

/** @} */
