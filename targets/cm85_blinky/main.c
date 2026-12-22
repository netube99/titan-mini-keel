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

#define BLINKY_TAG "cm85_blinky"
#define BLINKY_WDT_TIMEOUT_MS 2000u
#define BLINKY_PERIOD_MS 500u

static ipc_channel_t g_ipc;

static void blinky_report_boot(void)
{
    const keel_fw_info_t *info = keel_fw_info_get();
    keel_bsp_fault_info_t fault;

    KEEL_LOG_I(BLINKY_TAG, "target=%s board=%s v%u.%u.%u git=%s%s type=%s", info->target,
               info->board, (unsigned int)info->ver_major, (unsigned int)info->ver_minor,
               (unsigned int)info->ver_patch, info->git_hash,
               (info->git_dirty != 0u) ? "-dirty" : "", info->build_type);
    KEEL_LOG_I(BLINKY_TAG, "reset=%s clock=%s", keel_bsp_reset_reason(), keel_bsp_clock_desc());
    if (keel_bsp_last_fault(&fault))
    {
        KEEL_LOG_W(BLINKY_TAG,
                   "prev fault: type=%u line=%lu pc=0x%08lx ra=0x%08lx sp=0x%08lx err=%s",
                   (unsigned int)fault.type, (unsigned long)fault.line, (unsigned long)fault.pc,
                   (unsigned long)fault.ra, (unsigned long)fault.sp, keel_err_str(fault.err));
    }
}

static void blinky_start_cpu1(void)
{
    size_t shm_size = 0u;
    void *shm = bsp_ipc_shared_mem(&shm_size);
    keel_err_t err = ipc_channel_init_primary(&g_ipc, shm, shm_size, bsp_ipc_transport_ops(), NULL);

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }

    err = bsp_ipc_start_secondary_core();
    if (err == KEEL_OK)
    {
        KEEL_LOG_I(BLINKY_TAG, "CPU1 (CM33) released from reset");
    }
    else if (err == KEEL_ERR_NOT_FOUND)
    {
        KEEL_LOG_W(BLINKY_TAG, "CPU1 flash slot empty; running CPU0 standalone");
    }
    else
    {
        KEEL_LOG_E(BLINKY_TAG, "CPU1 launch failed: %s", keel_err_str(err));
    }
}

int main(void)
{
    keel_err_t err = keel_bsp_clock_init();

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_watchdog_init(BLINKY_WDT_TIMEOUT_MS);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_diag_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    blinky_report_boot();

    err = board_led_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    blinky_start_cpu1();

    KEEL_LOG_I(BLINKY_TAG, "baremetal heartbeat started (period=%u ms)",
               (unsigned int)BLINKY_PERIOD_MS);

    for (;;)
    {
        keel_bsp_watchdog_kick();
        board_led_heartbeat_toggle();
        KEEL_LOG_D(BLINKY_TAG, "uptime=%lu ms cpu1_ready=%u cpu1_hb=%lu",
                   (unsigned long)keel_tick_ms(), ipc_channel_peer_ready(&g_ipc) ? 1u : 0u,
                   (unsigned long)ipc_channel_heartbeat_read(&g_ipc));
        keel_delay_ms(BLINKY_PERIOD_MS);
    }
}
