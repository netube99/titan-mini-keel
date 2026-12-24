#include "mcu_port.h"

#include "bsp_api.h"
#include "r_ioport.h"
#include "r_sci_b_uart.h"
#include "core/err.h"
#include "core/port.h"
#include "core/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RA8P1_UART_BAUD_ERROR_X1000 5000u
#define RA8P1_UART_EMERG_POLL_LIMIT 500000u
#define RA8P1_SCI_CHR_8BIT 2u
#define RA8P1_SCI_CFCLR_ALL 0xFFFFFFFFu

static ioport_instance_ctrl_t g_ioport_ctrl;
static bool g_ioport_ready = false;

static R_SCI_B0_Type *ra8p1_sci_reg(uint8_t channel)
{
    switch (channel)
    {
    case 0u:
        return R_SCI_B0;
    case 1u:
        return R_SCI_B1;
    case 2u:
        return R_SCI_B2;
    case 3u:
        return R_SCI_B3;
    case 4u:
        return R_SCI_B4;
    case 5u:
        return R_SCI_B5;
    case 6u:
        return R_SCI_B6;
    case 7u:
        return R_SCI_B7;
    case 8u:
        return R_SCI_B8;
    case 9u:
        return R_SCI_B9;
    default:
        return NULL;
    }
}

keel_err_t ra8p1_ioport_init(void)
{
    static const ioport_cfg_t empty_cfg = {
        .number_of_pins = 0u,
        .p_pin_cfg_data = NULL,
        .p_extend = NULL,
    };

    if (g_ioport_ready)
    {
        return KEEL_OK;
    }
    if (R_IOPORT_Open(&g_ioport_ctrl, &empty_cfg) != FSP_SUCCESS)
    {
        return KEEL_ERR_FAIL;
    }
    g_ioport_ready = true;
    return KEEL_OK;
}

keel_err_t ra8p1_pin_cfg(bsp_io_port_pin_t pin, uint32_t cfg)
{
    keel_err_t err = ra8p1_ioport_init();

    if (err != KEEL_OK)
    {
        return err;
    }
    return (R_IOPORT_PinCfg(&g_ioport_ctrl, pin, cfg) == FSP_SUCCESS) ? KEEL_OK : KEEL_ERR_FAIL;
}

keel_err_t ra8p1_pin_write(bsp_io_port_pin_t pin, bsp_io_level_t level)
{
    keel_err_t err = ra8p1_ioport_init();

    if (err != KEEL_OK)
    {
        return err;
    }
    return (R_IOPORT_PinWrite(&g_ioport_ctrl, pin, level) == FSP_SUCCESS) ? KEEL_OK : KEEL_ERR_FAIL;
}

keel_err_t ra8p1_uart_open(const ra8p1_uart_cfg_t *cfg, uint32_t baudrate)
{
    R_SCI_B0_Type *reg = NULL;
    sci_b_baud_setting_t baud = {0};
    uint32_t spins = 0u;

    if ((cfg == NULL) || (baudrate == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    reg = ra8p1_sci_reg(cfg->channel);
    if (reg == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if ((ra8p1_pin_cfg(cfg->tx_pin, cfg->pin_cfg) != KEEL_OK) ||
        (ra8p1_pin_cfg(cfg->rx_pin, cfg->pin_cfg) != KEEL_OK))
    {
        return KEEL_ERR_FAIL;
    }

    if (R_SCI_B_UART_BaudCalculate(baudrate, false, RA8P1_UART_BAUD_ERROR_X1000, &baud) !=
        FSP_SUCCESS)
    {
        return KEEL_ERR_FAIL;
    }

    /* Configure SCI_B for polling async 8N1 TX without FSP's unconditional RIST wait. */
    R_BSP_MODULE_START(FSP_IP_SCI, cfg->channel);
    reg->CCR0 = R_SCI_B0_CCR0_IDSEL_Msk;
    reg->CCR3 = R_SCI_B0_CCR3_LSBF_Msk | (RA8P1_SCI_CHR_8BIT << R_SCI_B0_CCR3_CHR_Pos) |
                R_SCI_B0_CCR3_RXDESEL_Msk;
    reg->CCR2 = baud.baudrate_bits;
    reg->CCR1 = R_SCI_B0_CCR1_SPB2DT_Msk | R_SCI_B0_CCR1_SPB2IO_Msk;
    reg->CCR4 = 0u;
    reg->CFCLR = RA8P1_SCI_CFCLR_ALL;
    reg->CCR0 = R_SCI_B0_CCR0_IDSEL_Msk | R_SCI_B0_CCR0_TE_Msk;

    while (reg->CESR_b.TIST == 0u)
    {
        if (spins >= RA8P1_UART_EMERG_POLL_LIMIT)
        {
            return KEEL_ERR_TIMEOUT;
        }
        spins++;
    }
    return KEEL_OK;
}

keel_err_t ra8p1_uart_write(const ra8p1_uart_cfg_t *cfg, const uint8_t *data, size_t len,
                            uint32_t timeout_ms)
{
    R_SCI_B0_Type *reg = NULL;
    uint32_t start_ms = 0u;

    if ((cfg == NULL) || ((data == NULL) && (len > 0u)))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (len == 0u)
    {
        return KEEL_OK;
    }

    reg = ra8p1_sci_reg(cfg->channel);
    if (reg == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    start_ms = keel_tick_ms();
    for (size_t i = 0u; i < len; i++)
    {
        while (reg->CSR_b.TDRE == 0u)
        {
            if (keel_tick_elapsed(start_ms, timeout_ms))
            {
                return KEEL_ERR_TIMEOUT;
            }
        }
        reg->TDR_BY = data[i];
    }

    while (reg->CSR_b.TEND == 0u)
    {
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }
    return KEEL_OK;
}

void ra8p1_uart_emergency_write(const ra8p1_uart_cfg_t *cfg, const uint8_t *data, size_t len)
{
    R_SCI_B0_Type *reg = NULL;

    if ((cfg == NULL) || (data == NULL) || (len == 0u))
    {
        return;
    }

    reg = ra8p1_sci_reg(cfg->channel);
    if (reg == NULL)
    {
        return;
    }

    for (size_t i = 0u; i < len; i++)
    {
        uint32_t spins = 0u;

        while (reg->CSR_b.TDRE == 0u)
        {
            if (spins >= RA8P1_UART_EMERG_POLL_LIMIT)
            {
                return;
            }
            spins++;
        }
        reg->TDR_BY = data[i];
    }
}
