#include "bsp/keel_bsp.h"
#include "bsp/mcu/ra8p1/mcu_port.h"
#include "core/err.h"
#include "core/types.h"

#include <stdint.h>

#define RA8P1_CPU1_ACT_KEY 0xA5u
#define RA8P1_VTOR_ALIGN_MASK 0x3FFu

keel_err_t ra8p1_port_clock_init(void)
{
    /* Latch reset flags (CPU0 clears global flags; CPU1 reads non-destructively). */
    ra8p1_reset_latch();

    /* CPU0 runs bsp_clock_init() in SystemInit(); CPU1 inherits CPUCLK1 from CPU0. */
    SystemCoreClockUpdate();
    if (SystemCoreClock == 0u)
    {
        return KEEL_ERR_FAIL;
    }

#ifdef KEEL_USE_FREERTOS
    /* Cortex-M3+ FreeRTOS requires all NVIC priority bits as preemption priority. */
    NVIC_SetPriorityGrouping(0u);
#endif
    return KEEL_OK;
}

uint32_t keel_bsp_cpu_clock_hz(void)
{
    return SystemCoreClock;
}

keel_err_t ra8p1_core1_start(uint32_t vtor_addr, uint32_t ram_start, uint32_t ram_end)
{
#if (BSP_CFG_CPU_CORE == 0)
    const uint32_t *vec = NULL;
    uint32_t init_sp = 0u;
    uint32_t reset_pc = 0u;

    if (((vtor_addr & RA8P1_VTOR_ALIGN_MASK) != 0u) || (ram_start >= ram_end))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    vec = (const uint32_t *)(uintptr_t)vtor_addr;
    init_sp = vec[0];
    reset_pc = vec[1];

    /* Reject erased Flash (0xFFFFFFFF) or malformed vector tables before releasing CPU1. */
    if ((init_sp < ram_start) || (init_sp > ram_end) || ((init_sp & 7u) != 0u) ||
        (reset_pc == 0u) || (reset_pc == 0xFFFFFFFFu) || ((reset_pc & 1u) == 0u))
    {
        return KEEL_ERR_NOT_FOUND;
    }

    __DSB();
    R_CPU_CTRL->CPU1INITVTOR = vtor_addr;
    R_CPU_CTRL->CPU1WAITCR = 0u;
    R_CPU_CTRL->CPU1ACTCSR = ((uint16_t)(RA8P1_CPU1_ACT_KEY << R_CPU_CTRL_CPU1ACTCSR_KEY_Pos)) |
                             (uint16_t)R_CPU_CTRL_CPU1ACTCSR_ACTREQ_Msk;
    __DSB();
    return KEEL_OK;
#else
    KEEL_UNUSED(vtor_addr);
    KEEL_UNUSED(ram_start);
    KEEL_UNUSED(ram_end);
    return KEEL_ERR_NOT_SUPPORTED;
#endif
}

void ra8p1_ipc_notify_peer(void *ctx)
{
    KEEL_UNUSED(ctx);
    __DSB();
    __SEV();
}

void ra8p1_ipc_mem_barrier(void)
{
    __DMB();
}
