/**
 * @file bl_app_platform.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The test apps' platform hooks on ESP-IDF: Embr Boot's app port
 *        (bootloader_support flash, the RTC watchdog, esp_restart()), the
 *        RTC mailbox, and a crash ESP-IDF's panic handler records.
 */
#pragma once

#include <embr/boot/app/espidf/app_port.h>
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_platform.h>

/** @brief The test apps use the hooks below. */
#define VMXDECK_BL_APP_HAS_PLATFORM_HOOKS 1

/** @brief The app's flash reads go through the port (flash is not mapped at
 *         its offsets). */
#define VMXDECK_BL_APP_READS_THROUGH_PORT 1

/**
 * @brief Embr Boot's app port for this board.
 * @return The port (static storage).
 */
static inline const embrBootAppPort_t *
vmxDeckBlAppPort(
    void
)
{
    return embrBootAppEspidfPort();
}

/**
 * @brief The bootloader's mailbox (RTC memory).
 * @return The mailbox.
 */
static inline embrBootMailbox_t *
vmxDeckBlAppMailbox(
    void
)
{
    return embrBootAppEspidfMailbox();
}

/**
 * @brief The bootloader's info block, read from flash.
 * @return The info block (static storage).
 */
static inline const embrBootInfoBlock_t *
vmxDeckBlAppInfoBlock(
    void
)
{
    return embrBootAppEspidfInfoBlock(VMXDECK_BL_INFO_BLOCK_ADDRESS);
}

/**
 * @brief Nothing to set up: embr::boot_app_espidf records panics itself.
 * @param pBootApp The app's Embr Boot state.
 */
static inline void
vmxDeckBlAppInitPlatform(
    embrBootApp_t *pBootApp
)
{
    (void)pBootApp;
}

/** @brief An illegal instruction: ESP-IDF's panic handler, recorded in the
 *         mailbox by embr::boot_app_espidf, then a restart. */
_Noreturn static inline void
vmxDeckBlAppTriggerCrash(
    void
)
{
    __asm volatile(VMXDECK_BL_CRASH_INSTRUCTION);
    for (;;)
    {
    }
}
