/**
 * @file bl_display.h
 * @ingroup vmxdeck_bl_platform
 * @brief A few lines of text and a progress bar on the deck's screen (the
 *        ST7789 on SPI1, client_drivers), for bare-metal firmware.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/**
 * @brief What the screen shows, top to bottom. Text is upper case, digits and
 *        ` .:-%/()`; other characters show as spaces. A NULL line is blank.
 *
 * The strings must stay valid between calls: vmxDeckBlDisplayDraw() compares
 * them by address to redraw only what changed.
 */
typedef struct vmxDeckBlScreen
{
    /** @brief The heading, large. */
    const char *pTitle;
    /** @brief Two lines of status. */
    const char *pLine1;
    const char *pLine2;
    /** @brief A line for the user: drawn in the alert colour if @ref bAlert. */
    const char *pNotice;
    /** @brief True to draw @ref pNotice as an alert (an error). */
    bool bAlert;
    /** @brief The progress bar, 0–100, or -1 for none. */
    int8_t percent;
    /** @brief Small print at the bottom. */
    const char *pFooter;
} vmxDeckBlScreen_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Starts the backlight and the LCD (about 0.4 s of panel start-up).
 *        Needs vmxDeckBlClockInit().
 * @return False if either fails; vmxDeckBlDisplayDraw() then does nothing.
 */
bool vmxDeckBlDisplayInit(void);

/** @brief Shows @p pScreen, redrawing only the bands that changed. */
void vmxDeckBlDisplayDraw(const vmxDeckBlScreen_t *pScreen);

/** @brief Waits for the last transfer and turns the backlight off. */
void vmxDeckBlDisplayStop(void);

#ifdef __cplusplus
}
#endif
