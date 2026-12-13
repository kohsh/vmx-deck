/**
 * @file display.h
 * @ingroup embr_boot_port_stm32f4
 * @brief The status screen on the board's panel (#embrBootLcd_t): a title,
 *        two lines, a progress bar, a notice and a footer.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/port/stm32f4/bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

#ifndef EMBR_BOOT_DISPLAY_MAX_WIDTH
/** @brief The widest panel the band buffer holds (16 rows of it). */
#define EMBR_BOOT_DISPLAY_MAX_WIDTH 320U
#endif

/* ==== Types =============================================================== */

/** @brief What the screen shows; NULL texts are left blank. */
typedef struct embrBootScreen
{
    /** @brief The heading, large. */
    const char *pTitle;
    /** @brief First line of status. */
    const char *pLine1;
    /** @brief Second line of status. */
    const char *pLine2;
    /** @brief A line for the user: drawn in the alert colour if @ref bAlert. */
    const char *pNotice;
    /** @brief True to draw @ref pNotice as an alert (an error). */
    bool bAlert;
    /** @brief The progress bar, 0-100, or -1 for none. */
    int8_t percent;
    /** @brief Small print at the bottom. */
    const char *pFooter;
} embrBootScreen_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Starts the panel @p pLcd (which must outlive it; about 0.4 s).
 *        False if there is none or it is wider than
 *        #EMBR_BOOT_DISPLAY_MAX_WIDTH.
 */
bool embrBootPortDisplayInit(const embrBootLcd_t *pLcd);

/** @brief Shows @p pScreen, redrawing only the bands that changed. Texts
 *         are compared by pointer, so pass the same string for the same
 *         text. */
void embrBootPortDisplayDraw(const embrBootScreen_t *pScreen);

/** @brief Waits for the last transfer and turns the backlight off. */
void embrBootPortDisplayStop(void);

#ifdef __cplusplus
}
#endif
