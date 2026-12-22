#include "bsp/keel_bsp.h"
#include "bsp_api.h"
#include "core/err.h"
#include "core/types.h"

#if (BSP_CFG_CPU_CORE == 0)
#include "r_wdt.h"
#endif

#include <stdbool.h>
#include <stdint.h>

#if (BSP_CFG_CPU_CORE == 0)
static wdt_instance_ctrl_t g_wdt_ctrl;
static bool g_wdt_enabled = false;
#endif

keel_err_t keel_bsp_watchdog_init(uint32_t timeout_ms)
{
#if (BSP_CFG_CPU_CORE == 0)
    wdt_cfg_t cfg = {
        .timeout = WDT_TIMEOUT_16384,
        .clock_division = WDT_CLOCK_DIVISION_8192,
        .window_start = WDT_WINDOW_START_100,
        .window_end = WDT_WINDOW_END_0,
        .reset_control = WDT_RESET_CONTROL_RESET,
        .stop_control = WDT_STOP_CONTROL_ENABLE,
        .p_callback = NULL,
        .p_context = NULL,
        .p_extend = NULL,
    };

    if (timeout_ms == 0u)
    {
        g_wdt_enabled = false;
        return KEEL_OK;
    }

    /* At PCLKB = 62.5 MHz, 16384 * 8192 cycles is ~2147 ms; scale down for shorter budgets. */
    if (timeout_ms <= 500u)
    {
        cfg.timeout = WDT_TIMEOUT_4096;
    }
    else if (timeout_ms <= 1000u)
    {
        cfg.timeout = WDT_TIMEOUT_8192;
    }

    if (R_WDT_Open(&g_wdt_ctrl, &cfg) != FSP_SUCCESS)
    {
        return KEEL_ERR_FAIL;
    }
    if (R_WDT_Refresh(&g_wdt_ctrl) != FSP_SUCCESS)
    {
        return KEEL_ERR_FAIL;
    }

    g_wdt_enabled = true;
    return KEEL_OK;
#else
    /* Hardware WDT is owned by CPU0 (primary core supervises CPU1 via IPC heartbeat). */
    KEEL_UNUSED(timeout_ms);
    return KEEL_OK;
#endif
}

void keel_bsp_watchdog_kick(void)
{
#if (BSP_CFG_CPU_CORE == 0)
    if (g_wdt_enabled)
    {
        (void)R_WDT_Refresh(&g_wdt_ctrl);
    }
#endif
}
