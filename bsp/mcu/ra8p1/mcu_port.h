#ifndef BSP_MCU_RA8P1_MCU_PORT_H
#define BSP_MCU_RA8P1_MCU_PORT_H

#include "bsp_api.h"
#include "core/err.h"
#include "core/types.h"
#include "r_ioport.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

typedef struct
{
    uint8_t channel;
    bsp_io_port_pin_t tx_pin;
    bsp_io_port_pin_t rx_pin;
    uint32_t pin_cfg;
} ra8p1_uart_cfg_t;

/** @brief Latch hardware reset status flags (CPU0) and refresh SystemCoreClock. */
KEEL_NODISCARD keel_err_t ra8p1_port_clock_init(void);

/** @brief Latch RA8P1 RSTSR0/1/2 flags (cleared on CPU0 only; idempotent). */
void ra8p1_reset_latch(void);

/**
 * @brief Validate secondary core (CPU1) vector table and release CPU1 from reset (CPU0 only).
 * @param vtor_addr  Flash base of CPU1 image (must be 1024 B aligned).
 * @param ram_start  Start of CPU1 SRAM (inclusive) for initial SP validation.
 * @param ram_end    End of CPU1 SRAM (inclusive) for initial SP validation.
 */
KEEL_NODISCARD keel_err_t ra8p1_core1_start(uint32_t vtor_addr, uint32_t ram_start,
                                            uint32_t ram_end);

/** @brief Issue a hardware data memory barrier + send-event (SEV) to wake the peer core. */
void ra8p1_ipc_notify_peer(void *ctx);

/** @brief Issue a hardware data memory barrier for cross-core shared memory visibility. */
void ra8p1_ipc_mem_barrier(void);

/** @brief Initialize SCI_B UART in blocking TX polling mode for diagnostics. */
KEEL_NODISCARD keel_err_t ra8p1_uart_init(const ra8p1_uart_cfg_t *cfg, uint32_t baudrate);

/** @brief Write bytes with bounded tick-based timeout. */
KEEL_NODISCARD keel_err_t ra8p1_uart_write(const ra8p1_uart_cfg_t *cfg, const uint8_t *data,
                                           size_t len, uint32_t timeout_ms);

/** @brief Write bytes using a bounded register poll with zero IRQ/tick dependencies. */
void ra8p1_uart_emergency_write(const ra8p1_uart_cfg_t *cfg, const uint8_t *data, size_t len);

/** @brief Configure a GPIO pin as push-pull output with an initial logic level. */
KEEL_NODISCARD keel_err_t ra8p1_gpio_output_init(bsp_io_port_pin_t pin, bool high);

/** @brief Write logic level to an output GPIO pin. */
void ra8p1_gpio_write(bsp_io_port_pin_t pin, bool high);

/** @brief Toggle an output GPIO pin. */
void ra8p1_gpio_toggle(bsp_io_port_pin_t pin);

#ifdef __cplusplus
}
#endif

#endif /* BSP_MCU_RA8P1_MCU_PORT_H */
