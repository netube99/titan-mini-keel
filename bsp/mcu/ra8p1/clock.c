#include "bsp/keel_bsp.h"
#include "bsp_api.h"
#include "core/err.h"
#include "core/types.h"
#include "cortex_m.h"
#include "mcu_port.h"

#include <stdint.h>

#if (BSP_CFG_CPU_CORE == 0)
#define RA8P1_MPU_MAX_REGIONS 8u
#define RA8P1_MPU_MIN_ALIGN 32u

keel_err_t ra8p1_mpu_dcache_enable(const ra8p1_nocache_region_t *regions, size_t count)
{
    uint8_t mair_nocache = ARM_MPU_ATTR(ARM_MPU_ATTR_NON_CACHEABLE, ARM_MPU_ATTR_NON_CACHEABLE);

    if ((count > RA8P1_MPU_MAX_REGIONS) || ((count > 0u) && (regions == NULL)))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    for (size_t i = 0u; i < count; i++)
    {
        if ((regions[i].size < RA8P1_MPU_MIN_ALIGN) ||
            ((regions[i].base % RA8P1_MPU_MIN_ALIGN) != 0u) ||
            ((regions[i].size % RA8P1_MPU_MIN_ALIGN) != 0u))
        {
            return KEEL_ERR_INVALID_ARG;
        }
    }

    if ((SCB->CCR & SCB_CCR_DC_Msk) != 0u)
    {
        SCB_DisableDCache();
    }

    ARM_MPU_Disable();
    ARM_MPU_SetMemAttr(0u, mair_nocache);

    for (size_t i = 0u; i < count; i++)
    {
        uint32_t rbar = ARM_MPU_RBAR(regions[i].base, ARM_MPU_SH_OUTER, 0u, 1u, 1u);
        uint32_t limit = (regions[i].base + regions[i].size) - RA8P1_MPU_MIN_ALIGN;
        uint32_t rlar = ARM_MPU_RLAR(limit, 0u);

        ARM_MPU_SetRegion((uint32_t)i, rbar, rlar);
    }

    ARM_MPU_Enable(MPU_CTRL_PRIVDEFENA_Msk);
    SCB_EnableDCache();
    return KEEL_OK;
}
#endif

keel_err_t keel_bsp_clock_init(void)
{
    SystemCoreClockUpdate();
    if (SystemCoreClock == 0u)
    {
        return KEEL_ERR_FAIL;
    }

    /* Group 0 (all preemption bits, zero subpriority) is required by FreeRTOS on CM3+/v8-M. */
    NVIC_SetPriorityGrouping(0u);
    return cortex_m_systick_init();
}

uint32_t keel_bsp_cpu_clock_hz(void)
{
    if (SystemCoreClock == 0u)
    {
        SystemCoreClockUpdate();
    }
    return SystemCoreClock;
}

const char *keel_bsp_clock_desc(void)
{
#if (BSP_CFG_CPU_CORE == 0)
    return "RA8P1 CPU0 CM85 PLL1P 1000 MHz (XTAL 24 MHz)";
#else
    return "RA8P1 CPU1 CM33 CPUCLK1 250 MHz (PLL1P /4)";
#endif
}
