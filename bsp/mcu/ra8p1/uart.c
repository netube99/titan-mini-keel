#include "bsp/mcu/ra8p1/mcu_port.h"
#include "core/err.h"
#include "core/port.h"
#include "r_sci_b_uart.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RA8P1_UART_EMERG_POLL_LIMIT 200000u
#define RA8P1_UART_BAUD_ERROR_X1000 5000u
#define RA8P1_UART_CH_STRIDE 0x100u

static sci_b_uart_instance_ctrl_t g_diag_ctrl;
static sci_b_baud_setting_t g_diag_baud;
static ioport_instance_ctrl_t g_ioport_ctrl;
static bool g_ioport_opened = false;

static R_SCI_B0_Type *ra8p1_sci_reg(uint8_t channel)
{
    uintptr_t base = (uintptr_t)R_SCI0 + ((uintptr_t)channel * (uintptr_t)RA8P1_UART_CH_STRIDE);

    return (R_SCI_B0_Type *)base;
}

static keel_err_t ra8p1_ioport_ensure_open(void)
{
    static const ioport_cfg_t empty_cfg = {
        .number_of_pins = 0u,
        .p_pin_cfg_data = NULL,
    };

    if (!g_ioport_opened)
    {
        if (R_IOPORT_Open(&g_ioport_ctrl, &empty_cfg) != FSP_SUCCESS)
        {
            return KEEL_ERR_FAIL;
        }
        g_ioport_opened = true;
    }
    return KEEL_OK;
}

keel_err_t ra8p1_gpio_output_init(bsp_io_port_pin_t pin, bool high)
{
    uint32_t cfg =
        (uint32_t)IOPORT_CFG_PORT_DIRECTION_OUTPUT |
        (high ? (uint32_t)IOPORT_CFG_PORT_OUTPUT_HIGH : (uint32_t)IOPORT_CFG_PORT_OUTPUT_LOW);

    if (ra8p1_ioport_ensure_open() != KEEL_OK)
    {
        return KEEL_ERR_FAIL;
    }
    if (R_IOPORT_PinCfg(&g_ioport_ctrl, pin, cfg) != FSP_SUCCESS)
    {
        return KEEL_ERR_FAIL;
    }
    return KEEL_OK;
}

void ra8p1_gpio_write(bsp_io_port_pin_t pin, bool high)
{
    (void)R_IOPORT_PinWrite(&g_ioport_ctrl, pin, high ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW);
}

void ra8p1_gpio_toggle(bsp_io_port_pin_t pin)
{
    bsp_io_level_t level = BSP_IO_LEVEL_LOW;

    if (R_IOPORT_PinRead(&g_ioport_ctrl, pin, &level) == FSP_SUCCESS)
    {
        (void)R_IOPORT_PinWrite(&g_ioport_ctrl, pin,
                                (level == BSP_IO_LEVEL_HIGH) ? BSP_IO_LEVEL_LOW
                                                             : BSP_IO_LEVEL_HIGH);
    }
}

keel_err_t ra8p1_uart_init(const ra8p1_uart_cfg_t *cfg, uint32_t baudrate)
{
    sci_b_uart_extended_cfg_t ext_cfg = {
        .clock = SCI_B_UART_CLOCK_INT,
        .rx_edge_start = SCI_B_UART_START_BIT_FALLING_EDGE,
        .noise_cancel = SCI_B_UART_NOISE_CANCELLATION_DISABLE,
        .rx_fifo_trigger = SCI_B_UART_RX_FIFO_TRIGGER_MAX,
        .p_baud_setting = &g_diag_baud,
        .flow_control = SCI_B_UART_FLOW_CONTROL_RTS,
        .flow_control_pin = (bsp_io_port_pin_t)UINT16_MAX,
        .rs485_setting =
            {
                .enable = SCI_B_UART_RS485_DISABLE,
                .polarity = SCI_B_UART_RS485_DE_POLARITY_HIGH,
                .assertion_time = 1u,
                .negation_time = 1u,
            },
        .delay_cycles = 0u,
    };
    uart_cfg_t uart_cfg = {
        .channel = 0u,
        .data_bits = UART_DATA_BITS_8,
        .parity = UART_PARITY_OFF,
        .stop_bits = UART_STOP_BITS_1,
        .p_callback = NULL,
        .p_context = NULL,
        .p_extend = &ext_cfg,
        .p_transfer_tx = NULL,
        .p_transfer_rx = NULL,
        .rxi_ipl = BSP_IRQ_DISABLED,
        .txi_ipl = BSP_IRQ_DISABLED,
        .tei_ipl = BSP_IRQ_DISABLED,
        .eri_ipl = BSP_IRQ_DISABLED,
        .rxi_irq = FSP_INVALID_VECTOR,
        .txi_irq = FSP_INVALID_VECTOR,
        .tei_irq = FSP_INVALID_VECTOR,
        .eri_irq = FSP_INVALID_VECTOR,
    };
    R_SCI_B0_Type *reg = NULL;
    uint32_t spins = 0u;

    if ((cfg == NULL) || (baudrate == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (ra8p1_ioport_ensure_open() != KEEL_OK)
    {
        return KEEL_ERR_FAIL;
    }
    if ((R_IOPORT_PinCfg(&g_ioport_ctrl, cfg->tx_pin, cfg->pin_cfg) != FSP_SUCCESS) ||
        (R_IOPORT_PinCfg(&g_ioport_ctrl, cfg->rx_pin, cfg->pin_cfg) != FSP_SUCCESS))
    {
        return KEEL_ERR_FAIL;
    }

    if (R_SCI_B_UART_BaudCalculate(baudrate, false, RA8P1_UART_BAUD_ERROR_X1000, &g_diag_baud) !=
        FSP_SUCCESS)
    {
        return KEEL_ERR_FAIL;
    }

    uart_cfg.channel = cfg->channel;
    if (R_SCI_B_UART_Open(&g_diag_ctrl, &uart_cfg) != FSP_SUCCESS)
    {
        return KEEL_ERR_FAIL;
    }

    reg = ra8p1_sci_reg(cfg->channel);
    reg->CCR0 |= R_SCI_B0_CCR0_TE_Msk;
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
