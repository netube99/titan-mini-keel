#include "core/err.h"
#include "drivers/ssd1283.h"
#include "tests/keel/test_harness.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct
{
    bool cs_active;
    bool dc_data;
    bool rst_seen_low;
    bool rst_active;
    bool bl_on;
    uint32_t reg_write_count;
    uint8_t last_cmd;
    uint16_t reg_44;
    uint16_t reg_45;
    uint16_t reg_21;
    size_t last_dma_count;
    bool last_dma_inc;
    uint16_t last_dma_first_pixel;
    keel_err_t inject_err;
} stub_lcd_bus_t;

static void stub_set_cs(void *ctx, bool active)
{
    stub_lcd_bus_t *bus = (stub_lcd_bus_t *)ctx;
    bus->cs_active = active;
}

static void stub_set_dc(void *ctx, bool is_data)
{
    stub_lcd_bus_t *bus = (stub_lcd_bus_t *)ctx;
    bus->dc_data = is_data;
}

static void stub_set_rst(void *ctx, bool active)
{
    stub_lcd_bus_t *bus = (stub_lcd_bus_t *)ctx;
    bus->rst_active = active;
    if (active)
    {
        bus->rst_seen_low = true;
    }
}

static void stub_set_bl(void *ctx, bool on)
{
    stub_lcd_bus_t *bus = (stub_lcd_bus_t *)ctx;
    bus->bl_on = on;
}

static keel_err_t stub_write_bytes(void *ctx, const uint8_t *data, size_t len, uint32_t timeout_ms)
{
    stub_lcd_bus_t *bus = (stub_lcd_bus_t *)ctx;

    (void)timeout_ms;
    TEST_ASSERT(bus->cs_active);
    if (bus->inject_err != KEEL_OK)
    {
        return bus->inject_err;
    }

    if (!bus->dc_data)
    {
        TEST_ASSERT(len == 1u);
        bus->last_cmd = data[0];
    }
    else if (len == 2u)
    {
        uint16_t val = (uint16_t)(((uint32_t)data[0] << 8u) | (uint32_t)data[1]);

        bus->reg_write_count++;
        if (bus->last_cmd == 0x44u)
        {
            bus->reg_44 = val;
        }
        else if (bus->last_cmd == 0x45u)
        {
            bus->reg_45 = val;
        }
        else if (bus->last_cmd == 0x21u)
        {
            bus->reg_21 = val;
        }
    }
    return KEEL_OK;
}

static keel_err_t stub_write_u16_dma(void *ctx, const uint16_t *pixels, size_t count,
                                     bool increment_src, uint32_t timeout_ms)
{
    stub_lcd_bus_t *bus = (stub_lcd_bus_t *)ctx;

    (void)timeout_ms;
    TEST_ASSERT(bus->cs_active);
    TEST_ASSERT(bus->dc_data);
    TEST_ASSERT(bus->last_cmd == 0x22u);
    if (bus->inject_err != KEEL_OK)
    {
        return bus->inject_err;
    }

    bus->last_dma_count = count;
    bus->last_dma_inc = increment_src;
    bus->last_dma_first_pixel = pixels[0];
    return KEEL_OK;
}

static const ssd1283_ops_t g_stub_ops = {
    .set_cs = stub_set_cs,
    .set_dc = stub_set_dc,
    .set_rst = stub_set_rst,
    .set_bl = stub_set_bl,
    .write_bytes = stub_write_bytes,
    .write_u16_dma = stub_write_u16_dma,
};

static void test_init_and_fill(void)
{
    stub_lcd_bus_t bus = {0};
    ssd1283_t dev = {0};
    uint16_t patch[4] = {0x1234u, 0x5678u, 0x9ABCu, 0xDEF0u};

    TEST_ASSERT(ssd1283_init(NULL, &g_stub_ops, &bus, 100u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(ssd1283_init(&dev, &g_stub_ops, &bus, 0u) == KEEL_ERR_INVALID_ARG);

    TEST_ASSERT(ssd1283_init(&dev, &g_stub_ops, &bus, 100u) == KEEL_OK);
    TEST_ASSERT(bus.rst_seen_low);
    TEST_ASSERT(!bus.rst_active);
    TEST_ASSERT(!bus.cs_active);
    TEST_ASSERT(bus.bl_on);
    TEST_ASSERT(bus.reg_write_count == 21u);

    /* Full screen solid fill uses fixed-source DMA and +2/+2 GRAM offsets. */
    TEST_ASSERT(ssd1283_fill_screen(&dev, SSD1283_COLOR_RED) == KEEL_OK);
    TEST_ASSERT(bus.reg_44 == 0x8302u); /* x1=129+2=0x83, x0=0+2=0x02 */
    TEST_ASSERT(bus.reg_45 == 0x8302u); /* y1=129+2=0x83, y0=0+2=0x02 */
    TEST_ASSERT(bus.reg_21 == 0x0202u); /* y0+2, x0+2 */
    TEST_ASSERT(bus.last_dma_count == SSD1283_PIXEL_COUNT);
    TEST_ASSERT(!bus.last_dma_inc);
    TEST_ASSERT(bus.last_dma_first_pixel == SSD1283_COLOR_RED);
    TEST_ASSERT(!bus.cs_active);

    /* 2x2 blit uses incrementing-source DMA. */
    TEST_ASSERT(ssd1283_blit(&dev, 10u, 20u, 2u, 2u, patch) == KEEL_OK);
    TEST_ASSERT(bus.reg_44 == 0x0D0Cu); /* x1=11+2=13(0x0D), x0=10+2=12(0x0C) */
    TEST_ASSERT(bus.reg_45 == 0x1716u); /* y1=21+2=23(0x17), y0=20+2=22(0x16) */
    TEST_ASSERT(bus.reg_21 == 0x160Cu); /* y0+2=22, x0+2=12 */
    TEST_ASSERT(bus.last_dma_count == 4u);
    TEST_ASSERT(bus.last_dma_inc);
    TEST_ASSERT(bus.last_dma_first_pixel == 0x1234u);

    /* Out-of-bounds checks. */
    TEST_ASSERT(ssd1283_fill_rect(&dev, 129u, 0u, 2u, 1u, 0u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(ssd1283_blit(&dev, 0u, 129u, 1u, 2u, patch) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(ssd1283_blit(&dev, 0u, 0u, 1u, 1u, NULL) == KEEL_ERR_INVALID_ARG);

    /* Transport timeout propagation leaves CS deasserted. */
    bus.inject_err = KEEL_ERR_TIMEOUT;
    TEST_ASSERT(ssd1283_fill_screen(&dev, SSD1283_COLOR_BLUE) == KEEL_ERR_TIMEOUT);
    TEST_ASSERT(!bus.cs_active);
}

int main(void)
{
    test_init_and_fill();
    return 0;
}
