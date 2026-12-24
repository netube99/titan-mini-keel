#include "bsp/boards/titan_mini_cm85/board.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/types.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define APP_TAG "cm85_rtos"
#define APP_SUPERVISOR_STACK_WORDS 512u
#define APP_LED_STACK_WORDS 256u
#define APP_CM33_BOOT_WAIT_MS 500u

static StaticSemaphore_t g_log_mutex_buf;
static SemaphoreHandle_t g_log_mutex = NULL;

static StaticTask_t g_supervisor_tcb;
static StackType_t g_supervisor_stack[APP_SUPERVISOR_STACK_WORDS];

static StaticTask_t g_led_tcb;
static StackType_t g_led_stack[APP_LED_STACK_WORDS];

static bool app_log_lock(void *ctx)
{
    SemaphoreHandle_t mtx = (SemaphoreHandle_t)ctx;

    if ((mtx == NULL) || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return true;
    }
    return (xSemaphoreTake(mtx, pdMS_TO_TICKS(50u)) == pdTRUE);
}

static void app_log_unlock(void *ctx)
{
    SemaphoreHandle_t mtx = (SemaphoreHandle_t)ctx;

    if ((mtx != NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        (void)xSemaphoreGive(mtx);
    }
}

static void app_led_task(void *arg)
{
    uint32_t step = 0u;

    KEEL_UNUSED(arg);
    for (;;)
    {
        uint32_t phase = step % 3u;

        bsp_led_set(phase == 0u, phase == 1u, phase == 2u);
        step++;
        keel_delay_ms(500u);
    }
}

static size_t app_format_ping(char *dst, size_t dst_size, uint32_t seq)
{
    static const char prefix[] = "RTOS#";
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

static void app_supervisor_task(void *arg)
{
    keel_err_t err = bsp_dualcore_start_secondary();
    uint32_t seq = 0u;

    KEEL_UNUSED(arg);
    if (err == KEEL_OK)
    {
        uint32_t start_ms = keel_tick_ms();

        while (!bsp_dualcore_secondary_ready() &&
               !keel_tick_elapsed(start_ms, APP_CM33_BOOT_WAIT_MS))
        {
            keel_delay_ms(5u);
        }
        KEEL_LOG_I(APP_TAG, "CM33 ready=%u (wait=%u ms)", bsp_dualcore_secondary_ready() ? 1u : 0u,
                   (unsigned)(keel_tick_ms() - start_ms));
    }
    else
    {
        KEEL_LOG_W(APP_TAG, "CM33 start failed: %s", keel_err_str(err));
    }

    for (;;)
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
        seq++;
        keel_delay_ms(1000u);
    }
}

int main(void)
{
    const keel_fw_info_t *fw = keel_fw_info_get();
    TaskHandle_t sup_handle = NULL;
    TaskHandle_t led_handle = NULL;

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

    KEEL_LOG_I(APP_TAG, "=== %s (FreeRTOS) ===", BOARD_NAME);
    KEEL_LOG_I(APP_TAG, "fw=%s board=%s v%u.%u.%u clk=%u Hz reset=%s", fw->target, fw->board,
               (unsigned)fw->ver_major, (unsigned)fw->ver_minor, (unsigned)fw->ver_patch,
               (unsigned)keel_bsp_cpu_clock_hz(), keel_bsp_reset_reason());

    g_log_mutex = xSemaphoreCreateMutexStatic(&g_log_mutex_buf);
    KEEL_ASSERT(g_log_mutex != NULL);
    keel_log_set_lock(app_log_lock, app_log_unlock, g_log_mutex);

    sup_handle = xTaskCreateStatic(app_supervisor_task, "sup", APP_SUPERVISOR_STACK_WORDS, NULL, 2u,
                                   g_supervisor_stack, &g_supervisor_tcb);
    led_handle = xTaskCreateStatic(app_led_task, "led", APP_LED_STACK_WORDS, NULL, 1u, g_led_stack,
                                   &g_led_tcb);
    KEEL_ASSERT((sup_handle != NULL) && (led_handle != NULL));

    vTaskStartScheduler();
    keel_bsp_fatal(KEEL_ERR_FAIL);
}
