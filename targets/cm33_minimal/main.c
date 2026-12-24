#include "bsp/boards/titan_mini_cm33/board.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define APP_TAG "cm33"
#define APP_HEARTBEAT_MS 500u

static void app_log_boot_banner(void)
{
    const keel_fw_info_t *fw = keel_fw_info_get();
    keel_bsp_fault_info_t fault = {0};

    KEEL_LOG_I(APP_TAG, "=== %s ===", BOARD_NAME);
    KEEL_LOG_I(APP_TAG, "fw=%s board=%s v%u.%u.%u (%s%s) clk=%u Hz", fw->target, fw->board,
               (unsigned)fw->ver_major, (unsigned)fw->ver_minor, (unsigned)fw->ver_patch,
               fw->git_hash, (fw->git_dirty != 0u) ? "-dirty" : "",
               (unsigned)keel_bsp_cpu_clock_hz());

    if (keel_bsp_last_fault(&fault))
    {
        KEEL_LOG_W(APP_TAG, "prev fault: type=%u err=%s line=%u pc=0x%08x", (unsigned)fault.type,
                   keel_err_str(fault.err), (unsigned)fault.line, (unsigned)fault.pc);
    }
}

static void app_poll_ipc(void)
{
    static const char prefix[] = "PONG:";
    const size_t prefix_len = sizeof(prefix) - 1u;
    char rx_buf[32];
    char tx_buf[40];
    size_t rx_len = bsp_dualcore_recv((uint8_t *)rx_buf, sizeof(rx_buf) - 1u);

    if (rx_len == 0u)
    {
        return;
    }

    rx_buf[rx_len] = '\0';
    memcpy(tx_buf, prefix, prefix_len);
    memcpy(&tx_buf[prefix_len], rx_buf, rx_len);
    tx_buf[prefix_len + rx_len] = '\0';
    (void)bsp_dualcore_send((const uint8_t *)tx_buf, prefix_len + rx_len);
    KEEL_LOG_I(APP_TAG, "ipc echo '%s' -> '%s'", rx_buf, tx_buf);
}

int main(void)
{
    uint32_t last_hb_ms = 0u;
    uint32_t hb_count = 0u;

    if (keel_bsp_clock_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_FAIL);
    }
    if (keel_bsp_diag_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_IO);
    }

    app_log_boot_banner();
    bsp_dualcore_signal_ready();
    last_hb_ms = keel_tick_ms();

    for (;;)
    {
        app_poll_ipc();

        if (keel_tick_elapsed(last_hb_ms, APP_HEARTBEAT_MS))
        {
            last_hb_ms = keel_tick_ms();
            hb_count++;
            bsp_dualcore_publish_heartbeat(last_hb_ms);
            if ((hb_count % 4u) == 0u)
            {
                KEEL_LOG_I(APP_TAG, "alive hb=%u tick=%u ms", (unsigned)hb_count,
                           (unsigned)last_hb_ms);
            }
        }
        keel_delay_ms(5u);
    }
}
