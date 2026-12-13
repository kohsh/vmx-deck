/**
 * @file pin.h
 * @ingroup embr_boot_port_stm32f4
 * @brief GPIO set-up for the port's modules (private to the port): a pin's
 *        port number picks its register block and its clock-enable bit.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/port/stm32f4/bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

/* ==== Public Function Declarations ======================================== */

/** @brief The pin's GPIO register block. */
GPIO_TypeDef *embrBootPinGpio(embrBootPin_t pin);

/** @brief A push-pull output, high speed, starting at @p bHigh. */
void embrBootPinOutput(embrBootPin_t pin, bool bHigh);

/** @brief An alternate function @p af, very high speed, no pull. */
void embrBootPinAlternate(embrBootPin_t pin, uint8_t af);

/** @brief An input, pulled up (@p bPullUp) or down. */
void embrBootPinInput(embrBootPin_t pin, bool bPullUp);

/** @brief Back to its reset state: input, no pull. */
void embrBootPinRelease(embrBootPin_t pin);

/** @brief Drives an output pin. */
void embrBootPinWrite(embrBootPin_t pin, bool bHigh);

/** @brief Reads a pin's level. */
bool embrBootPinRead(embrBootPin_t pin);
