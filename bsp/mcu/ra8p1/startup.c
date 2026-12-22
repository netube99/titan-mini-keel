#include "bsp_api.h"
#include "core/types.h"
#include "cortex_m.h"

#include <stdint.h>

/* Reason: linker script stack-top symbol and C entry point */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint32_t _estack;
extern int main(void);
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */

typedef void (*ra8p1_exc_fn_t)(void);

void Reset_Handler(void);
void Default_Handler(void);

/* Reason: Cortex-M85 standard exception handler ABI names */
/* NOLINTBEGIN(readability-identifier-naming) */
void MemManage_Handler(void) __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void) __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void) __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void) __attribute__((weak, alias("Default_Handler")));

void Reset_Handler(void)
{
    SystemInit();
    (void)main();
    for (;;)
    {
        __WFI();
    }
}

void Default_Handler(void)
{
    for (;;)
    {
        __WFI();
    }
}

KEEL_WEAK void bsp_init(void *p_args)
{
    KEEL_UNUSED(p_args);
}

/* Cortex-M85 vector table pinned at Flash origin (.isr_vector). */
const ra8p1_exc_fn_t __VECTOR_TABLE[BSP_CORTEX_VECTOR_TABLE_ENTRIES] KEEL_USED
    KEEL_SECTION(".isr_vector") = {
        (ra8p1_exc_fn_t)(uintptr_t)&_estack,
        Reset_Handler,
        NMI_Handler,
        HardFault_Handler,
        MemManage_Handler,
        BusFault_Handler,
        UsageFault_Handler,
        HardFault_Handler, /* SecureFault routed directly to HardFault_Handler */
        NULL,
        NULL,
        NULL,
        SVC_Handler,
        DebugMon_Handler,
        NULL,
        PendSV_Handler,
        SysTick_Handler,
};
/* NOLINTEND(readability-identifier-naming) */
