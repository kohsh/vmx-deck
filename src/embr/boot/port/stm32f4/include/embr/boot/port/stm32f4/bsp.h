/**
 * @file bsp.h
 * @ingroup embr_boot_port_stm32f4
 * @brief The board support package a product links in: everything about its
 *        board that the STM32F4 port needs, in one constant.
 *
 * The port has no pin, clock or peripheral of its own: the product passes
 * its board's #embrBootBsp_t to each module (see the VMX Deck's
 * `src/bootloader/boards/<board>/bl_bsp.c`), so moving the bootloader to
 * another STM32F4 board is a new BSP, not a new port.
 *
 * @defgroup embr_boot_port_stm32f4 Embr Boot Port: STM32F4 (C11 firmware)
 * @brief Embr Boot's lite HAL on the STM32F4 registers, configured by the
 *        board's #embrBootBsp_t.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/core/bl_layout.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief GPIO port numbers for #embrBootPin_t::port. */
#define EMBR_BOOT_PORT_A 0U
#define EMBR_BOOT_PORT_B 1U
#define EMBR_BOOT_PORT_C 2U
#define EMBR_BOOT_PORT_D 3U
#define EMBR_BOOT_PORT_E 4U
#define EMBR_BOOT_PORT_H 7U

/* ==== Types =============================================================== */

/** @brief One GPIO pin. */
typedef struct embrBootPin
{
    /** @brief The port, #EMBR_BOOT_PORT_A to #EMBR_BOOT_PORT_H. */
    uint8_t port;
    /** @brief The pin, 0-15. */
    uint8_t pin;
} embrBootPin_t;

/**
 * @brief The clock tree for update mode, from the HSE crystal through the
 *        PLL (RM0383 §6.3.2): SYSCLK = HSE / M * N / P, USB = HSE / M * N / Q,
 *        which must be 48 MHz.
 */
typedef struct embrBootClock
{
    /** @brief PLLM, 2-63: HSE / M should be 1-2 MHz. */
    uint8_t pllM;
    /** @brief PLLN, 50-432. */
    uint16_t pllN;
    /** @brief PLLP: 2, 4, 6 or 8. */
    uint8_t pllP;
    /** @brief PLLQ, 2-15. */
    uint8_t pllQ;
    /** @brief APB1 divider: 1, 2, 4, 8 or 16 (APB1 at most 50 MHz). */
    uint8_t apb1Div;
    /** @brief Flash wait states for SYSCLK (RM0383 table 5). */
    uint8_t flashLatency;
    /** @brief The resulting SYSCLK, for the 1 ms tick. */
    uint32_t sysclkHz;
} embrBootClock_t;

/** @brief The update button: held at reset, or pressed to accept an image. */
typedef struct embrBootButton
{
    /** @brief Its pin. */
    embrBootPin_t pin;
    /** @brief True if pressed reads low (the pin is then pulled up), false
     *         if pressed reads high (pulled down). */
    bool bActiveLow;
} embrBootButton_t;

/** @brief The USB OTG_FS device port. */
typedef struct embrBootUsb
{
    /** @brief D- (PA11 on the F411). */
    embrBootPin_t dm;
    /** @brief D+ (PA12 on the F411). */
    embrBootPin_t dp;
    /** @brief Their alternate function (10 for OTG_FS). */
    uint8_t af;
    /** @brief The OTG_FS interrupt's priority. */
    uint8_t irqPriority;
} embrBootUsb_t;

/** @brief An ST7789 panel on SPI, written by DMA. */
typedef struct embrBootLcd
{
    /** @brief The SPI peripheral (SPI1-SPI5). */
    SPI_TypeDef *pSpi;
    /** @brief The SPI baud-rate prescaler field, 0-7 (PCLK / 2^(br+1)). */
    uint8_t spiBaudRate;
    /** @brief SPI clock. */
    embrBootPin_t sck;
    /** @brief SPI data out. */
    embrBootPin_t mosi;
    /** @brief Their alternate function. */
    uint8_t af;
    /** @brief Chip select, active low. */
    embrBootPin_t cs;
    /** @brief Data (high) or command (low). */
    embrBootPin_t dc;
    /** @brief Reset, active low. */
    embrBootPin_t rst;
    /** @brief Backlight, on when high. */
    embrBootPin_t backlight;
    /** @brief The DMA stream wired to the SPI's TX request. */
    DMA_Stream_TypeDef *pDmaStream;
    /** @brief That request's channel on the stream, 0-7. */
    uint8_t dmaChannel;
    /** @brief The panel's MADCTL (orientation), e.g. 0xA0 for landscape,
     *         turned over. */
    uint8_t madctl;
    /** @brief Width in pixels, in that orientation. */
    uint16_t width;
    /** @brief Height in pixels, in that orientation. */
    uint16_t height;
} embrBootLcd_t;

/** @brief Everything the port needs to know about a board. */
typedef struct embrBootBsp
{
    /** @brief The flash map: the port erases and programs only the slot. */
    const embrBootLayout_t *pLayout;
    /** @brief The update-mode clocks. */
    embrBootClock_t clock;
    /** @brief The update button. */
    embrBootButton_t button;
    /** @brief The USB port. */
    embrBootUsb_t usb;
    /** @brief The status screen, or NULL for a board without one. */
    const embrBootLcd_t *pLcd;
} embrBootBsp_t;

#ifdef __cplusplus
}
#endif
