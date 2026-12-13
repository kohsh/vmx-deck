/**
 * @file bl_screen_none.c
 * @ingroup vmxdeck_bl_firmware
 * @brief The status screen for a build without one (VMXDECK_BL_DISPLAY
 *        OFF): every call does nothing, and no display code is linked.
 */

/* ==== Application Includes ================================================ */
#include "bl_screen.h"

/* ==== Public Function Implementations ===================================== */

void
vmxDeckBlScreenStart
(
    const embrBootBsp_t *pBsp,
    uint8_t              reason
)
{
    (void)pBsp;
    (void)reason;
}

void
vmxDeckBlScreenShow
(
    void                 *pCtx,
    const embrBootView_t *pView
)
{
    (void)pCtx;
    (void)pView;
}

void
vmxDeckBlScreenStop
(
    void
)
{
}
