#include "board.h"

#include "bsp/keel_bsp.h"
#include "core/log.h"
#include "core/types.h"
#include "cortex_m.h"

#if BOARD_DIAG_USE_RTT
#include "segger_rtt_sink.h"
#endif

keel_err_t keel_bsp_clock_init(void)
{
    keel_err_t err = ra8p1_port_clock_init();

    if (err != KEEL_OK)
    {
        return err;
    }

#ifndef KEEL_USE_FREERTOS
    return cortex_m_systick_init();
#else
    return KEEL_OK;
#endif
}

const char *keel_bsp_clock_desc(void)
{
    return "CM33 CPUCLK1 250MHz (inherited from CPU0)";
}

#if BOARD_DIAG_USE_UART
static const ra8p1_uart_cfg_t g_diag_uart = {
    .channel = TITAN_CM33_DIAG_UART_CH,
    .tx_pin = TITAN_CM33_DIAG_TX_PIN,
    .rx_pin = TITAN_CM33_DIAG_RX_PIN,
    .pin_cfg = TITAN_CM33_DIAG_PIN_CFG,
};

static bool g_diag_uart_active = false;
#endif

#if BOARD_DIAG_USE_UART && (KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR)
static void board_log_uart_sink(const char *data, size_t len, const void *ctx)
{
    const ra8p1_uart_cfg_t *uart = (const ra8p1_uart_cfg_t *)ctx;

    if (uart == NULL)
    {
        return;
    }
    if (ra8p1_uart_write(uart, (const uint8_t *)data, len, 100u) != KEEL_OK)
    {
        return;
    }
}
#endif

#if BOARD_DIAG_USE_UART && BOARD_DIAG_USE_RTT && \
    (KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR)
static void board_log_both_sink(const char *data, size_t len, const void *ctx)
{
    board_log_uart_sink(data, len, ctx);
    bsp_rtt_log_sink(data, len, NULL);
}
#endif

keel_err_t keel_bsp_diag_init(void)
{
#if BOARD_DIAG_USE_UART
    keel_err_t err = ra8p1_uart_init(&g_diag_uart, TITAN_DIAG_BAUDRATE);

    if (err != KEEL_OK)
    {
        return err;
    }
    g_diag_uart_active = true;
#endif

#if BOARD_DIAG_USE_RTT
    bsp_rtt_init();
#endif

#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR
#if BOARD_DIAG_USE_UART && BOARD_DIAG_USE_RTT
    keel_log_init(board_log_both_sink, &g_diag_uart);
#elif BOARD_DIAG_USE_RTT
    keel_log_init(bsp_rtt_log_sink, NULL);
#elif BOARD_DIAG_USE_UART
    keel_log_init(board_log_uart_sink, &g_diag_uart);
#else
    keel_log_init(NULL, NULL);
#endif
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_DEBUG
    keel_log_set_level(KEEL_LOG_LEVEL_DEBUG);
#else
    keel_log_set_level(KEEL_LOG_LEVEL_INFO);
#endif
#endif

    return KEEL_OK;
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
    if ((data == NULL) || (len == 0u))
    {
        return;
    }
#if BOARD_DIAG_USE_UART
    if (g_diag_uart_active)
    {
        ra8p1_uart_emergency_write(&g_diag_uart, (const uint8_t *)data, len);
    }
#endif
#if BOARD_DIAG_USE_RTT
    bsp_rtt_log_sink(data, len, NULL);
#endif
}
