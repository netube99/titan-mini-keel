#ifndef DRIVERS_IPC_TRANSPORT_H
#define DRIVERS_IPC_TRANSPORT_H

#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Passive transport callbacks injected by bsp/ into middleware/ipc_channel.
 *
 * Keeps Zone A IPC strictly OS- and hardware-agnostic so the full channel protocol
 * compiles and runs under host ASan/UBSan/TSan suites.
 */
typedef struct
{
    void (*notify_peer)(void *ctx);
    void (*mem_barrier)(void);
} ipc_transport_ops_t;

#ifdef __cplusplus
}
#endif

#endif /* DRIVERS_IPC_TRANSPORT_H */
