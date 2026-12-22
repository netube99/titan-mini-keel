#include "middleware/ipc_channel.h"

#include "core/err.h"
#include "core/types.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define IPC_SHM_MAGIC 0x4B495043u /* "KIPC" */
#define IPC_SHM_ABI_VERSION 1u
#define IPC_STATE_DOWN 0u
#define IPC_STATE_READY 1u
#define IPC_RING_MASK (IPC_CHANNEL_RING_SIZE - 1u)
#define IPC_FRAME_HDR_SIZE 2u

KEEL_STATIC_ASSERT((IPC_CHANNEL_RING_SIZE & (IPC_CHANNEL_RING_SIZE - 1u)) == 0u,
                   "IPC_CHANNEL_RING_SIZE must be a power of two");
KEEL_STATIC_ASSERT((IPC_CHANNEL_MAX_FRAME_LEN + IPC_FRAME_HDR_SIZE) < IPC_CHANNEL_RING_SIZE,
                   "Max IPC frame must fit inside ring buffer");

typedef struct
{
    _Atomic uint32_t head;
    _Atomic uint32_t tail;
    uint8_t buf[IPC_CHANNEL_RING_SIZE];
} ipc_spsc_ring_t;

/* Fixed-ABI shared-memory layout: zero pointers, identical on 32-bit MCU and 64-bit host tests. */
struct ipc_shm_region
{
    _Atomic uint32_t magic;
    _Atomic uint32_t abi_version;
    _Atomic uint32_t primary_state;
    _Atomic uint32_t secondary_state;
    _Atomic uint32_t secondary_heartbeat;
    uint32_t reserved[3];
    ipc_spsc_ring_t p2s;
    ipc_spsc_ring_t s2p;
};

KEEL_STATIC_ASSERT(sizeof(struct ipc_shm_region) <= IPC_CHANNEL_MIN_SHM_SIZE,
                   "ipc_shm_region exceeds IPC_CHANNEL_MIN_SHM_SIZE");

static void ipc_barrier(const ipc_channel_t *ch)
{
    if ((ch->ops != NULL) && (ch->ops->mem_barrier != NULL))
    {
        ch->ops->mem_barrier();
    }
}

static void ipc_notify(const ipc_channel_t *ch)
{
    if ((ch->ops != NULL) && (ch->ops->notify_peer != NULL))
    {
        ch->ops->notify_peer(ch->ops_ctx);
    }
}

static void ipc_ring_write_bytes(ipc_spsc_ring_t *r, uint32_t start, const uint8_t *src, size_t len)
{
    size_t idx = (size_t)(start & IPC_RING_MASK);
    size_t first = IPC_CHANNEL_RING_SIZE - idx;

    if (first > len)
    {
        first = len;
    }
    memcpy(&r->buf[idx], src, first);
    if (len > first)
    {
        memcpy(&r->buf[0], &src[first], len - first);
    }
}

static void ipc_ring_read_bytes(const ipc_spsc_ring_t *r, uint32_t start, uint8_t *dst, size_t len)
{
    size_t idx = (size_t)(start & IPC_RING_MASK);
    size_t first = IPC_CHANNEL_RING_SIZE - idx;

    if (first > len)
    {
        first = len;
    }
    memcpy(dst, &r->buf[idx], first);
    if (len > first)
    {
        memcpy(&dst[first], &r->buf[0], len - first);
    }
}

static bool ipc_shm_ptr_valid(const void *shm_base, size_t shm_size)
{
    return (shm_base != NULL) && ((((uintptr_t)shm_base) & 3u) == 0u) &&
           (shm_size >= sizeof(struct ipc_shm_region));
}

keel_err_t ipc_channel_init_primary(ipc_channel_t *ch, void *shm_base, size_t shm_size,
                                    const ipc_transport_ops_t *ops, void *ops_ctx)
{
    struct ipc_shm_region *shm = NULL;

    if ((ch == NULL) || !ipc_shm_ptr_valid(shm_base, shm_size))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    memset(shm_base, 0, sizeof(struct ipc_shm_region));
    shm = (struct ipc_shm_region *)shm_base;
    atomic_init(&shm->abi_version, IPC_SHM_ABI_VERSION);
    atomic_init(&shm->primary_state, IPC_STATE_READY);
    atomic_init(&shm->secondary_state, IPC_STATE_DOWN);
    atomic_init(&shm->secondary_heartbeat, 0u);
    atomic_init(&shm->p2s.head, 0u);
    atomic_init(&shm->p2s.tail, 0u);
    atomic_init(&shm->s2p.head, 0u);
    atomic_init(&shm->s2p.tail, 0u);

    ch->shm = shm;
    ch->ops = ops;
    ch->ops_ctx = ops_ctx;
    ch->role = IPC_ROLE_PRIMARY;

    ipc_barrier(ch);
    /* Publish magic last with release semantics so secondary sees fully initialized metadata. */
    atomic_store_explicit(&shm->magic, IPC_SHM_MAGIC, memory_order_release);
    return KEEL_OK;
}

keel_err_t ipc_channel_attach_secondary(ipc_channel_t *ch, void *shm_base, size_t shm_size,
                                        const ipc_transport_ops_t *ops, void *ops_ctx)
{
    struct ipc_shm_region *shm = NULL;

    if ((ch == NULL) || !ipc_shm_ptr_valid(shm_base, shm_size))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    shm = (struct ipc_shm_region *)shm_base;
    if ((atomic_load_explicit(&shm->magic, memory_order_acquire) != IPC_SHM_MAGIC) ||
        (atomic_load_explicit(&shm->abi_version, memory_order_relaxed) != IPC_SHM_ABI_VERSION))
    {
        return KEEL_ERR_NOT_INIT;
    }

    ch->shm = shm;
    ch->ops = ops;
    ch->ops_ctx = ops_ctx;
    ch->role = IPC_ROLE_SECONDARY;

    atomic_store_explicit(&shm->secondary_state, IPC_STATE_READY, memory_order_release);
    ipc_notify(ch);
    return KEEL_OK;
}

bool ipc_channel_peer_ready(const ipc_channel_t *ch)
{
    if ((ch == NULL) || (ch->shm == NULL))
    {
        return false;
    }
    if (ch->role == IPC_ROLE_PRIMARY)
    {
        return atomic_load_explicit(&ch->shm->secondary_state, memory_order_acquire) ==
               IPC_STATE_READY;
    }
    return atomic_load_explicit(&ch->shm->primary_state, memory_order_acquire) == IPC_STATE_READY;
}

keel_err_t ipc_channel_send_frame(ipc_channel_t *ch, const uint8_t *payload, size_t len)
{
    ipc_spsc_ring_t *tx = NULL;
    uint32_t head = 0u;
    uint32_t tail = 0u;
    uint32_t used = 0u;
    size_t total = 0u;
    uint8_t hdr[IPC_FRAME_HDR_SIZE];

    if ((ch == NULL) || (ch->shm == NULL) || ((payload == NULL) && (len > 0u)) ||
        (len > IPC_CHANNEL_MAX_FRAME_LEN))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    tx = (ch->role == IPC_ROLE_PRIMARY) ? &ch->shm->p2s : &ch->shm->s2p;
    head = atomic_load_explicit(&tx->head, memory_order_relaxed);
    tail = atomic_load_explicit(&tx->tail, memory_order_acquire);
    used = head - tail;
    total = IPC_FRAME_HDR_SIZE + len;

    if ((IPC_CHANNEL_RING_SIZE - used) < total)
    {
        return KEEL_ERR_FULL;
    }

    hdr[0] = (uint8_t)(len & 0xFFu);
    hdr[1] = (uint8_t)((len >> 8u) & 0xFFu);
    ipc_ring_write_bytes(tx, head, hdr, IPC_FRAME_HDR_SIZE);
    if (len > 0u)
    {
        ipc_ring_write_bytes(tx, head + IPC_FRAME_HDR_SIZE, payload, len);
    }

    ipc_barrier(ch);
    atomic_store_explicit(&tx->head, head + (uint32_t)total, memory_order_release);
    ipc_notify(ch);
    return KEEL_OK;
}

keel_err_t ipc_channel_recv_frame(ipc_channel_t *ch, uint8_t *out_buf, size_t cap, size_t *out_len)
{
    ipc_spsc_ring_t *rx = NULL;
    uint32_t head = 0u;
    uint32_t tail = 0u;
    uint32_t avail = 0u;
    uint8_t hdr[IPC_FRAME_HDR_SIZE];
    size_t frame_len = 0u;

    if ((ch == NULL) || (ch->shm == NULL) || (out_len == NULL) || ((out_buf == NULL) && (cap > 0u)))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    rx = (ch->role == IPC_ROLE_PRIMARY) ? &ch->shm->s2p : &ch->shm->p2s;
    tail = atomic_load_explicit(&rx->tail, memory_order_relaxed);
    head = atomic_load_explicit(&rx->head, memory_order_acquire);
    avail = head - tail;
    if (avail < IPC_FRAME_HDR_SIZE)
    {
        return KEEL_ERR_EMPTY;
    }

    ipc_ring_read_bytes(rx, tail, hdr, IPC_FRAME_HDR_SIZE);
    frame_len = (size_t)hdr[0] | ((size_t)hdr[1] << 8u);
    if ((frame_len > IPC_CHANNEL_MAX_FRAME_LEN) || (avail < (IPC_FRAME_HDR_SIZE + frame_len)))
    {
        return KEEL_ERR_FAIL;
    }
    if (frame_len > cap)
    {
        *out_len = frame_len;
        return KEEL_ERR_NO_MEM;
    }

    if (frame_len > 0u)
    {
        ipc_ring_read_bytes(rx, tail + IPC_FRAME_HDR_SIZE, out_buf, frame_len);
    }
    *out_len = frame_len;

    ipc_barrier(ch);
    atomic_store_explicit(&rx->tail, tail + IPC_FRAME_HDR_SIZE + (uint32_t)frame_len,
                          memory_order_release);
    return KEEL_OK;
}

void ipc_channel_heartbeat_bump(ipc_channel_t *ch)
{
    if ((ch == NULL) || (ch->shm == NULL))
    {
        return;
    }
    (void)atomic_fetch_add_explicit(&ch->shm->secondary_heartbeat, 1u, memory_order_release);
}

uint32_t ipc_channel_heartbeat_read(const ipc_channel_t *ch)
{
    if ((ch == NULL) || (ch->shm == NULL))
    {
        return 0u;
    }
    return atomic_load_explicit(&ch->shm->secondary_heartbeat, memory_order_acquire);
}
