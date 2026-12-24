#include "bsp/boards/common/titan_mini_ipc_shm.h"
#include "bsp/boards/common/titan_mini_memmap.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp_api.h"
#include "core/err.h"
#include "core/types.h"
#include "mcu_port.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static titan_ipc_shm_t g_ipc_shm KEEL_USED KEEL_ALIGNED(32) KEEL_SECTION(".shared_ipc");

keel_err_t bsp_dualcore_start_secondary(void)
{
    /* CPU0 owns shared IPC SRAM zeroing before releasing CPU1 from reset. */
    memset(&g_ipc_shm, 0, sizeof(g_ipc_shm));
    __DMB();
    g_ipc_shm.shm_magic = TITAN_IPC_SHM_MAGIC;
    __DSB();

    return ra8p1_start_secondary_core(
        TITAN_CM33_FLASH_ORIGIN, TITAN_CM33_FLASH_ORIGIN + TITAN_CM33_FLASH_SIZE,
        TITAN_CM33_RAM_ORIGIN, TITAN_CM33_RAM_ORIGIN + TITAN_CM33_RAM_SIZE);
}

bool bsp_dualcore_secondary_ready(void)
{
    __DMB();
    return (g_ipc_shm.cm33_ready == TITAN_IPC_CM33_READY);
}

uint32_t bsp_dualcore_secondary_heartbeat(void)
{
    __DMB();
    return g_ipc_shm.cm33_heartbeat;
}

uint32_t bsp_dualcore_secondary_tick_ms(void)
{
    __DMB();
    return g_ipc_shm.cm33_tick_ms;
}

size_t bsp_dualcore_send(const uint8_t *data, size_t len)
{
    if ((data == NULL) || (len == 0u))
    {
        return 0u;
    }
    return titan_ipc_ring_write(&g_ipc_shm.c0_to_c1, data, len);
}

size_t bsp_dualcore_recv(uint8_t *out_data, size_t max_len)
{
    if ((out_data == NULL) || (max_len == 0u))
    {
        return 0u;
    }
    return titan_ipc_ring_read(&g_ipc_shm.c1_to_c0, out_data, max_len);
}
