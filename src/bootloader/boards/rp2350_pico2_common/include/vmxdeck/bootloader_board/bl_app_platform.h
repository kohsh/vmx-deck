/**
 * @file bl_app_platform.h
 * @ingroup vmxdeck_bootloader_board
 * @brief RP2350 Embr Boot app-port bridge for bootloader test apps (ARM & RISC-V).
 */
#pragma once

#include <embr/board/rp2350_pico2/board.h>
#include <embr/boot/app/rp2350/app_port.h>
#include <embr/boot/port/rp2350/platform.h>

#define VMXDECK_BL_APP_HAS_PLATFORM_HOOKS 1

/** @brief Returns the RP2350 app-side bootloader port. */
static inline const embrBootAppPort_t *
vmxDeckBlAppPort(
    void
)
{
    return embrBootAppRp2350Port();
}

static embrBootApp_t *s_vmxDeckBlAppFaultTarget = NULL;

static inline void
vmxDeckBlAppOnFault(
    uint32_t faultStatus
)
{
    if (s_vmxDeckBlAppFaultTarget != NULL)
    {
        embrBootAppFaultReset(s_vmxDeckBlAppFaultTarget, faultStatus);
    }
}

static inline void
vmxDeckBlAppInitPlatform(
    embrBootApp_t *pBootApp
)
{
    s_vmxDeckBlAppFaultTarget = pBootApp;
    embrBoardPico2SetFaultHook(vmxDeckBlAppOnFault);
}

_Noreturn static inline void
vmxDeckBlAppTriggerCrash(
    void
)
{
#if defined(__riscv)
    __asm volatile("unimp");
#else
    __asm volatile("udf #0");
#endif
    for (;;)
    {
    }
}
