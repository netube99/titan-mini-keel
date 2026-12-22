#include "board.h"
#include "bsp/bsp_ipc.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/types.h"
#include "middleware/ipc_channel.h"

#include <stddef.h>
#include <stdint.h>

#define WORKER_TAG "cm33_worker"
#define WORKER_ATTACH_RETRY_MS 10u
#define WORKER_HB_PERIOD_MS 250u
#define WORKER_RX_BUF_SIZE 64u

static ipc_channel_t g_ipc;

static void worker_report_boot(void)
{
    const keel_fw_info_t *info = keel_fw_info_get();
    keel_bsp_fault_info_t fault;

    KEEL_LOG_I(WORKER_TAG, "target=%s board=%s v%u.%u.%u git=%s%s", info->target, info->board,
               (unsigned int)info->ver_major, (unsigned int)info->ver_minor,
               (unsigned int)info->ver_patch, info->git_hash,
               (info->git_dirty != 0u) ? "-dirty" : "");
    KEEL_LOG_I(WORKER_TAG, "reset=%s clock=%s", keel_bsp_reset_reason(), keel_bsp_clock_desc());
    if (keel_bsp_last_fault(&fault))
    {
        KEEL_LOG_W(WORKER_TAG, "prev fault: type=%u line=%lu pc=0x%08lx ra=0x%08lx err=%s",
                   (unsigned int)fault.type, (unsigned long)fault.line, (unsigned long)fault.pc,
                   (unsigned long)fault.ra, keel_err_str(fault.err));
    }
}

int main(void)
{
    size_t shm_size = 0u;
    void *shm = NULL;
    uint32_t last_hb_ms = 0u;
    keel_err_t err = keel_bsp_clock_init();

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_diag_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    worker_report_boot();

    shm = bsp_ipc_shared_mem(&shm_size);
    while (ipc_channel_attach_secondary(&g_ipc, shm, shm_size, bsp_ipc_transport_ops(), NULL) !=
           KEEL_OK)
    {
        keel_delay_ms(WORKER_ATTACH_RETRY_MS);
    }
    KEEL_LOG_I(WORKER_TAG, "attached to shared IPC (%u B)", (unsigned int)shm_size);

    last_hb_ms = keel_tick_ms();
    for (;;)
    {
        uint8_t frame[WORKER_RX_BUF_SIZE];
        size_t len = 0u;

        if (ipc_channel_recv_frame(&g_ipc, frame, sizeof(frame), &len) == KEEL_OK)
        {
            if (ipc_channel_send_frame(&g_ipc, frame, len) != KEEL_OK)
            {
                KEEL_LOG_W(WORKER_TAG, "ipc echo tx ring full");
            }
        }

        if (keel_tick_elapsed(last_hb_ms, WORKER_HB_PERIOD_MS))
        {
            last_hb_ms = keel_tick_ms();
            ipc_channel_heartbeat_bump(&g_ipc);
        }

        keel_delay_ms(1u);
    }
}
