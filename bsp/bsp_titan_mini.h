#ifndef BSP_BSP_TITAN_MINI_H
#define BSP_BSP_TITAN_MINI_H

#include "core/err.h"
#include "core/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief Initialize board RGB LED GPIOs (active-low: P109=R, P108=G, P110=B). */
KEEL_NODISCARD keel_err_t bsp_led_init(void);

/** @brief Set board RGB LED channels (true = ON, false = OFF). */
void bsp_led_set(bool red, bool green, bool blue);

/** @brief Initialize shared IPC memory (CPU0 clears SHM) and release CPU1 (Cortex-M33). */
KEEL_NODISCARD keel_err_t bsp_dualcore_start_secondary(void);

/** @brief Return true once CPU1 has completed boot and published its ready signature. */
bool bsp_dualcore_secondary_ready(void);

/** @brief Read CPU1's latest published heartbeat count. */
uint32_t bsp_dualcore_secondary_heartbeat(void);

/** @brief Read CPU1's latest published millisecond tick. */
uint32_t bsp_dualcore_secondary_tick_ms(void);

/** @brief Signal from CPU1 that boot is complete and IPC ring buffers are live. */
void bsp_dualcore_signal_ready(void);

/** @brief Publish CPU1 heartbeat counter and current tick to shared memory. */
void bsp_dualcore_publish_heartbeat(uint32_t tick_ms);

/** @brief Lock-free SPSC send of bytes to the peer core over Non-Cacheable shared SRAM. */
size_t bsp_dualcore_send(const uint8_t *data, size_t len);

/** @brief Lock-free SPSC receive of bytes from the peer core over Non-Cacheable shared SRAM. */
size_t bsp_dualcore_recv(uint8_t *out_data, size_t max_len);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BSP_TITAN_MINI_H */
