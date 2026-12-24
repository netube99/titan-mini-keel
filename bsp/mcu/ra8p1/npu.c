#include "mcu_port.h"

#include "bsp_api.h"
#include "core/err.h"
#include "core/port.h"
#include "core/types.h"
#include "ethosu_driver.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RA8P1_NPU_ICU_SLOT 0u
#define RA8P1_NPU_IRQ_PRIO 2u
#define RA8P1_DCACHE_LINE_SIZE 32u

#define RA8P1_NPU_MAX_SEMS 4u

static struct ethosu_driver g_npu_drv;
static bool g_npu_ready = false;
static volatile uint32_t g_npu_sems[RA8P1_NPU_MAX_SEMS];
static size_t g_npu_sem_next = 0u;

/* Reason: override Arm Ethos-U driver weak heap-backed semaphore with static zero-heap pool. */
void *ethosu_semaphore_create(void)
{
    if (g_npu_sem_next >= RA8P1_NPU_MAX_SEMS)
    {
        return NULL;
    }
    g_npu_sems[g_npu_sem_next] = 0u;
    return (void *)(uintptr_t)&g_npu_sems[g_npu_sem_next++];
}

void ethosu_semaphore_destroy(void *sem)
{
    KEEL_UNUSED(sem);
}

int ethosu_semaphore_take(void *sem, uint64_t timeout)
{
    volatile uint32_t *s = (volatile uint32_t *)sem;
    bool bounded = timeout != UINT64_MAX;
    uint32_t start_ms = 0u;

    /* Reason: inference wait is milliseconds (ETHOSU_SEMAPHORE_WAIT_INFERENCE). SysTick
     * wakes WFE, so a missed NPU IRQ cannot sit forever on an uninitialized LCD. */
    if (bounded)
    {
        start_ms = keel_tick_ms();
    }
    while (*s == 0u)
    {
        if (bounded && keel_tick_elapsed(start_ms, (uint32_t)timeout))
        {
            return -1;
        }
        __WFE();
    }
    __disable_irq();
    if (*s > 0u)
    {
        (*s)--;
    }
    __enable_irq();
    return 0;
}

int ethosu_semaphore_give(void *sem)
{
    volatile uint32_t *s = (volatile uint32_t *)sem;

    (*s)++;
    __DSB();
    __SEV();
    return 0;
}

/* Reason: CMSIS hardware vector name bound in startup.c slot 0. */
/* NOLINTNEXTLINE(readability-identifier-naming) */
void ICU0_IRQHandler(void);

/* NOLINTNEXTLINE(readability-identifier-naming) */
void ICU0_IRQHandler(void)
{
    ethosu_irq_handler(&g_npu_drv);
    R_ICU->IELSR_b[RA8P1_NPU_ICU_SLOT].IR = 0u;
    __DSB();
}

/* Reason: Arm Ethos-U driver weak cache hook override for Cortex-M85 D-Cache coherency. */
/* NOLINTNEXTLINE(readability-non-const-parameter) */
void ethosu_flush_dcache(uint32_t *p, size_t bytes)
{
    if ((SCB->CCR & SCB_CCR_DC_Msk) == 0u)
    {
        return;
    }
    if (p == NULL)
    {
        SCB_CleanDCache();
        return;
    }

    uintptr_t start = (uintptr_t)p & ~(uintptr_t)(RA8P1_DCACHE_LINE_SIZE - 1u);
    uintptr_t end = ((uintptr_t)p + bytes + (RA8P1_DCACHE_LINE_SIZE - 1u)) &
                    ~(uintptr_t)(RA8P1_DCACHE_LINE_SIZE - 1u);

    SCB_CleanDCache_by_Addr((uint32_t *)start, (int32_t)(end - start));
}

/* Reason: Arm Ethos-U driver weak cache hook override for Cortex-M85 D-Cache coherency. */
/* NOLINTNEXTLINE(readability-non-const-parameter) */
void ethosu_invalidate_dcache(uint32_t *p, size_t bytes)
{
    if ((SCB->CCR & SCB_CCR_DC_Msk) == 0u)
    {
        return;
    }
    if (p == NULL)
    {
        SCB_CleanInvalidateDCache();
        return;
    }

    uintptr_t start = (uintptr_t)p & ~(uintptr_t)(RA8P1_DCACHE_LINE_SIZE - 1u);
    uintptr_t end = ((uintptr_t)p + bytes + (RA8P1_DCACHE_LINE_SIZE - 1u)) &
                    ~(uintptr_t)(RA8P1_DCACHE_LINE_SIZE - 1u);

    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)start, (int32_t)(end - start));
}

keel_err_t ra8p1_npu_init(void)
{
    if (g_npu_ready)
    {
        return KEEL_OK;
    }

    R_BSP_MODULE_START(FSP_IP_NPU, 0u);

    if (ethosu_init(&g_npu_drv, (void *)R_NPU_BASE, NULL, 0u, 1u, 1u) != 0)
    {
        return KEEL_ERR_FAIL;
    }
    /* Keep NPU powered/clocked across frames so CONFIG/ID stay readable & avoid per-frame reset. */
    if (ethosu_request_power(&g_npu_drv) != 0)
    {
        return KEEL_ERR_FAIL;
    }
    /* Vela puts IFM/OFM in scratch (region 1) and fast-scratch (region 2, same SRAM). */
    ethosu_set_basep_cache_mask(&g_npu_drv, 0x06u, 0x06u);

    R_ICU->IELSR[RA8P1_NPU_ICU_SLOT] = (uint32_t)ELC_EVENT_NPU_IRQ;
    /* Reason: slot 0 is a device IRQ. The tidy bridge enum only lists system exceptions. */
    IRQn_Type npu_irq =
        (IRQn_Type)RA8P1_NPU_ICU_SLOT; /* NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange) */
    NVIC_SetPriority(npu_irq, RA8P1_NPU_IRQ_PRIO);
    NVIC_ClearPendingIRQ(npu_irq);
    NVIC_EnableIRQ(npu_irq);

    g_npu_ready = true;
    return KEEL_OK;
}

keel_err_t ra8p1_npu_invoke(const void *cms_data, size_t cms_size, uint64_t *base_addrs,
                            const size_t *base_sizes, size_t num_tensors)
{
    if (!g_npu_ready)
    {
        return KEEL_ERR_FAIL;
    }
    if ((cms_data == NULL) || (cms_size == 0u) || (base_addrs == NULL) || (base_sizes == NULL) ||
        (num_tensors == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (ethosu_invoke_async(&g_npu_drv, cms_data, (int)cms_size, base_addrs, base_sizes,
                            (int)num_tensors, NULL) < 0)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (ethosu_wait(&g_npu_drv, true) != 0)
    {
        return KEEL_ERR_IO;
    }
    return KEEL_OK;
}
