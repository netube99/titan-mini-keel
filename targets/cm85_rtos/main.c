#include "board.h"
#include "bsp/bsp_ipc.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/ringbuf.h"
#include "core/types.h"
#include "middleware/ipc_channel.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RTOS_TAG "cm85_rtos"
#define RTOS_WDT_TIMEOUT_MS 2000u
#define RTOS_HB_PERIOD_MS 500u
#define RTOS_TASK_STACK_WORDS 320u
#define RTOS_QUEUE_LEN 4u
#define RTOS_ISR_RB_SIZE 32u
#define RTOS_ISR_READ_MAX 16u
#define RTOS_LOG_LOCK_TIMEOUT_MS 100u

typedef struct
{
    uint32_t seq;
    uint32_t tick_ms;
} rtos_hb_event_t;

static StaticTask_t g_hb_tcb;
static StaticTask_t g_worker_tcb;
static StackType_t g_hb_stack[RTOS_TASK_STACK_WORDS];
static StackType_t g_worker_stack[RTOS_TASK_STACK_WORDS];
static StaticQueue_t g_event_queue_buf;
static uint8_t g_event_queue_storage[RTOS_QUEUE_LEN * sizeof(rtos_hb_event_t)] KEEL_ALIGNED(8);
static QueueHandle_t g_event_queue = NULL;
static StaticSemaphore_t g_log_mutex_buf;
static SemaphoreHandle_t g_log_mutex = NULL;
static keel_ringbuf_t g_isr_rb;
static uint8_t g_isr_rb_storage[RTOS_ISR_RB_SIZE];
static volatile uint32_t g_isr_seq = 0u;
static ipc_channel_t g_ipc;

/* Reason: FreeRTOS tick hook ABI name; runs in SysTick ISR context */
/* NOLINTNEXTLINE(readability-identifier-naming) */
void vApplicationTickHook(void)
{
    uint8_t byte = (uint8_t)(g_isr_seq & 0xFFu);
    g_isr_seq++;

    (void)keel_ringbuf_push(&g_isr_rb, byte);
}

static bool rtos_log_lock(void *ctx)
{
    return xSemaphoreTake((SemaphoreHandle_t)ctx, pdMS_TO_TICKS(RTOS_LOG_LOCK_TIMEOUT_MS)) ==
           pdTRUE;
}

static void rtos_log_unlock(void *ctx)
{
    (void)xSemaphoreGive((SemaphoreHandle_t)ctx);
}

static void rtos_heartbeat_task(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();
    uint32_t seq = 0u;

    KEEL_UNUSED(arg);
    for (;;)
    {
        rtos_hb_event_t ev = {.seq = seq, .tick_ms = keel_tick_ms()};
        seq++;

        keel_bsp_watchdog_kick();
        board_led_heartbeat_toggle();
        if (ipc_channel_peer_ready(&g_ipc))
        {
            uint8_t ping[4] = {
                (uint8_t)(ev.seq & 0xFFu),
                (uint8_t)((ev.seq >> 8u) & 0xFFu),
                (uint8_t)((ev.seq >> 16u) & 0xFFu),
                (uint8_t)((ev.seq >> 24u) & 0xFFu),
            };
            if (ipc_channel_send_frame(&g_ipc, ping, sizeof(ping)) != KEEL_OK)
            {
                KEEL_LOG_W(RTOS_TAG, "ipc tx ring full");
            }
        }
        if (xQueueSend(g_event_queue, &ev, pdMS_TO_TICKS(RTOS_LOG_LOCK_TIMEOUT_MS)) != pdTRUE)
        {
            KEEL_LOG_W(RTOS_TAG, "heartbeat event queue full");
        }
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(RTOS_HB_PERIOD_MS));
    }
}

static void rtos_worker_task(void *arg)
{
    rtos_hb_event_t ev;

    KEEL_UNUSED(arg);
    for (;;)
    {
        if (xQueueReceive(g_event_queue, &ev, portMAX_DELAY) == pdTRUE)
        {
            uint8_t drained[RTOS_ISR_READ_MAX];
            uint8_t pong[8];
            size_t pong_len = 0u;
            size_t n = keel_ringbuf_read(&g_isr_rb, drained, sizeof(drained));
            bool got_pong =
                (ipc_channel_recv_frame(&g_ipc, pong, sizeof(pong), &pong_len) == KEEL_OK);

            KEEL_LOG_I(RTOS_TAG, "hb #%lu tick=%lu ms isr=%u cpu1_hb=%lu pong=%u hwm=%u",
                       (unsigned long)ev.seq, (unsigned long)ev.tick_ms, (unsigned int)n,
                       (unsigned long)ipc_channel_heartbeat_read(&g_ipc), got_pong ? 1u : 0u,
                       (unsigned int)uxTaskGetStackHighWaterMark(NULL));
        }
    }
}

static void rtos_report_boot(void)
{
    const keel_fw_info_t *info = keel_fw_info_get();
    keel_bsp_fault_info_t fault;

    KEEL_LOG_I(RTOS_TAG, "target=%s board=%s v%u.%u.%u git=%s%s", info->target, info->board,
               (unsigned int)info->ver_major, (unsigned int)info->ver_minor,
               (unsigned int)info->ver_patch, info->git_hash,
               (info->git_dirty != 0u) ? "-dirty" : "");
    KEEL_LOG_I(RTOS_TAG, "reset=%s clock=%s", keel_bsp_reset_reason(), keel_bsp_clock_desc());
    if (keel_bsp_last_fault(&fault))
    {
        KEEL_LOG_W(RTOS_TAG, "prev fault: type=%u line=%lu pc=0x%08lx ra=0x%08lx err=%s",
                   (unsigned int)fault.type, (unsigned long)fault.line, (unsigned long)fault.pc,
                   (unsigned long)fault.ra, keel_err_str(fault.err));
    }
}

static void rtos_init_ipc_and_cpu1(void)
{
    size_t shm_size = 0u;
    void *shm = bsp_ipc_shared_mem(&shm_size);
    keel_err_t err = ipc_channel_init_primary(&g_ipc, shm, shm_size, bsp_ipc_transport_ops(), NULL);

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }

    err = bsp_ipc_start_secondary_core();
    if (err == KEEL_OK)
    {
        KEEL_LOG_I(RTOS_TAG, "CPU1 (CM33) released from reset");
    }
    else if (err == KEEL_ERR_NOT_FOUND)
    {
        KEEL_LOG_W(RTOS_TAG, "CPU1 flash slot empty; running CPU0 standalone");
    }
    else
    {
        KEEL_LOG_E(RTOS_TAG, "CPU1 launch failed: %s", keel_err_str(err));
    }
}

int main(void)
{
    keel_err_t err = keel_bsp_clock_init();

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_watchdog_init(RTOS_WDT_TIMEOUT_MS);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_diag_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    rtos_report_boot();

    err = board_led_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_ringbuf_init(&g_isr_rb, g_isr_rb_storage, sizeof(g_isr_rb_storage));
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    rtos_init_ipc_and_cpu1();

    g_log_mutex = xSemaphoreCreateMutexStatic(&g_log_mutex_buf);
    g_event_queue = xQueueCreateStatic(RTOS_QUEUE_LEN, sizeof(rtos_hb_event_t),
                                       g_event_queue_storage, &g_event_queue_buf);
    if ((g_log_mutex == NULL) || (g_event_queue == NULL))
    {
        keel_bsp_fatal(KEEL_ERR_NO_MEM);
    }

    if ((xTaskCreateStatic(rtos_heartbeat_task, "hb", RTOS_TASK_STACK_WORDS, NULL, 2u, g_hb_stack,
                           &g_hb_tcb) == NULL) ||
        (xTaskCreateStatic(rtos_worker_task, "worker", RTOS_TASK_STACK_WORDS, NULL, 1u,
                           g_worker_stack, &g_worker_tcb) == NULL))
    {
        keel_bsp_fatal(KEEL_ERR_NO_MEM);
    }

    KEEL_LOG_I(RTOS_TAG, "starting native FreeRTOS scheduler (2 static tasks)");
    keel_log_set_lock(rtos_log_lock, rtos_log_unlock, g_log_mutex);
    vTaskStartScheduler();
    keel_bsp_fatal(KEEL_ERR_FAIL);
}
