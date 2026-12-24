#include "bsp/boards/common/titan_mini_ipc_shm.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp_api.h"
#include "core/types.h"

#include <stddef.h>
#include <stdint.h>

static titan_ipc_shm_t g_ipc_shm KEEL_USED KEEL_ALIGNED(32) KEEL_SECTION(".shared_ipc");

void bsp_dualcore_signal_ready(void)
{
    g_ipc_shm.cm33_heartbeat = 0u;
    g_ipc_shm.cm33_tick_ms = 0u;
    __DMB();
    g_ipc_shm.cm33_ready = TITAN_IPC_CM33_READY;
    __DSB();
}

void bsp_dualcore_publish_heartbeat(uint32_t tick_ms)
{
    g_ipc_shm.cm33_tick_ms = tick_ms;
    __DMB();
    g_ipc_shm.cm33_heartbeat++;
    __DSB();
}

size_t bsp_dualcore_send(const uint8_t *data, size_t len)
{
    if ((data == NULL) || (len == 0u))
    {
        return 0u;
    }
    return titan_ipc_ring_write(&g_ipc_shm.c1_to_c0, data, len);
}

size_t bsp_dualcore_recv(uint8_t *out_data, size_t max_len)
{
    if ((out_data == NULL) || (max_len == 0u))
    {
        return 0u;
    }
    return titan_ipc_ring_read(&g_ipc_shm.c0_to_c1, out_data, max_len);
}
