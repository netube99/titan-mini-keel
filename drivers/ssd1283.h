#ifndef DRIVERS_SSD1283_H
#define DRIVERS_SSD1283_H

#include "core/err.h"
#include "core/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define SSD1283_WIDTH 130u
#define SSD1283_HEIGHT 130u
#define SSD1283_PIXEL_COUNT ((size_t)SSD1283_WIDTH * (size_t)SSD1283_HEIGHT)

/* Pack 8-bit R/G/B into native 16-bit RGB565 (transmitted MSB-first by 16-bit SPI DMA). */
#define SSD1283_RGB565(r, g, b)                                                         \
    ((uint16_t)(((((uint32_t)(r)) & 0xF8u) << 8u) | ((((uint32_t)(g)) & 0xFCu) << 3u) | \
                ((((uint32_t)(b)) & 0xF8u) >> 3u)))

#define SSD1283_COLOR_BLACK 0x0000u
#define SSD1283_COLOR_WHITE 0xFFFFu
#define SSD1283_COLOR_RED 0xF800u
#define SSD1283_COLOR_GREEN 0x07E0u
#define SSD1283_COLOR_BLUE 0x001Fu
#define SSD1283_COLOR_YELLOW 0xFFE0u
#define SSD1283_COLOR_CYAN 0x07FFu
#define SSD1283_COLOR_MAGENTA 0xF81Fu

/**
 * @brief Transport callbacks injected by BSP (or host test stub) into the SSD1283A driver.
 */
typedef struct
{
    void (*set_cs)(void *ctx, bool active);
    void (*set_dc)(void *ctx, bool is_data);
    void (*set_rst)(void *ctx, bool active);
    void (*set_bl)(void *ctx, bool on);
    keel_err_t (*write_bytes)(void *ctx, const uint8_t *data, size_t len, uint32_t timeout_ms);
    keel_err_t (*write_u16_dma)(void *ctx, const uint16_t *pixels, size_t count, bool increment_src,
                                uint32_t timeout_ms);
} ssd1283_ops_t;

typedef struct
{
    const ssd1283_ops_t *ops;
    void *ctx;
    uint32_t timeout_ms;
    bool initialized;
} ssd1283_t;

/** @brief Reset and initialize the 130x130 SSD1283A controller over 4-wire SPI. */
KEEL_NODISCARD keel_err_t ssd1283_init(ssd1283_t *dev, const ssd1283_ops_t *ops, void *ctx,
                                       uint32_t timeout_ms);

/** @brief Control display backlight (no-op if ops->set_bl is NULL). */
void ssd1283_backlight(const ssd1283_t *dev, bool on);

/** @brief Configure active GRAM address window [x0..x1] x [y0..y1] (inclusive). */
KEEL_NODISCARD keel_err_t ssd1283_set_window(const ssd1283_t *dev, uint16_t x0, uint16_t y0,
                                             uint16_t x1, uint16_t y1);

/** @brief Fill rectangle [x0, x0+w) x [y0, y0+h) with a solid RGB565 color via fixed-src DMA. */
KEEL_NODISCARD keel_err_t ssd1283_fill_rect(const ssd1283_t *dev, uint16_t x0, uint16_t y0,
                                            uint16_t w, uint16_t h, uint16_t rgb565);

/** @brief Fill entire 130x130 screen with a solid RGB565 color via fixed-src DMA. */
KEEL_NODISCARD keel_err_t ssd1283_fill_screen(const ssd1283_t *dev, uint16_t rgb565);

/** @brief Blit an RGB565 pixel rectangle [x0, x0+w) x [y0, y0+h) via incrementing-src DMA. */
KEEL_NODISCARD keel_err_t ssd1283_blit(const ssd1283_t *dev, uint16_t x0, uint16_t y0, uint16_t w,
                                       uint16_t h, const uint16_t *pixels);

/** @brief Flush a full 130x130 RGB565 framebuffer (16,900 pixels) via DMA. */
KEEL_NODISCARD keel_err_t ssd1283_flush(const ssd1283_t *dev, const uint16_t *framebuffer);

#ifdef __cplusplus
}
#endif

#endif /* DRIVERS_SSD1283_H */
