#include "bsp_api.h"
#include "core/types.h"
#include "cortex_m.h"

#include <stdint.h>

/* Reason: linker script symbols and C entry point */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint32_t _sstack[];
extern uint32_t _estack[];
extern uint32_t _sidata[];
extern uint32_t _sdata[];
extern uint32_t _edata[];
extern uint32_t _sbss[];
extern uint32_t _ebss[];

extern int main(void);

typedef void (*keel_isr_fn_t)(void);

void Reset_Handler(void);
void Default_Handler(void);

KEEL_WEAK void MemManage_Handler(void) __attribute__((alias("Default_Handler")));
KEEL_WEAK void BusFault_Handler(void) __attribute__((alias("Default_Handler")));
KEEL_WEAK void UsageFault_Handler(void) __attribute__((alias("Default_Handler")));
KEEL_WEAK void SecureFault_Handler(void) __attribute__((alias("Default_Handler")));
KEEL_WEAK void SVC_Handler(void) __attribute__((alias("Default_Handler")));
KEEL_WEAK void DebugMon_Handler(void) __attribute__((alias("Default_Handler")));
KEEL_WEAK void PendSV_Handler(void) __attribute__((alias("Default_Handler")));
KEEL_WEAK void SysTick_Handler(void) __attribute__((alias("Default_Handler")));
KEEL_WEAK void ICU0_IRQHandler(void) __attribute__((alias("Default_Handler")));

void Default_Handler(void)
{
    for (;;)
    {
        __WFI();
    }
}

void Reset_Handler(void)
{
    const uint32_t *src = _sidata;
    uint32_t *dst = _sdata;

    __set_MSPLIM((uint32_t)(uintptr_t)_sstack);

    while (dst < _edata)
    {
        *dst++ = *src++;
    }

    for (dst = _sbss; dst < _ebss; dst++)
    {
        *dst = 0u;
    }

    SystemInit();
    (void)main();

    for (;;)
    {
        __WFI();
    }
}

#define RA8P1_VEC_4(h) (h), (h), (h), (h)
#define RA8P1_VEC_16(h) RA8P1_VEC_4(h), RA8P1_VEC_4(h), RA8P1_VEC_4(h), RA8P1_VEC_4(h)

KEEL_STATIC_ASSERT(BSP_CORTEX_VECTOR_TABLE_ENTRIES == 16u, "Expected 16 Cortex-M core vectors");
KEEL_STATIC_ASSERT(BSP_ICU_VECTOR_NUM_ENTRIES == 96u, "Expected 96 RA8P1 ICU vectors");

/* Full 112-entry Cortex-M + ICU vector table exported as __VECTOR_TABLE for FSP SystemInit(). */
const keel_isr_fn_t __VECTOR_TABLE[BSP_VECTOR_TABLE_MAX_ENTRIES] KEEL_USED
    KEEL_SECTION(".isr_vector") = {
        (keel_isr_fn_t)(uintptr_t)_estack,
        Reset_Handler,
        NMI_Handler,
        HardFault_Handler,
        MemManage_Handler,
        BusFault_Handler,
        UsageFault_Handler,
        SecureFault_Handler,
        NULL,
        NULL,
        NULL,
        SVC_Handler,
        DebugMon_Handler,
        NULL,
        PendSV_Handler,
        SysTick_Handler,
        /* 96 RA8P1 ICU interrupt slots (slot 0 exported as weak ICU0_IRQHandler) */
        ICU0_IRQHandler,
        Default_Handler,
        Default_Handler,
        Default_Handler,
        RA8P1_VEC_4(Default_Handler),
        RA8P1_VEC_4(Default_Handler),
        RA8P1_VEC_4(Default_Handler),
        RA8P1_VEC_16(Default_Handler),
        RA8P1_VEC_16(Default_Handler),
        RA8P1_VEC_16(Default_Handler),
        RA8P1_VEC_16(Default_Handler),
        RA8P1_VEC_16(Default_Handler),
};
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */
