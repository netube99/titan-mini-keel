#ifndef BSP_BOARDS_COMMON_TITAN_MINI_IPC_SHM_H
#define BSP_BOARDS_COMMON_TITAN_MINI_IPC_SHM_H

#include "bsp/boards/common/titan_mini_memmap.h"
#include "bsp_api.h"
#include "core/types.h"

#include <stddef.h>
#include <stdint.h>

#define TITAN_IPC_SHM_MAGIC 0x54495043u  /* "TIPC" */
#define TITAN_IPC_CM33_READY 0x434D3333u /* "CM33" */
#define TITAN_IPC_RING_SIZE 256u
#define TITAN_IPC_RING_MASK (TITAN_IPC_RING_SIZE - 1u)

/* Fixed-ABI lock-free SPSC ring in Non-Cacheable shared SRAM (no embedded pointers). */
typedef struct
{
    volatile uint32_t head;
    volatile uint32_t tail;
    uint8_t data[TITAN_IPC_RING_SIZE];
} titan_ipc_ring_t;

typedef struct
{
    volatile uint32_t shm_magic;
    volatile uint32_t cm33_ready;
    volatile uint32_t cm33_heartbeat;
    volatile uint32_t cm33_tick_ms;
    volatile uint32_t cm85_heartbeat;
    uint32_t reserved[3];
    titan_ipc_ring_t c0_to_c1;
    titan_ipc_ring_t c1_to_c0;
} titan_ipc_shm_t;

KEEL_STATIC_ASSERT((TITAN_IPC_RING_SIZE & TITAN_IPC_RING_MASK) == 0u,
                   "IPC ring size must be power of two");
KEEL_STATIC_ASSERT(sizeof(titan_ipc_shm_t) <= TITAN_SHARED_IPC_SIZE,
                   "IPC shared control block exceeds SHARED_IPC SRAM");

static inline size_t titan_ipc_ring_write(titan_ipc_ring_t *ring, const uint8_t *src, size_t len)
{
    uint32_t head = ring->head;
    uint32_t tail = ring->tail;
    uint32_t free_space = TITAN_IPC_RING_SIZE - (head - tail);
    size_t written = (len < (size_t)free_space) ? len : (size_t)free_space;

    for (size_t i = 0u; i < written; i++)
    {
        ring->data[(head + (uint32_t)i) & TITAN_IPC_RING_MASK] = src[i];
    }
    __DMB();
    ring->head = head + (uint32_t)written;
    __DMB();
    return written;
}

static inline size_t titan_ipc_ring_read(titan_ipc_ring_t *ring, uint8_t *dst, size_t max_len)
{
    uint32_t head = ring->head;
    uint32_t tail = ring->tail;
    uint32_t avail = head - tail;
    size_t read_len = (max_len < (size_t)avail) ? max_len : (size_t)avail;

    __DMB();
    for (size_t i = 0u; i < read_len; i++)
    {
        dst[i] = ring->data[(tail + (uint32_t)i) & TITAN_IPC_RING_MASK];
    }
    __DMB();
    ring->tail = tail + (uint32_t)read_len;
    __DMB();
    return read_len;
}

#endif /* BSP_BOARDS_COMMON_TITAN_MINI_IPC_SHM_H */
