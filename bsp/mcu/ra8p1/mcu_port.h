#ifndef BSP_MCU_RA8P1_MCU_PORT_H
#define BSP_MCU_RA8P1_MCU_PORT_H

#include "bsp_api.h"
#include "r_ioport.h"
#include "core/err.h"
#include "core/types.h"

#include <stdbool.h>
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

typedef struct
{
    uint32_t base;
    uint32_t size;
} ra8p1_nocache_region_t;

/** @brief Initialize FSP IOPORT once (idempotent). */
KEEL_NODISCARD keel_err_t ra8p1_ioport_init(void);

/** @brief Configure one GPIO pin via FSP IOPORT. */
KEEL_NODISCARD keel_err_t ra8p1_pin_cfg(bsp_io_port_pin_t pin, uint32_t cfg);

/** @brief Write logic level (0 or 1) to one GPIO pin via FSP IOPORT. */
keel_err_t ra8p1_pin_write(bsp_io_port_pin_t pin, bsp_io_level_t level);

/** @brief Open a polling diagnostic SCI_B UART channel. */
KEEL_NODISCARD keel_err_t ra8p1_uart_open(const ra8p1_uart_cfg_t *cfg, uint32_t baudrate);

/** @brief Blocking timeout-bounded UART write (uses keel_tick_ms()). */
keel_err_t ra8p1_uart_write(const ra8p1_uart_cfg_t *cfg, const uint8_t *data, size_t len,
                            uint32_t timeout_ms);

/** @brief Lockless, tickless emergency UART write (bounded register poll). */
void ra8p1_uart_emergency_write(const ra8p1_uart_cfg_t *cfg, const uint8_t *data, size_t len);

#if (BSP_CFG_CPU_CORE == 0)
typedef struct
{
    uint8_t spi_channel;
    uint8_t dma_channel;
    bsp_io_port_pin_t sck_pin;
    bsp_io_port_pin_t mosi_pin;
    uint32_t sck_pin_cfg;
    uint32_t mosi_pin_cfg;
} ra8p1_spi_dma_cfg_t;

/** @brief Open a TX-only SPI_B master channel paired with a DMAC channel (PCLKA clock source). */
KEEL_NODISCARD keel_err_t ra8p1_spi_dma_open(const ra8p1_spi_dma_cfg_t *cfg, uint32_t bitrate_hz,
                                             uint32_t *actual_bitrate_hz);

/** @brief Blocking 8-bit SPI_B TX write (for short commands and register parameters). */
keel_err_t ra8p1_spi_dma_write8(const ra8p1_spi_dma_cfg_t *cfg, const uint8_t *data, size_t len,
                                uint32_t timeout_ms);

/**
 * @brief High-speed 16-bit SPI_B TX transfer driven by DMAC (MSB-first, D-Cache coherent).
 *
 * @param increment_src  true for framebuffer/bitmap blit; false to repeat data[0] (solid fill).
 */
keel_err_t ra8p1_spi_dma_write16(const ra8p1_spi_dma_cfg_t *cfg, const uint16_t *data, size_t count,
                                 bool increment_src, uint32_t timeout_ms);

/** @brief Configure Armv8-M Non-Cacheable MPU regions and enable CM85 D-Cache. */
KEEL_NODISCARD keel_err_t ra8p1_mpu_dcache_enable(const ra8p1_nocache_region_t *regions,
                                                  size_t count);

/**
 * @brief Validate CPU1's Flash vector table and release CPU1 from reset.
 *
 * @param vtor_addr  CPU1 Flash vector table base address (must be 1024 B aligned).
 * @param flash_end  Exclusive end of CPU1 Flash partition.
 * @param ram_start  Start of CPU1 SRAM partition.
 * @param ram_end    Exclusive end of CPU1 SRAM partition.
 */
KEEL_NODISCARD keel_err_t ra8p1_start_secondary_core(uint32_t vtor_addr, uint32_t flash_end,
                                                     uint32_t ram_start, uint32_t ram_end);

/** @brief Return true when hardware reports CPU1 is active (CPU1ACTCSR.ACT == 1). */
bool ra8p1_secondary_core_active(void);

/** @brief Initialize RA8P1 Ethos-U55 NPU clock, driver, and ICU0 interrupt. */
KEEL_NODISCARD keel_err_t ra8p1_npu_init(void);

/** @brief Invoke a Vela-compiled Ethos-U55 command stream synchronously. */
KEEL_NODISCARD keel_err_t ra8p1_npu_invoke(const void *cms_data, size_t cms_size,
                                           uint64_t *base_addrs, const size_t *base_sizes,
                                           size_t num_tensors);
#endif

#ifdef __cplusplus
}
#endif

#endif /* BSP_MCU_RA8P1_MCU_PORT_H */
