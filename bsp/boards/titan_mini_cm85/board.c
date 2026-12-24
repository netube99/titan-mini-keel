#include "bsp/boards/common/titan_mini_memmap.h"
#include "bsp/boards/common/titan_mini_pins.h"
#include "bsp/boards/titan_mini_cm85/board_memmap.h"
#include "bsp/keel_bsp.h"
#include "bsp_api.h"
#include "core/err.h"
#include "core/log.h"
#include "core/types.h"
#include "mcu_port.h"

#include <stddef.h>
#include <stdint.h>

#define BOARD_DIAG_TIMEOUT_MS 50u

static const ra8p1_uart_cfg_t g_diag_uart_cfg = {
    .channel = TITAN_CM85_DIAG_UART_CH,
    .tx_pin = TITAN_CM85_DIAG_TX_PIN,
    .rx_pin = TITAN_CM85_DIAG_RX_PIN,
    .pin_cfg = TITAN_CM85_DIAG_PIN_CFG,
};

/* Reason: FSP SystemInit() weak board hook; configures Non-Cacheable MPU regions & D-Cache. */
/* NOLINTNEXTLINE(readability-identifier-naming) */
void bsp_init(void *p_args)
{
    static const ra8p1_nocache_region_t nocache_regions[] = {
        {
            .base = BOARD_RAM_FAULT_ORIGIN,
            .size = BOARD_RAM_FAULT_SIZE,
        },
        {
            .base = BOARD_SHARED_IPC_ORIGIN,
            .size = BOARD_SHARED_IPC_SIZE,
        },
    };

    KEEL_UNUSED(p_args);
    if (ra8p1_mpu_dcache_enable(nocache_regions, KEEL_ARRAY_SIZE(nocache_regions)) != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_FAIL);
    }
}

static void board_uart_log_sink(const char *data, size_t len, const void *ctx)
{
    KEEL_UNUSED(ctx);
    if ((data == NULL) || (len == 0u))
    {
        return;
    }
    (void)ra8p1_uart_write(&g_diag_uart_cfg, (const uint8_t *)data, len, BOARD_DIAG_TIMEOUT_MS);
}

keel_err_t keel_bsp_diag_init(void)
{
    keel_err_t err = ra8p1_uart_open(&g_diag_uart_cfg, TITAN_DIAG_UART_BAUDRATE);

    if (err != KEEL_OK)
    {
        return err;
    }
    keel_log_init(board_uart_log_sink, NULL);
    return KEEL_OK;
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
    if ((data == NULL) || (len == 0u))
    {
        return;
    }
    ra8p1_uart_emergency_write(&g_diag_uart_cfg, (const uint8_t *)data, len);
}
