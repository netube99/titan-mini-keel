#include "mcu_port.h"

#include "bsp_api.h"
#include "core/err.h"

#include <stdbool.h>
#include <stdint.h>

#define RA8P1_CPU1_VTOR_ALIGN 1024u
#define RA8P1_CPU1_ACT_KEY 0xA5u
#define RA8P1_CPU1_ACT_POLL_LIMIT 200000u

bool ra8p1_secondary_core_active(void)
{
    return (R_CPU_CTRL->CPU1ACTCSR_b.ACT != 0u);
}

keel_err_t ra8p1_start_secondary_core(uint32_t vtor_addr, uint32_t flash_end, uint32_t ram_start,
                                      uint32_t ram_end)
{
    const volatile uint32_t *vec = (const volatile uint32_t *)(uintptr_t)vtor_addr;
    uint32_t initial_sp = 0u;
    uint32_t reset_vec = 0u;
    uint32_t spins = 0u;

    if (((vtor_addr % RA8P1_CPU1_VTOR_ALIGN) != 0u) || (flash_end <= vtor_addr) ||
        (ram_end <= ram_start))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    /* Validate that CPU1 Flash holds a plausible vector table before releasing CPU1. */
    initial_sp = vec[0];
    reset_vec = vec[1];
    if (((initial_sp & 7u) != 0u) || (initial_sp <= ram_start) || (initial_sp > ram_end) ||
        ((reset_vec & 1u) == 0u) || (reset_vec < vtor_addr) || (reset_vec >= flash_end))
    {
        return KEEL_ERR_NOT_FOUND;
    }

    __DSB();
    __ISB();

    R_CPU_CTRL->CPU1INITVTOR = vtor_addr;
    R_CPU_CTRL->CPU1WAITCR = 0u;
    R_CPU_CTRL->CPU1ACTCSR = (uint16_t)((RA8P1_CPU1_ACT_KEY << R_CPU_CTRL_CPU1ACTCSR_KEY_Pos) |
                                        R_CPU_CTRL_CPU1ACTCSR_ACTREQ_Msk);
    __DSB();

    while (R_CPU_CTRL->CPU1ACTCSR_b.ACT == 0u)
    {
        if (spins >= RA8P1_CPU1_ACT_POLL_LIMIT)
        {
            return KEEL_ERR_TIMEOUT;
        }
        spins++;
    }
    return KEEL_OK;
}
