#include "core/err.h"
#include "core/types.h"
#include "middleware/ipc_channel.h"
#include "tests/keel/test_harness.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TEST_SHM_SIZE 4096u
#define TEST_CONCURRENT_FRAMES 2000u

static uint8_t g_shm_buf[TEST_SHM_SIZE] KEEL_ALIGNED(32);

static void test_notify_count(void *ctx)
{
    _Atomic uint32_t *cnt = (_Atomic uint32_t *)ctx;

    if (cnt != NULL)
    {
        (void)atomic_fetch_add_explicit(cnt, 1u, memory_order_relaxed);
    }
}

static void test_mem_barrier(void)
{
    atomic_thread_fence(memory_order_seq_cst);
}

static void test_ipc_handshake_and_framing(void)
{
    ipc_channel_t primary;
    ipc_channel_t secondary;
    _Atomic uint32_t p_notifies = 0u;
    _Atomic uint32_t s_notifies = 0u;
    const ipc_transport_ops_t ops = {
        .notify_peer = test_notify_count,
        .mem_barrier = test_mem_barrier,
    };
    const uint8_t ping[] = {0x11u, 0x22u, 0x33u, 0x44u};
    const uint8_t pong[] = {0xAAu, 0xBBu};
    uint8_t rx[16];
    size_t rx_len = 0u;

    memset(g_shm_buf, 0xFF, sizeof(g_shm_buf));
    /* Secondary cannot attach before primary initializes shared memory. */
    TEST_ASSERT(ipc_channel_attach_secondary(&secondary, g_shm_buf, sizeof(g_shm_buf), &ops,
                                             &s_notifies) == KEEL_ERR_NOT_INIT);

    TEST_ASSERT(ipc_channel_init_primary(&primary, g_shm_buf, sizeof(g_shm_buf), &ops,
                                         &p_notifies) == KEEL_OK);
    TEST_ASSERT(!ipc_channel_peer_ready(&primary));

    TEST_ASSERT(ipc_channel_attach_secondary(&secondary, g_shm_buf, sizeof(g_shm_buf), &ops,
                                             &s_notifies) == KEEL_OK);
    TEST_ASSERT(ipc_channel_peer_ready(&primary));
    TEST_ASSERT(ipc_channel_peer_ready(&secondary));

    /* Primary -> Secondary frame + wrap-around check */
    TEST_ASSERT(ipc_channel_send_frame(&primary, ping, sizeof(ping)) == KEEL_OK);
    TEST_ASSERT(atomic_load(&p_notifies) == 1u);
    TEST_ASSERT(ipc_channel_recv_frame(&secondary, rx, 2u, &rx_len) == KEEL_ERR_NO_MEM);
    TEST_ASSERT(rx_len == sizeof(ping));
    TEST_ASSERT(ipc_channel_recv_frame(&secondary, rx, sizeof(rx), &rx_len) == KEEL_OK);
    TEST_ASSERT(rx_len == sizeof(ping));
    TEST_ASSERT(memcmp(rx, ping, sizeof(ping)) == 0);
    TEST_ASSERT(ipc_channel_recv_frame(&secondary, rx, sizeof(rx), &rx_len) == KEEL_ERR_EMPTY);

    /* Secondary -> Primary reply + heartbeat supervision */
    TEST_ASSERT(ipc_channel_send_frame(&secondary, pong, sizeof(pong)) == KEEL_OK);
    TEST_ASSERT(ipc_channel_recv_frame(&primary, rx, sizeof(rx), &rx_len) == KEEL_OK);
    TEST_ASSERT(rx_len == sizeof(pong));
    TEST_ASSERT(memcmp(rx, pong, sizeof(pong)) == 0);

    TEST_ASSERT(ipc_channel_heartbeat_read(&primary) == 0u);
    ipc_channel_heartbeat_bump(&secondary);
    ipc_channel_heartbeat_bump(&secondary);
    TEST_ASSERT(ipc_channel_heartbeat_read(&primary) == 2u);
}

typedef struct
{
    ipc_channel_t *secondary;
    bool ok;
} secondary_thread_ctx_t;

static void *secondary_echo_worker(void *arg)
{
    secondary_thread_ctx_t *ctx = (secondary_thread_ctx_t *)arg;
    uint32_t echoed = 0u;
    uint8_t buf[16];

    while (echoed < TEST_CONCURRENT_FRAMES)
    {
        size_t len = 0u;
        keel_err_t err = ipc_channel_recv_frame(ctx->secondary, buf, sizeof(buf), &len);

        if (err == KEEL_OK)
        {
            while (ipc_channel_send_frame(ctx->secondary, buf, len) == KEEL_ERR_FULL)
            {
            }
            ipc_channel_heartbeat_bump(ctx->secondary);
            echoed++;
        }
        else if (err != KEEL_ERR_EMPTY)
        {
            ctx->ok = false;
            return NULL;
        }
    }
    ctx->ok = true;
    return NULL;
}

static void test_ipc_dual_core_tsan_stress(void)
{
    ipc_channel_t primary;
    ipc_channel_t secondary;
    pthread_t worker = 0;
    secondary_thread_ctx_t ctx = {.secondary = &secondary, .ok = false};
    const ipc_transport_ops_t ops = {
        .notify_peer = NULL,
        .mem_barrier = test_mem_barrier,
    };

    TEST_ASSERT(ipc_channel_init_primary(&primary, g_shm_buf, sizeof(g_shm_buf), &ops, NULL) ==
                KEEL_OK);
    TEST_ASSERT(ipc_channel_attach_secondary(&secondary, g_shm_buf, sizeof(g_shm_buf), &ops,
                                             NULL) == KEEL_OK);

    TEST_ASSERT(pthread_create(&worker, NULL, secondary_echo_worker, &ctx) == 0);

    for (uint32_t seq = 0u; seq < TEST_CONCURRENT_FRAMES; seq++)
    {
        uint8_t tx[4] = {
            (uint8_t)(seq & 0xFFu),
            (uint8_t)((seq >> 8u) & 0xFFu),
            (uint8_t)((seq >> 16u) & 0xFFu),
            (uint8_t)((seq >> 24u) & 0xFFu),
        };
        uint8_t rx[4] = {0u, 0u, 0u, 0u};
        size_t len = 0u;

        while (ipc_channel_send_frame(&primary, tx, sizeof(tx)) == KEEL_ERR_FULL)
        {
        }
        while (ipc_channel_recv_frame(&primary, rx, sizeof(rx), &len) == KEEL_ERR_EMPTY)
        {
        }
        TEST_ASSERT(len == sizeof(tx));
        TEST_ASSERT(memcmp(tx, rx, sizeof(tx)) == 0);
    }

    TEST_ASSERT(pthread_join(worker, NULL) == 0);
    TEST_ASSERT(ctx.ok);
    TEST_ASSERT(ipc_channel_heartbeat_read(&primary) == TEST_CONCURRENT_FRAMES);
}

int main(void)
{
    test_ipc_handshake_and_framing();
    test_ipc_dual_core_tsan_stress();
    return 0;
}
