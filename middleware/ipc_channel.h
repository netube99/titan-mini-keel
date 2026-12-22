#ifndef MIDDLEWARE_IPC_CHANNEL_H
#define MIDDLEWARE_IPC_CHANNEL_H

#include "core/err.h"
#include "core/types.h"
#include "drivers/ipc_transport.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define IPC_CHANNEL_RING_SIZE 1024u
#define IPC_CHANNEL_MAX_FRAME_LEN 256u
#define IPC_CHANNEL_MIN_SHM_SIZE 2560u

typedef enum
{
    IPC_ROLE_PRIMARY = 0,
    IPC_ROLE_SECONDARY = 1,
} ipc_role_t;

typedef struct ipc_shm_region ipc_shm_region_t;

typedef struct
{
    ipc_shm_region_t *shm;
    const ipc_transport_ops_t *ops;
    void *ops_ctx;
    ipc_role_t role;
} ipc_channel_t;

/** @brief Initialize shared memory as the primary core (zeros region before peer starts). */
KEEL_NODISCARD keel_err_t ipc_channel_init_primary(ipc_channel_t *ch, void *shm_base,
                                                   size_t shm_size, const ipc_transport_ops_t *ops,
                                                   void *ops_ctx);

/** @brief Attach to an already-initialized shared memory region as the secondary core. */
KEEL_NODISCARD keel_err_t ipc_channel_attach_secondary(ipc_channel_t *ch, void *shm_base,
                                                       size_t shm_size,
                                                       const ipc_transport_ops_t *ops,
                                                       void *ops_ctx);

/** @brief Return true once the peer core has completed initialization/attach. */
bool ipc_channel_peer_ready(const ipc_channel_t *ch);

/** @brief Send one length-prefixed frame atomically (all-or-nothing) to the peer core. */
KEEL_NODISCARD keel_err_t ipc_channel_send_frame(ipc_channel_t *ch, const uint8_t *payload,
                                                 size_t len);

/**
 * @brief Receive one length-prefixed frame from the peer core.
 * @return KEEL_OK on frame read, KEEL_ERR_EMPTY if none available, KEEL_ERR_NO_MEM if cap too small.
 */
KEEL_NODISCARD keel_err_t ipc_channel_recv_frame(ipc_channel_t *ch, uint8_t *out_buf, size_t cap,
                                                 size_t *out_len);

/** @brief Increment the secondary-core heartbeat counter (called by secondary core). */
void ipc_channel_heartbeat_bump(ipc_channel_t *ch);

/** @brief Read the latest secondary-core heartbeat counter (for primary-core supervision). */
uint32_t ipc_channel_heartbeat_read(const ipc_channel_t *ch);

#ifdef __cplusplus
}
#endif

#endif /* MIDDLEWARE_IPC_CHANNEL_H */
