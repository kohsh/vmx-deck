/**
 * @file clock.h
 * @ingroup embr_boot_port_stm32f4
 * @brief The millisecond clock, before and after the PLL: at the reset clock
 *        (16 MHz HSI) SysTick is polled, so the fast path needs no
 *        interrupt; in update mode it interrupts every millisecond.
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

/* ==== Public Function Declarations ======================================== */

/** @brief Starts SysTick at the reset clock, polled (no interrupt). */
void embrBootPortClockStartAtReset(void);

/**
 * @brief Runs SYSCLK and the 48 MHz USB clock from the crystal through the
 *        PLL, as @p pClock says, then a 1 ms SysTick interrupt. False if the
 *        crystal or the PLL doesn't start.
 */
bool embrBootPortClockInit(const embrBootClock_t *pClock);

/**
 * @brief Milliseconds: since embrBootPortClockStartAtReset() (counted as
 *        it is polled), or since embrBootPortClockInit().
 */
uint32_t embrBootPortClockNowMs(void);

/** @brief Waits about @p ms milliseconds. */
void embrBootPortClockDelayMs(uint32_t ms);

/** @brief Stops SysTick (before starting an app). */
void embrBootPortClockStop(void);

#ifdef __cplusplus
}
#endif
