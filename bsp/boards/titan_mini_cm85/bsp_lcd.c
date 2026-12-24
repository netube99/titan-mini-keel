#include "bsp/boards/common/titan_mini_pins.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp_api.h"
#include "core/err.h"
#include "core/types.h"
#include "drivers/ssd1283.h"
#include "mcu_port.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* 20.83 MHz from 125 MHz PCLKA (/6): ~13 ms per 130x130 RGB565 frame (~75 FPS). */
#define BSP_LCD_SPI_BITRATE_HZ 20833333u
#define BSP_LCD_IO_TIMEOUT_MS 200u

static const ra8p1_spi_dma_cfg_t g_lcd_spi_cfg = {
    .spi_channel = TITAN_LCD_SPI_CH,
    .dma_channel = TITAN_LCD_DMA_CH,
    .sck_pin = TITAN_LCD_SCK_PIN,
    .mosi_pin = TITAN_LCD_MOSI_PIN,
    .sck_pin_cfg = TITAN_LCD_SPI_PIN_CFG,
    .mosi_pin_cfg = TITAN_LCD_SPI_PIN_CFG,
};

static void bsp_lcd_set_cs(void *ctx, bool active)
{
    KEEL_UNUSED(ctx);
    (void)ra8p1_pin_write(TITAN_LCD_CS_PIN, active ? BSP_IO_LEVEL_LOW : BSP_IO_LEVEL_HIGH);
}

static void bsp_lcd_set_dc(void *ctx, bool is_data)
{
    KEEL_UNUSED(ctx);
    (void)ra8p1_pin_write(TITAN_LCD_DC_PIN, is_data ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW);
}

static void bsp_lcd_set_rst(void *ctx, bool active)
{
    KEEL_UNUSED(ctx);
    (void)ra8p1_pin_write(TITAN_LCD_RST_PIN, active ? BSP_IO_LEVEL_LOW : BSP_IO_LEVEL_HIGH);
}

static void bsp_lcd_set_bl(void *ctx, bool on)
{
    KEEL_UNUSED(ctx);
    (void)ra8p1_pin_write(TITAN_LCD_BL_PIN, on ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW);
}

static keel_err_t bsp_lcd_write_bytes(void *ctx, const uint8_t *data, size_t len,
                                      uint32_t timeout_ms)
{
    const ra8p1_spi_dma_cfg_t *spi_cfg = (const ra8p1_spi_dma_cfg_t *)ctx;

    return ra8p1_spi_dma_write8(spi_cfg, data, len, timeout_ms);
}

static keel_err_t bsp_lcd_write_u16_dma(void *ctx, const uint16_t *pixels, size_t count,
                                        bool increment_src, uint32_t timeout_ms)
{
    const ra8p1_spi_dma_cfg_t *spi_cfg = (const ra8p1_spi_dma_cfg_t *)ctx;

    return ra8p1_spi_dma_write16(spi_cfg, pixels, count, increment_src, timeout_ms);
}

static const ssd1283_ops_t g_lcd_ops = {
    .set_cs = bsp_lcd_set_cs,
    .set_dc = bsp_lcd_set_dc,
    .set_rst = bsp_lcd_set_rst,
    .set_bl = bsp_lcd_set_bl,
    .write_bytes = bsp_lcd_write_bytes,
    .write_u16_dma = bsp_lcd_write_u16_dma,
};

keel_err_t bsp_lcd_init(ssd1283_t *dev, uint32_t *actual_spi_hz)
{
    keel_err_t err = KEEL_OK;

    if (dev == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if ((ra8p1_pin_cfg(TITAN_LCD_CS_PIN, TITAN_LCD_GPIO_OUT_HIGH_CFG) != KEEL_OK) ||
        (ra8p1_pin_cfg(TITAN_LCD_DC_PIN, TITAN_LCD_GPIO_OUT_HIGH_CFG) != KEEL_OK) ||
        (ra8p1_pin_cfg(TITAN_LCD_RST_PIN, TITAN_LCD_GPIO_OUT_HIGH_CFG) != KEEL_OK) ||
        (ra8p1_pin_cfg(TITAN_LCD_BL_PIN, TITAN_LCD_GPIO_OUT_LOW_CFG) != KEEL_OK))
    {
        return KEEL_ERR_FAIL;
    }

    err = ra8p1_spi_dma_open(&g_lcd_spi_cfg, BSP_LCD_SPI_BITRATE_HZ, actual_spi_hz);
    if (err != KEEL_OK)
    {
        return err;
    }

    /* Reason: ops ctx pointer is passed through to bsp_lcd_write_* as const ra8p1_spi_dma_cfg_t *. */
    return ssd1283_init(dev, &g_lcd_ops, (void *)(uintptr_t)&g_lcd_spi_cfg, BSP_LCD_IO_TIMEOUT_MS);
}
