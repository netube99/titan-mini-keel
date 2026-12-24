#include "bsp/boards/titan_mini_cm85/board.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define APP_TAG "cm85"
#define APP_CM33_BOOT_WAIT_MS 500u
#define APP_LOOP_PERIOD_MS 500u

static void app_log_boot_banner(void)
{
    const keel_fw_info_t *fw = keel_fw_info_get();
    keel_bsp_fault_info_t fault = {0};

    KEEL_LOG_I(APP_TAG, "=== %s ===", BOARD_NAME);
    KEEL_LOG_I(APP_TAG, "fw=%s board=%s v%u.%u.%u (%s%s) clk=%u Hz", fw->target, fw->board,
               (unsigned)fw->ver_major, (unsigned)fw->ver_minor, (unsigned)fw->ver_patch,
               fw->git_hash, (fw->git_dirty != 0u) ? "-dirty" : "",
               (unsigned)keel_bsp_cpu_clock_hz());
    KEEL_LOG_I(APP_TAG, "clock=%s reset=%s (0x%08x)", keel_bsp_clock_desc(),
               keel_bsp_reset_reason(), (unsigned)keel_bsp_reset_cause_bits());

    if (keel_bsp_last_fault(&fault))
    {
        KEEL_LOG_W(APP_TAG, "prev fault: type=%u err=%s line=%u pc=0x%08x ra=0x%08x sp=0x%08x",
                   (unsigned)fault.type, keel_err_str(fault.err), (unsigned)fault.line,
                   (unsigned)fault.pc, (unsigned)fault.ra, (unsigned)fault.sp);
    }
}

static void app_boot_secondary_core(void)
{
    keel_err_t err = bsp_dualcore_start_secondary();
    uint32_t start_ms = 0u;

    if (err != KEEL_OK)
    {
        KEEL_LOG_W(APP_TAG, "CM33 start skipped/failed: %s", keel_err_str(err));
        return;
    }

    start_ms = keel_tick_ms();
    while (!bsp_dualcore_secondary_ready() && !keel_tick_elapsed(start_ms, APP_CM33_BOOT_WAIT_MS))
    {
        keel_delay_ms(5u);
    }

    if (bsp_dualcore_secondary_ready())
    {
        KEEL_LOG_I(APP_TAG, "CM33 secondary core online (boot=%u ms)",
                   (unsigned)(keel_tick_ms() - start_ms));
    }
    else
    {
        KEEL_LOG_W(APP_TAG, "CM33 activated but ready signature timed out");
    }
}

static size_t app_format_ping(char *dst, size_t dst_size, uint32_t seq)
{
    static const char prefix[] = "PING#";
    char digits[10];
    size_t dpos = sizeof(digits);
    size_t pos = sizeof(prefix) - 1u;

    if (dst_size <= (pos + 1u))
    {
        return 0u;
    }
    memcpy(dst, prefix, pos);
    do
    {
        digits[--dpos] = (char)('0' + (int)(seq % 10u));
        seq /= 10u;
    } while (seq != 0u);

    while ((dpos < sizeof(digits)) && ((pos + 1u) < dst_size))
    {
        dst[pos++] = digits[dpos++];
    }
    dst[pos] = '\0';
    return pos;
}

static void app_exchange_ipc(uint32_t seq)
{
    char tx_buf[24];
    char rx_buf[40];
    size_t tx_len = app_format_ping(tx_buf, sizeof(tx_buf), seq);
    size_t rx_len = 0u;

    if (tx_len > 0u)
    {
        (void)bsp_dualcore_send((const uint8_t *)tx_buf, tx_len);
    }

    keel_delay_ms(20u);
    rx_len = bsp_dualcore_recv((uint8_t *)rx_buf, sizeof(rx_buf) - 1u);
    rx_buf[rx_len] = '\0';

    KEEL_LOG_I(APP_TAG, "seq=%u cm33_ready=%u cm33_hb=%u cm33_ms=%u ipc_rx='%s'", (unsigned)seq,
               bsp_dualcore_secondary_ready() ? 1u : 0u,
               (unsigned)bsp_dualcore_secondary_heartbeat(),
               (unsigned)bsp_dualcore_secondary_tick_ms(), (rx_len > 0u) ? rx_buf : "-");
}

int main(void)
{
    uint32_t seq = 0u;

    if (keel_bsp_clock_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_FAIL);
    }
    if (keel_bsp_diag_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_IO);
    }
    if (bsp_led_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_IO);
    }

    app_log_boot_banner();
    app_boot_secondary_core();

    for (;;)
    {
        uint32_t phase = seq % 3u;

        bsp_led_set(phase == 0u, phase == 1u, phase == 2u);
        app_exchange_ipc(seq);
        seq++;
        keel_delay_ms(APP_LOOP_PERIOD_MS);
    }
}
