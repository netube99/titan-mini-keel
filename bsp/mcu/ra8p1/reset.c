#include "bsp/keel_bsp.h"
#include "bsp_api.h"
#include "core/reset.h"

#include <stdbool.h>
#include <stdint.h>

static bool g_reset_latched = false;
static uint32_t g_reset_cause_bits = KEEL_RESET_NONE;

static void ra8p1_latch_reset_cause(void)
{
    uint32_t bits = KEEL_RESET_NONE;
    uint8_t sr0 = 0u;
    uint32_t sr1 = 0u;
    uint8_t sr2 = 0u;

    if (g_reset_latched)
    {
        return;
    }

    sr0 = R_SYSTEM->RSTSR0;
    sr1 = R_SYSTEM->RSTSR1;
    sr2 = R_SYSTEM->RSTSR2;

    if ((sr0 & R_SYSTEM_RSTSR0_DPSRSTF_Msk) != 0u)
    {
        bits |= KEEL_RESET_STANDBY;
    }
    if ((sr1 & R_SYSTEM_RSTSR1_IWDTRF_Msk) != 0u)
    {
        bits |= KEEL_RESET_WDT;
    }
    if ((sr1 & (R_SYSTEM_RSTSR1_WDTRF_Msk | R_SYSTEM_RSTSR1_WDT1RF_Msk)) != 0u)
    {
        bits |= KEEL_RESET_WWDT;
    }
    if ((sr1 & R_SYSTEM_RSTSR1_SWRF_Msk) != 0u)
    {
        bits |= KEEL_RESET_SW;
    }
    if ((sr0 & (R_SYSTEM_RSTSR0_LVD0RF_Msk | R_SYSTEM_RSTSR0_LVD1RF_Msk |
                R_SYSTEM_RSTSR0_LVD2RF_Msk)) != 0u)
    {
        bits |= KEEL_RESET_BOR;
    }
    if ((sr0 & R_SYSTEM_RSTSR0_PORF_Msk) != 0u)
    {
        bits |= KEEL_RESET_POR;
    }
    if ((bits == KEEL_RESET_NONE) && ((sr2 & R_SYSTEM_RSTSR2_CWSF_Msk) != 0u))
    {
        bits |= KEEL_RESET_PIN;
    }

#if (BSP_CFG_CPU_CORE == 0)
    /* Only CPU0 clears system reset flags so CPU1 can still read them if booted early. */
    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_OM_LPC_BATT);
    R_SYSTEM->RSTSR0 = 0u;
    R_SYSTEM->RSTSR1 = 0u;
    R_SYSTEM->RSTSR2 = 0u;
    R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_OM_LPC_BATT);
#endif

    g_reset_cause_bits = bits;
    g_reset_latched = true;
}

uint32_t keel_bsp_reset_cause_bits(void)
{
    ra8p1_latch_reset_cause();
    return g_reset_cause_bits;
}

const char *keel_bsp_reset_reason(void)
{
    ra8p1_latch_reset_cause();
    return keel_reset_cause_str(g_reset_cause_bits, "RESET");
}
