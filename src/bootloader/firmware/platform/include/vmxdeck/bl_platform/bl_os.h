/**
 * @file bl_os.h
 * @ingroup vmxdeck_bl_platform
 * @brief The deck's OS interface (client_os) on bare metal, for its drivers.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_os/os.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/**
 * @brief The bare-metal OS: flag semaphores and delays that sleep (WFI) between
 *        interrupts, kicking the watchdog. Needs vmxDeckBlClockInit() (the
 *        tick wakes them).
 */
vmxDeckOs_t vmxDeckBlOs(void);

#ifdef __cplusplus
}
#endif
