/**
 * @file bl_bsp.c
 * @ingroup vmxdeck_bootloader_board
 * @brief The Waveshare ESP32-P4-Pico's Embr Boot BSP and boot configuration,
 *        shared by ESP-IDF's 2nd-stage bootloader (the boot decision) and
 *        update mode (the `factory` app).
 */

/* ==== Library Includes ==================================================== */

#include <embr/boot/port/espidf/bootloader.h>

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>

/* ==== Standard Library Includes =========================================== */

#include <stddef.h>
#include <string.h>

/* ==== Private Macros ====================================================== */

#define BL_TEST_KEY_ID    0U
#define BL_RELEASE_KEY_ID 1U

/* ==== Private Variables =================================================== */

/** @brief The test signing key's public half (tests/bootloader/keys). */
static const uint8_t kTestPublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE] = {
    0xed, 0x54, 0xa5, 0x9f, 0xb1, 0xac, 0x3a, 0x51, 0x23, 0x93, 0x51,
    0x36, 0x29, 0x41, 0xb8, 0x68, 0xe8, 0x5a, 0x60, 0xe3, 0xd7, 0xb2,
    0x48, 0x5d, 0x82, 0x88, 0x21, 0xdc, 0x7a, 0x69, 0xc2, 0x79,
};

/** @brief The release signing key's public half (its seed is kept offline). */
static const uint8_t kReleasePublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE] = {
    0x87, 0x10, 0xba, 0x06, 0xd6, 0x84, 0x40, 0xce, 0x9e, 0xea, 0x0f,
    0x44, 0x71, 0x01, 0xcb, 0x9c, 0x22, 0xfc, 0x4d, 0x48, 0x5c, 0x98,
    0x8f, 0x52, 0x79, 0xd7, 0x20, 0x4f, 0x36, 0xa6, 0xf6, 0x3c,
};

/* ==== Public Function Implementations ===================================== */

const embrBootBsp_t *
vmxDeckBlBsp
(
    void
)
{
    static embrBootBsp_t bsp;
    if (bsp.pLayout == NULL)
    {
        bsp = (embrBootBsp_t){
            .pLayout = vmxDeckBlBoardLayout(),
            /* ESP-IDF has set the clocks up (0: the running frequency). */
            .clock = {.cpuHz = 0U},
            /* The VOL knob's switch (encoder 2, GPIO50), active low. */
            .button = {.pin = {50U}, .bActiveLow = true},
            /* The high-speed USB OTG core (run at full speed). */
            .usb = {.irqLevel = 1U},
        };
    }
    return &bsp;
}

const embrBootBsp_t *
embrBootEspidfConfigure
(
    embrBootConfig_t *pConfig
)
{
    const embrBootBsp_t *pBsp = vmxDeckBlBsp();
    embrBootConfigDefaults(pConfig, pBsp->pLayout);
    pConfig->boardId = VMXDECK_BL_BOARD_ID;
    /* No brown-out option bytes to check on the ESP32-P4. */
    pConfig->bRequireBor = false;
    pConfig->keyCount    = 2U;
    pConfig->keyIds[0]   = BL_TEST_KEY_ID;
    (void)memcpy(pConfig->publicKeys[0], kTestPublicKey, sizeof kTestPublicKey);
    pConfig->keyIds[1] = BL_RELEASE_KEY_ID;
    (void)memcpy(
        pConfig->publicKeys[1], kReleasePublicKey, sizeof kReleasePublicKey
    );
    return pBsp;
}
