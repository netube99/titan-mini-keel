#include "bsp/boards/titan_mini_cm85/board.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/types.h"
#include "drivers/ssd1283.h"
#include "targets/cm85_rt_npu/rt_npu_model.h"
#include "targets/cm85_rt_npu/rt_npu_quant.h"
#include "targets/cm85_rt_npu/rt_scene.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define APP_TAG "cm85_rt"
#define APP_FPS_LOG_INTERVAL 30u
#define RT_NPU_OUT_CHANNELS 12u
#define RT_NPU_OUT_SIZE (RT_LOW_W * RT_LOW_H * RT_NPU_OUT_CHANNELS)

/* 65x65x6 INT8 G-Buffer (25.35 KB, 32-byte aligned for Ethos-U55 input basep 3). */
static int8_t g_gbuf[RT_GBUF_SIZE] KEEL_ALIGNED(32);

/* Ethos-U55 scratch SRAM arena (276 KB, 32-byte aligned for basep 1 & 2). */
static uint8_t g_npu_scratch[RT_NPU_SCRATCH_SIZE] KEEL_ALIGNED(32);

/* 65x65x12 INT8 NPU output (50.7 KB, 32-byte aligned for basep 4: 2x2 sub-pixels x RGB). */
static int8_t g_npu_out[RT_NPU_OUT_SIZE] KEEL_ALIGNED(32);

/* 130x130 RGB565 output framebuffer (33.8 KB, 32-byte aligned for SPI_B1 DMAC0). */
static uint16_t g_fb[SSD1283_PIXEL_COUNT] KEEL_ALIGNED(32);

static uint32_t rt_u8_from_i8(int8_t q, float scale, int zp)
{
    float x = ((float)q - (float)zp) * scale;
    int u = 0;

    if (x < 0.0f)
    {
        x = 0.0f;
    }
    else if (x > 1.0f)
    {
        x = 1.0f;
    }
    u = (int)(x * 255.0f + 0.5f);
    if (u > 255)
    {
        u = 255;
    }
    return (uint32_t)u;
}

static uint16_t rt_pix565(int8_t r, int8_t g, int8_t b, float scale, int zp)
{
    return SSD1283_RGB565(rt_u8_from_i8(r, scale, zp), rt_u8_from_i8(g, scale, zp),
                          rt_u8_from_i8(b, scale, zp));
}

/* Fused DepthToSpace(2x) + RGB888->RGB565 unpack directly into the 130x130 DMA framebuffer. */
static void app_unpack_npu_to_fb(const int8_t *npu_out, uint16_t *fb)
{
    for (uint32_t y = 0u; y < RT_LOW_H; y++)
    {
        uint16_t *row0 = &fb[(y * 2u) * SSD1283_WIDTH];
        uint16_t *row1 = &fb[((y * 2u) + 1u) * SSD1283_WIDTH];

        for (uint32_t x = 0u; x < RT_LOW_W; x++)
        {
            const int8_t *p = &npu_out[((y * RT_LOW_W) + x) * RT_NPU_OUT_CHANNELS];

            row0[x * 2u] = rt_pix565(p[0], p[1], p[2], RT_Q_OUT_SCALE, RT_Q_OUT_ZP);
            row0[(x * 2u) + 1u] = rt_pix565(p[3], p[4], p[5], RT_Q_OUT_SCALE, RT_Q_OUT_ZP);
            row1[x * 2u] = rt_pix565(p[6], p[7], p[8], RT_Q_OUT_SCALE, RT_Q_OUT_ZP);
            row1[(x * 2u) + 1u] = rt_pix565(p[9], p[10], p[11], RT_Q_OUT_SCALE, RT_Q_OUT_ZP);
        }
    }
}

/* 2x nearest of the noisy G-buffer. Used when the NPU command stream does not complete. */
static void app_fallback_gbuf_to_fb(const int8_t *gbuf, uint16_t *fb)
{
    for (uint32_t y = 0u; y < RT_LOW_H; y++)
    {
        uint16_t *row0 = &fb[(y * 2u) * SSD1283_WIDTH];
        uint16_t *row1 = &fb[((y * 2u) + 1u) * SSD1283_WIDTH];

        for (uint32_t x = 0u; x < RT_LOW_W; x++)
        {
            const int8_t *p = &gbuf[((y * RT_LOW_W) + x) * RT_GBUF_CHANNELS];
            uint16_t pix = rt_pix565(p[0], p[1], p[2], RT_Q_IN_SCALE, RT_Q_IN_ZP);

            row0[x * 2u] = pix;
            row0[(x * 2u) + 1u] = pix;
            row1[x * 2u] = pix;
            row1[(x * 2u) + 1u] = pix;
        }
    }
}

int main(void)
{
    const keel_fw_info_t *fw = keel_fw_info_get();
    ssd1283_t lcd = {0};
    uint32_t actual_spi_hz = 0u;
    uint32_t frame = 0u;
    uint32_t rt_ms_acc = 0u;
    uint32_t npu_ms_acc = 0u;
    uint32_t dma_ms_acc = 0u;
    uint32_t start_ms = 0u;
    int npu_on = 0;

    uint64_t base_addrs[3] = {
        (uint64_t)(uintptr_t)g_rt_npu_weights,
        (uint64_t)(uintptr_t)g_npu_scratch,
        (uint64_t)(uintptr_t)g_npu_scratch,
    };
    static const size_t base_sizes[3] = {
        RT_NPU_WEIGHTS_SIZE,
        RT_NPU_SCRATCH_SIZE,
        RT_NPU_SCRATCH_SIZE,
    };

    KEEL_STATIC_ASSERT(RT_NPU_INPUT_OFFSET + RT_GBUF_SIZE <= RT_NPU_SCRATCH_SIZE,
                       "IFM exceeds NPU scratch");
    KEEL_STATIC_ASSERT(RT_NPU_OUTPUT_OFFSET + RT_NPU_OUT_SIZE <= RT_NPU_SCRATCH_SIZE,
                       "OFM exceeds NPU scratch");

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

    KEEL_LOG_I(APP_TAG, "=== %s (CM85 ice tree + Ethos-U55 denoise/2x) ===", BOARD_NAME);
    KEEL_LOG_I(APP_TAG, "fw=%s v%u.%u.%u clk=%u Hz", fw->target, (unsigned)fw->ver_major,
               (unsigned)fw->ver_minor, (unsigned)fw->ver_patch, (unsigned)keel_bsp_cpu_clock_hz());

    if (bsp_lcd_init(&lcd, &actual_spi_hz) != KEEL_OK)
    {
        KEEL_LOG_E(APP_TAG, "SSD1283A init failed");
        keel_bsp_fatal(KEEL_ERR_NOT_FOUND);
    }
    /* Reason: init turns the panel on with uncleared GRAM, which reads as flicker until
     * the first full flush. Paint a stable field before any NPU or trace work. */
    if (ssd1283_fill_screen(&lcd, SSD1283_RGB565(236u, 242u, 248u)) != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_IO);
    }
    if (bsp_npu_init() == KEEL_OK)
    {
        npu_on = 1;
    }
    else
    {
        KEEL_LOG_E(APP_TAG, "Ethos-U55 init failed, showing raw trace");
    }
    KEEL_LOG_I(APP_TAG, "Pipeline ready: SPI_B1=%u Hz, npu=%d (weights=%u B, scratch=%u B)",
               (unsigned)actual_spi_hz, npu_on, (unsigned)RT_NPU_WEIGHTS_SIZE,
               (unsigned)RT_NPU_SCRATCH_SIZE);

    start_ms = keel_tick_ms();
    for (;;)
    {
        uint32_t t0 = keel_tick_ms();
        float time_s = (float)(t0 - start_ms) * 0.001f;

        /* Stage 1: CM85 65x65 1-spp trace of the spinning tree on ice. */
        rt_scene_render_1spp(g_gbuf, time_s, frame);
        rt_ms_acc += keel_tick_ms() - t0;

        /* Stage 2: Ethos-U55 denoise + 2x. A fault used to reset-loop the panel. */
        t0 = keel_tick_ms();
        if (npu_on != 0)
        {
            keel_err_t npu_err = KEEL_OK;

            memcpy(g_npu_scratch + RT_NPU_INPUT_OFFSET, g_gbuf, RT_GBUF_SIZE);
            npu_err = bsp_npu_invoke(g_rt_npu_cms, RT_NPU_CMS_SIZE, base_addrs, base_sizes,
                                     KEEL_ARRAY_SIZE(base_addrs));
            if (npu_err != KEEL_OK)
            {
                KEEL_LOG_E(APP_TAG, "Ethos-U55 invoke failed (%d) at frame=%u, raw trace",
                           (int)npu_err, (unsigned)frame);
                npu_on = 0;
                app_fallback_gbuf_to_fb(g_gbuf, g_fb);
            }
            else
            {
                memcpy(g_npu_out, g_npu_scratch + RT_NPU_OUTPUT_OFFSET, RT_NPU_OUT_SIZE);
                app_unpack_npu_to_fb(g_npu_out, g_fb);
            }
        }
        else
        {
            app_fallback_gbuf_to_fb(g_gbuf, g_fb);
        }
        npu_ms_acc += keel_tick_ms() - t0;

        /* Stage 3: DMAC0 + SPI_B1 @ 20.83 MHz -> 130x130 SSD1283A */
        t0 = keel_tick_ms();
        if (ssd1283_flush(&lcd, g_fb) != KEEL_OK)
        {
            keel_bsp_fatal(KEEL_ERR_BUSY);
        }
        dma_ms_acc += keel_tick_ms() - t0;
        frame++;

        if ((frame % APP_FPS_LOG_INTERVAL) == 0u)
        {
            uint32_t total_ms = rt_ms_acc + npu_ms_acc + dma_ms_acc;
            uint32_t fps = (total_ms > 0u) ? ((APP_FPS_LOG_INTERVAL * 1000u) / total_ms) : 0u;
            uint32_t phase = (frame / APP_FPS_LOG_INTERVAL) % 3u;

            bsp_led_set(phase == 0u, phase == 1u, phase == 2u);
            KEEL_LOG_I(APP_TAG, "frame=%u rt=%u ms npu=%u ms dma=%u ms (~%u fps)", (unsigned)frame,
                       (unsigned)(rt_ms_acc / APP_FPS_LOG_INTERVAL),
                       (unsigned)(npu_ms_acc / APP_FPS_LOG_INTERVAL),
                       (unsigned)(dma_ms_acc / APP_FPS_LOG_INTERVAL), (unsigned)fps);
            rt_ms_acc = 0u;
            npu_ms_acc = 0u;
            dma_ms_acc = 0u;
        }
    }
}
