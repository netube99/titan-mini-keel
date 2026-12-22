#include "board_memmap.h"
#include "bsp/bsp_ipc.h"
#include "bsp/mcu/ra8p1/mcu_port.h"
#include "core/err.h"
#include "core/types.h"
#include "drivers/ipc_transport.h"

#include <stddef.h>
#include <stdint.h>

/* Reason: linker script symbols bounding the Non-Cacheable .shared_ipc SRAM region */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint8_t _sshared_ipc[];
extern uint8_t _eshared_ipc[];
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */

static const ipc_transport_ops_t g_cm85_ipc_ops = {
    .notify_peer = ra8p1_ipc_notify_peer,
    .mem_barrier = ra8p1_ipc_mem_barrier,
};

void *bsp_ipc_shared_mem(size_t *out_size)
{
    if (out_size != NULL)
    {
        *out_size = (size_t)((uintptr_t)_eshared_ipc - (uintptr_t)_sshared_ipc);
    }
    return (void *)_sshared_ipc;
}

const ipc_transport_ops_t *bsp_ipc_transport_ops(void)
{
    return &g_cm85_ipc_ops;
}

keel_err_t bsp_ipc_start_secondary_core(void)
{
    return ra8p1_core1_start(TITAN_CM33_FLASH_ORIGIN, TITAN_CM33_RAM_ORIGIN,
                             TITAN_CM33_RAM_ORIGIN + TITAN_CM33_RAM_SIZE);
}
