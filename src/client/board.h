/**
 * @file board.h
 * @brief Target-independent Board Support Package (BSP) configuration contract.
 *
 * Each concrete board package under `src/client/boards/<VMXDECK_BOARD>/` implements
 * `vmxDeckBoardGetConfig()` and `vmxDeckBoardBindIrqTargets()` (alongside its
 * board-specific interrupt vectors), keeping `main.c`, `system_context.c`, and
 * `tasks/task_*.c` 100% portable across MCUs and board revisions from different
 * vendors.
 *
 * @defgroup vmxdeck_client_firmware Embedded Client Firmware
 * @brief Board-agnostic embedded application built around a single global
 *        object tree (`vmxDeckSystem_t gVmxDeckSystem`), factory-backed
 *        @ref embr_hal and @ref embr_os libraries, standalone C11
 *        drivers, pluggable BSPs (`src/client/boards/<VMXDECK_BOARD>/`), and
 *        dedicated per-task translation units (`task_*.c`).
 * @{
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/app/boot_app.h>
#include <embr/drv/st7789/display_types.h>
#include <embr/hal/gpio.h>
#include <embr/hal/pwm.h>
#include <embr/hal/quad_timer.h>
#include <embr/hal/spi.h>
#include <embr/hal/system.h>
#include <embr/hal/timebase.h>
#include <embr/hal/uart.h>
#include <embr/hal/usb_pcd.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

struct embrDrvSerialUartDev;
struct embrDrvSerialUsbDev;
struct embrDrvSt7789Dev;

/**
 * @brief Device/HAL object pointers bound at boot so BSP interrupt handlers can
 *        dispatch hardware IRQs without coupling `vmxdeck::board` to `system_context.h`
 *        or `vmxdeck::client_core`.
 */
typedef struct vmxDeckBoardIrqTargets
{
    /** @brief System 1 kHz HAL timebase instance. */
    embrHalTimebaseObj_t *pTimebase;
    /** @brief Debug/Renode UART serial driver instance. */
    struct embrDrvSerialUartDev *pSerialUart;
    /** @brief ST7789VW SPI+DMA display driver instance. */
    struct embrDrvSt7789Dev *pDisplay;
    /** @brief USB CDC-ACM virtual COM port driver instance. */
    struct embrDrvSerialUsbDev *pSerialUsb;
} vmxDeckBoardIrqTargets_t;

/**
 * @brief Complete immutable board hardware descriptor supplied by the active
 *        `VMXDECK_BOARD`.
 */
typedef struct vmxDeckBoardConfig
{
    /** @brief Short board name for UI diagnostics. */
    const char *pName;
    /** @brief Boot log banner string. */
    const char *pBootBanner;
    /** @brief Human-readable debug UART label. */
    const char *pDebugUartLabel;

    /** @brief System oscillator/PLL/bus clock config. */
    embrHalClockConfig_t clock;
    /** @brief Dedicated HAL 1 kHz tick timer config. */
    embrHalTimebaseConfig_t timebase;

    /** @brief Status LED GPIO config. */
    embrHalGpioConfig_t ledGpio;
    /** @brief True if LOW illuminates status LED. */
    bool bLedActiveLow;

    /** @brief UART hardware config (callbacks bound at init). */
    embrHalUartConfig_t uart;

    /** @brief Navigation encoder quadrature timer config. */
    embrHalQuadTimerConfig_t encNavTimer;
    /** @brief Navigation encoder pushbutton GPIO config. */
    embrHalGpioConfig_t encNavButton;
    /** @brief True for active-low navigation switch. */
    bool bEncNavActiveLow;

    /** @brief Volume encoder quadrature timer config. */
    embrHalQuadTimerConfig_t encVolTimer;
    /** @brief Volume encoder pushbutton GPIO config. */
    embrHalGpioConfig_t encVolButton;
    /** @brief True for active-low volume switch. */
    bool bEncVolActiveLow;

    /** @brief USB PCD hardware config (callbacks bound at init). */
    embrHalUsbPcdConfig_t usbPcd;
    /** @brief USB Vendor ID (`idVendor`). */
    uint16_t usbVid;
    /** @brief USB Product ID (`idProduct`). */
    uint16_t usbPid;

    /** @brief Backlight PWM timer & pin config. */
    embrHalPwmConfig_t backlightPwm;
    /** @brief PWM compare value for 100% brightness. */
    uint32_t backlightMaxCmp;
    /** @brief True if inverted PWM polarity. */
    bool bBacklightActiveLow;

    /** @brief LCD chip-select GPIO config. */
    embrHalGpioConfig_t lcdCs;
    /** @brief LCD data/command GPIO config. */
    embrHalGpioConfig_t lcdDc;
    /** @brief LCD hardware reset GPIO config. */
    embrHalGpioConfig_t lcdRst;
    /** @brief LCD SPI + TX DMA config (callback bound at init). */
    embrHalSpiConfig_t lcdSpi;
    /** @brief Panel orientation as mounted on this board. */
    embrDrvDisplayOrientation_t lcdOrientation;
    /** @brief Pixel format of the frames flushed to the panel. */
    embrDrvDisplayPixelFormat_t lcdPixelFormat;
} vmxDeckBoardConfig_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Returns the active board's immutable configuration descriptor.
 * @return Non-NULL pointer to static read-only board configuration.
 */
const vmxDeckBoardConfig_t *vmxDeckBoardGetConfig(void);

/**
 * @brief Binds the device/HAL instances dispatched by hardware interrupt
 *        vectors; must be called before `embrHalSystemInit()`.
 * @param pTargets Target object pointers (copied internally; may be NULL to
 *                 clear).
 */
void vmxDeckBoardBindIrqTargets(const vmxDeckBoardIrqTargets_t *pTargets);

/**
 * @brief Sets up @p pBoot, the app's side of the bootloader contract, on this
 *        board's flash map, and routes the fault handlers to it so the
 *        bootloader counts a crash. Call after `embrHalSystemInit()`.
 * @param pBoot     Caller-owned state.
 * @param taskCount Tasks that must check in before each watchdog feed.
 * @return True when running from the slot under a valid bootloader info block;
 *         false when no bootloader info block is present, leaving @p pBoot inert.
 */
bool vmxDeckBoardBootInit(embrBootApp_t *pBoot, uint32_t taskCount);

#ifdef __cplusplus
}
#endif

/** @} */ /* end of vmxdeck_client_firmware */
