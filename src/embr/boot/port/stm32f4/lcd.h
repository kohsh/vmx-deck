/**
 * @file lcd.h
 * @ingroup embr_boot_port_stm32f4
 * @brief An ST7789 panel on the board's SPI and DMA stream (private to the
 *        port): commands polled, pixels by DMA, completion polled too, so
 *        no interrupt handler depends on which stream the board wired.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/port/stm32f4/bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

/* ==== Public Function Declarations ======================================== */

/** @brief Sets up the pins, SPI and DMA, resets and wakes the panel, and
 *         turns the backlight on (about 0.4 s). */
void embrBootLcdInit(const embrBootLcd_t *pLcd);

/**
 * @brief Sends @p count pixels (native RGB565, byte-swapped in place for
 *        the wire) to the window (x0, y0)-(x1, y1); returns at once while
 *        the DMA runs. @p pPixels must stay untouched until
 *        embrBootLcdWait().
 */
void embrBootLcdWrite(
    uint16_t  x0,
    uint16_t  y0,
    uint16_t  x1,
    uint16_t  y1,
    uint16_t *pPixels,
    uint32_t  count
);

/** @brief Waits for the last embrBootLcdWrite() to leave the SPI. */
void embrBootLcdWait(void);

/** @brief Waits, then turns the backlight off. */
void embrBootLcdOff(void);
