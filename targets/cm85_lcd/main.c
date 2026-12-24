#include "bsp/boards/titan_mini_cm85/board.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/types.h"
#include "drivers/ssd1283.h"

#include <stdint.h>

#define APP_TAG "cm85_lcd"
#define APP_FPS_LOG_INTERVAL 60u

/* 32-byte aligned full 130x130 RGB565 framebuffer (33.8 KB) for clean CM85 D-Cache DMA flushes. */
static uint16_t g_fb[SSD1283_PIXEL_COUNT] KEEL_ALIGNED(32);

static uint16_t app_color_wheel(uint32_t step)
{
    uint32_t pos = step % 768u;
    uint32_t r = 0u;
    uint32_t g = 0u;
    uint32_t b = 0u;

    if (pos < 256u)
    {
        r = 255u - pos;
        g = pos;
    }
    else if (pos < 512u)
    {
        g = 511u - pos;
        b = pos - 256u;
    }
    else
    {
        b = 767u - pos;
        r = pos - 512u;
    }
    return SSD1283_RGB565(r, g, b);
}

static void app_fill_fb(uint16_t color)
{
    for (size_t i = 0u; i < SSD1283_PIXEL_COUNT; i++)
    {
        g_fb[i] = color;
    }
}

int main(void)
{
    const keel_fw_info_t *fw = keel_fw_info_get();
    ssd1283_t lcd = {0};
    uint32_t actual_spi_hz = 0u;
    uint32_t frame = 0u;
    uint32_t window_start_ms = 0u;

    if (keel_bsp_clock_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_FAIL);
    }
    if (keel_bsp_diag_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_IO);
    }
    if (bsp_led_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_IO);
    }

    KEEL_LOG_I(APP_TAG, "=== %s (SSD1283A Full-Screen DMA) ===", BOARD_NAME);
    KEEL_LOG_I(APP_TAG, "fw=%s v%u.%u.%u clk=%u Hz", fw->target, (unsigned)fw->ver_major,
               (unsigned)fw->ver_minor, (unsigned)fw->ver_patch, (unsigned)keel_bsp_cpu_clock_hz());

    if (bsp_lcd_init(&lcd, &actual_spi_hz) != KEEL_OK)
    {
        KEEL_LOG_E(APP_TAG, "SSD1283A init failed");
        keel_bsp_fatal(KEEL_ERR_IO);
    }
    KEEL_LOG_I(APP_TAG, "SSD1283A ready (130x130 RGB565, SPI_B1=%u Hz, DMAC0)",
               (unsigned)actual_spi_hz);

    window_start_ms = keel_tick_ms();
    for (;;)
    {
        app_fill_fb(app_color_wheel(frame * 4u));

        if (ssd1283_flush(&lcd, g_fb) != KEEL_OK)
        {
            KEEL_LOG_E(APP_TAG, "DMA flush failed at frame=%u", (unsigned)frame);
            keel_bsp_fatal(KEEL_ERR_IO);
        }
        frame++;

        if ((frame % APP_FPS_LOG_INTERVAL) == 0u)
        {
            uint32_t elapsed_ms = keel_tick_ms() - window_start_ms;
            uint32_t fps = (elapsed_ms > 0u) ? ((APP_FPS_LOG_INTERVAL * 1000u) / elapsed_ms) : 0u;
            uint32_t phase = (frame / APP_FPS_LOG_INTERVAL) % 3u;

            bsp_led_set(phase == 0u, phase == 1u, phase == 2u);
            KEEL_LOG_I(APP_TAG, "frame=%u %u frames in %u ms (~%u fps)", (unsigned)frame,
                       (unsigned)APP_FPS_LOG_INTERVAL, (unsigned)elapsed_ms, (unsigned)fps);
            window_start_ms = keel_tick_ms();
        }
    }
}
