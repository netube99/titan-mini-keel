#include "bsp/keel_bsp.h"
#include "bsp/mcu/ra8p1/mcu_port.h"
#include "core/reset.h"

#include <stdbool.h>
#include <stdint.h>

static uint32_t g_reset_bits = KEEL_RESET_NONE;
static bool g_reset_latched = false;

void ra8p1_reset_latch(void)
{
    uint8_t rstsr0 = 0u;
    uint32_t rstsr1 = 0u;
    uint8_t rstsr2 = 0u;
    uint32_t bits = 0u;

    if (g_reset_latched)
    {
        return;
    }

    rstsr0 = R_SYSTEM->RSTSR0;
    rstsr1 = R_SYSTEM->RSTSR1;
    rstsr2 = R_SYSTEM->RSTSR2;

    if ((rstsr0 & R_SYSTEM_RSTSR0_PORF_Msk) != 0u)
    {
        bits |= KEEL_RESET_POR;
    }
    if ((rstsr0 & (R_SYSTEM_RSTSR0_LVD0RF_Msk | R_SYSTEM_RSTSR0_LVD1RF_Msk |
                   R_SYSTEM_RSTSR0_LVD2RF_Msk)) != 0u)
    {
        bits |= KEEL_RESET_BOR;
    }
    if ((rstsr0 & R_SYSTEM_RSTSR0_DPSRSTF_Msk) != 0u)
    {
        bits |= KEEL_RESET_LOW_PWR;
    }
    if ((rstsr1 & (R_SYSTEM_RSTSR1_IWDTRF_Msk | R_SYSTEM_RSTSR1_WDTRF_Msk |
                   R_SYSTEM_RSTSR1_WDT1RF_Msk)) != 0u)
    {
        bits |= KEEL_RESET_WDT;
    }
    if ((rstsr1 & R_SYSTEM_RSTSR1_SWRF_Msk) != 0u)
    {
        bits |= KEEL_RESET_SW;
    }
    if ((bits == 0u) && ((rstsr2 & R_SYSTEM_RSTSR2_CWSF_Msk) != 0u))
    {
        bits |= KEEL_RESET_PIN;
    }

#if (BSP_CFG_CPU_CORE == 0)
    /* Only CPU0 owns and clears the global system reset status registers. */
    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_OM_LPC_BATT);
    R_SYSTEM->RSTSR0 = 0u;
    R_SYSTEM->RSTSR1 = 0u;
    R_SYSTEM->RSTSR2 = 1u; /* Mark warm start for subsequent resets. */
    R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_OM_LPC_BATT);
#endif

    g_reset_bits = bits;
    g_reset_latched = true;
}

uint32_t keel_bsp_reset_cause_bits(void)
{
    return g_reset_bits;
}

const char *keel_bsp_reset_reason(void)
{
    return keel_reset_cause_str(g_reset_bits, "UNKNOWN");
}
