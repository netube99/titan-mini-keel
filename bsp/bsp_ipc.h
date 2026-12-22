#ifndef BSP_BSP_IPC_H
#define BSP_BSP_IPC_H

#include "core/err.h"
#include "core/types.h"
#include "drivers/ipc_transport.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief Return the board-owned Non-Cacheable shared IPC memory region. */
void *bsp_ipc_shared_mem(size_t *out_size);

/** @brief Return the board-owned IPC transport ops (doorbell + memory barrier). */
const ipc_transport_ops_t *bsp_ipc_transport_ops(void);

/**
 * @brief Validate CPU1 vector table in Flash and release CPU1 from reset (CPU0 only).
 * @return KEEL_OK on launch, KEEL_ERR_NOT_FOUND if CPU1 Flash slot is erased/invalid,
 *         or KEEL_ERR_NOT_SUPPORTED when invoked on CPU1.
 */
KEEL_NODISCARD keel_err_t bsp_ipc_start_secondary_core(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BSP_IPC_H */
