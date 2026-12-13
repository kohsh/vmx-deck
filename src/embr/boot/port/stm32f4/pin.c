/**
 * @file pin.c
 * @ingroup embr_boot_port_stm32f4
 * @brief GPIO set-up from #embrBootPin_t, on the registers (RM0383 §8).
 */

/* ==== Application Includes ================================================ */
#include "pin.h"

/* ==== Private Macros ====================================================== */

/** @brief The distance between GPIO ports' register blocks. */
#define PIN_PORT_STRIDE 0x400UL

/** @brief MODER values. */
#define PIN_MODE_INPUT  0U
#define PIN_MODE_OUTPUT 1U
#define PIN_MODE_AF     2U

/** @brief OSPEEDR values. */
#define PIN_SPEED_HIGH      2U
#define PIN_SPEED_VERY_HIGH 3U

/** @brief PUPDR values. */
#define PIN_PULL_NONE 0U
#define PIN_PULL_UP   1U
#define PIN_PULL_DOWN 2U

/* ==== Private Function Implementations ==================================== */

/** @brief Writes a 2-bit field for @p pin in @p *pReg. */
static void
pinField2
(
    volatile uint32_t *pReg,
    uint8_t            pin,
    uint32_t           value
)
{
    const uint32_t shift = 2U * pin;
    *pReg                = (*pReg & ~(3UL << shift)) | (value << shift);
}

/** @brief Turns the port's clock on and sets mode, speed and pull. */
static GPIO_TypeDef *
pinSetUp
(
    embrBootPin_t pin,
    uint32_t      mode,
    uint32_t      speed,
    uint32_t      pull
)
{
    RCC->AHB1ENR |= 1UL << pin.port;
    (void)RCC->AHB1ENR;
    GPIO_TypeDef *pGpio = embrBootPinGpio(pin);
    pinField2(&pGpio->OSPEEDR, pin.pin, speed);
    pinField2(&pGpio->PUPDR, pin.pin, pull);
    pinField2(&pGpio->MODER, pin.pin, mode);
    return pGpio;
}

/* ==== Public Function Implementations ===================================== */

GPIO_TypeDef *
embrBootPinGpio
(
    embrBootPin_t pin
)
{
    return (GPIO_TypeDef *)(GPIOA_BASE + (pin.port * PIN_PORT_STRIDE));
}

void
embrBootPinOutput
(
    embrBootPin_t pin,
    bool          bHigh
)
{
    embrBootPinWrite(pin, bHigh); /* the level first: no glitch */
    (void)pinSetUp(pin, PIN_MODE_OUTPUT, PIN_SPEED_HIGH, PIN_PULL_NONE);
    embrBootPinWrite(pin, bHigh);
}

void
embrBootPinAlternate
(
    embrBootPin_t pin,
    uint8_t       af
)
{
    GPIO_TypeDef *pGpio =
        pinSetUp(pin, PIN_MODE_INPUT, PIN_SPEED_VERY_HIGH, PIN_PULL_NONE);
    volatile uint32_t *pAfr  = &pGpio->AFR[pin.pin >> 3U];
    const uint32_t     shift = 4U * (pin.pin & 7U);
    *pAfr = (*pAfr & ~(0xFUL << shift)) | ((uint32_t)af << shift);
    pinField2(&pGpio->MODER, pin.pin, PIN_MODE_AF);
}

void
embrBootPinInput
(
    embrBootPin_t pin,
    bool          bPullUp
)
{
    (void)pinSetUp(
        pin, PIN_MODE_INPUT, 0U, bPullUp ? PIN_PULL_UP : PIN_PULL_DOWN
    );
}

void
embrBootPinRelease
(
    embrBootPin_t pin
)
{
    GPIO_TypeDef *pGpio = embrBootPinGpio(pin);
    pinField2(&pGpio->MODER, pin.pin, PIN_MODE_INPUT);
    pinField2(&pGpio->PUPDR, pin.pin, PIN_PULL_NONE);
}

void
embrBootPinWrite
(
    embrBootPin_t pin,
    bool          bHigh
)
{
    embrBootPinGpio(pin)->BSRR =
        bHigh ? (1UL << pin.pin) : (1UL << (pin.pin + 16U));
}

bool
embrBootPinRead
(
    embrBootPin_t pin
)
{
    return (embrBootPinGpio(pin)->IDR & (1UL << pin.pin)) != 0U;
}
