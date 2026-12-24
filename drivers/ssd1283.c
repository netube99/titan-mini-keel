#include "drivers/ssd1283.h"

#include "core/err.h"
#include "core/port.h"
#include "core/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* SSD1283A internal GRAM is 132x132; 130x130 glass starts at (+2, +2) in rotation 0. */
#define SSD1283_X_OFFSET 2u
#define SSD1283_Y_OFFSET 2u

#define SSD1283_REG_RAM_ADDR_SET 0x21u
#define SSD1283_REG_GRAM_WRITE 0x22u
#define SSD1283_REG_H_WINDOW 0x44u
#define SSD1283_REG_V_WINDOW 0x45u

typedef struct
{
    uint8_t reg;
    uint16_t val;
    uint16_t delay_ms;
} ssd1283_init_step_t;

/* Standard 1.6" 130x130 SSD1283A 65K RGB565 initialization sequence. */
static const ssd1283_init_step_t g_ssd1283_init_seq[] = {
    {0x10u, 0x2F8Eu, 0u},   /* Power Control 1 */
    {0x11u, 0x000Cu, 0u},   /* Power Control 2 */
    {0x07u, 0x0021u, 0u},   /* Display Control */
    {0x28u, 0x0006u, 0u},   /* VCOM OTP */
    {0x28u, 0x0005u, 0u},   /* VCOM OTP */
    {0x27u, 0x057Fu, 0u},   /* VCOM OTP */
    {0x29u, 0x89A1u, 0u},   /* VCOM OTP */
    {0x00u, 0x0001u, 100u}, /* Oscillation Start */
    {0x29u, 0x80B0u, 30u},  /* VCOM OTP */
    {0x29u, 0xFFFEu, 0u},   /* VCOM OTP */
    {0x07u, 0x0023u, 30u},  /* Display Control */
    {0x07u, 0x0033u, 0u},   /* Display ON */
    {0x01u, 0x2183u, 0u},   /* Driver Output Control (130x130, BGR=1) */
    {0x03u, 0x6830u, 0u},   /* Entry Mode: 65K RGB565, H/V increment */
    {0x2Fu, 0xFFFFu, 0u},   /* Further Bias Current */
    {0x2Cu, 0x8000u, 0u},   /* Oscillator Frequency */
    {0x27u, 0x0570u, 0u},   /* VCOM OTP */
    {0x02u, 0x0300u, 0u},   /* LCD Driving Waveform Control */
    {0x0Bu, 0x580Cu, 0u},   /* Frame Cycle Control */
    {0x12u, 0x0609u, 0u},   /* Power Control 3 */
    {0x13u, 0x3100u, 0u},   /* Power Control 4 */
};

static keel_err_t ssd1283_write_reg(const ssd1283_t *dev, uint8_t reg, uint16_t val)
{
    uint8_t param[2] = {(uint8_t)(val >> 8u), (uint8_t)(val & 0xFFu)};
    keel_err_t err = KEEL_OK;

    dev->ops->set_cs(dev->ctx, true);
    dev->ops->set_dc(dev->ctx, false);
    err = dev->ops->write_bytes(dev->ctx, &reg, 1u, dev->timeout_ms);
    if (err == KEEL_OK)
    {
        dev->ops->set_dc(dev->ctx, true);
        err = dev->ops->write_bytes(dev->ctx, param, sizeof(param), dev->timeout_ms);
    }
    dev->ops->set_cs(dev->ctx, false);
    return err;
}

static keel_err_t ssd1283_stream_pixels(const ssd1283_t *dev, const uint16_t *pixels, size_t count,
                                        bool increment_src)
{
    uint8_t gram_cmd = SSD1283_REG_GRAM_WRITE;
    keel_err_t err = KEEL_OK;

    dev->ops->set_cs(dev->ctx, true);
    dev->ops->set_dc(dev->ctx, false);
    err = dev->ops->write_bytes(dev->ctx, &gram_cmd, 1u, dev->timeout_ms);
    if (err == KEEL_OK)
    {
        dev->ops->set_dc(dev->ctx, true);
        err = dev->ops->write_u16_dma(dev->ctx, pixels, count, increment_src, dev->timeout_ms);
    }
    dev->ops->set_cs(dev->ctx, false);
    return err;
}

keel_err_t ssd1283_init(ssd1283_t *dev, const ssd1283_ops_t *ops, void *ctx, uint32_t timeout_ms)
{
    if ((dev == NULL) || (ops == NULL) || (ops->set_cs == NULL) || (ops->set_dc == NULL) ||
        (ops->set_rst == NULL) || (ops->write_bytes == NULL) || (ops->write_u16_dma == NULL) ||
        (timeout_ms == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    dev->ops = ops;
    dev->ctx = ctx;
    dev->timeout_ms = timeout_ms;
    dev->initialized = false;

    /* Hardware reset pulse. */
    ops->set_cs(ctx, false);
    ops->set_rst(ctx, true);
    keel_delay_ms(20u);
    ops->set_rst(ctx, false);
    keel_delay_ms(50u);

    for (size_t i = 0u; i < KEEL_ARRAY_SIZE(g_ssd1283_init_seq); i++)
    {
        keel_err_t err =
            ssd1283_write_reg(dev, g_ssd1283_init_seq[i].reg, g_ssd1283_init_seq[i].val);

        if (err != KEEL_OK)
        {
            return err;
        }
        if (g_ssd1283_init_seq[i].delay_ms > 0u)
        {
            keel_delay_ms(g_ssd1283_init_seq[i].delay_ms);
        }
    }

    dev->initialized = true;
    ssd1283_backlight(dev, true);
    return KEEL_OK;
}

void ssd1283_backlight(const ssd1283_t *dev, bool on)
{
    if ((dev != NULL) && (dev->ops != NULL) && (dev->ops->set_bl != NULL))
    {
        dev->ops->set_bl(dev->ctx, on);
    }
}

keel_err_t ssd1283_set_window(const ssd1283_t *dev, uint16_t x0, uint16_t y0, uint16_t x1,
                              uint16_t y1)
{
    uint16_t hx = 0u;
    uint16_t vy = 0u;
    uint16_t start = 0u;
    keel_err_t err = KEEL_OK;

    if ((dev == NULL) || !dev->initialized)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if ((x0 > x1) || (y0 > y1) || (x1 >= SSD1283_WIDTH) || (y1 >= SSD1283_HEIGHT))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    hx = (uint16_t)((((uint32_t)x1 + SSD1283_X_OFFSET) << 8u) | ((uint32_t)x0 + SSD1283_X_OFFSET));
    vy = (uint16_t)((((uint32_t)y1 + SSD1283_Y_OFFSET) << 8u) | ((uint32_t)y0 + SSD1283_Y_OFFSET));
    start =
        (uint16_t)((((uint32_t)y0 + SSD1283_Y_OFFSET) << 8u) | ((uint32_t)x0 + SSD1283_X_OFFSET));

    err = ssd1283_write_reg(dev, SSD1283_REG_H_WINDOW, hx);
    if (err != KEEL_OK)
    {
        return err;
    }
    err = ssd1283_write_reg(dev, SSD1283_REG_V_WINDOW, vy);
    if (err != KEEL_OK)
    {
        return err;
    }
    return ssd1283_write_reg(dev, SSD1283_REG_RAM_ADDR_SET, start);
}

keel_err_t ssd1283_fill_rect(const ssd1283_t *dev, uint16_t x0, uint16_t y0, uint16_t w, uint16_t h,
                             uint16_t rgb565)
{
    keel_err_t err = KEEL_OK;
    size_t count = 0u;

    if ((dev == NULL) || !dev->initialized || (w == 0u) || (h == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (((uint32_t)x0 + (uint32_t)w > SSD1283_WIDTH) ||
        ((uint32_t)y0 + (uint32_t)h > SSD1283_HEIGHT))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    err = ssd1283_set_window(dev, x0, y0, (uint16_t)(x0 + w - 1u), (uint16_t)(y0 + h - 1u));
    if (err != KEEL_OK)
    {
        return err;
    }

    count = (size_t)w * (size_t)h;
    return ssd1283_stream_pixels(dev, &rgb565, count, false);
}

keel_err_t ssd1283_fill_screen(const ssd1283_t *dev, uint16_t rgb565)
{
    return ssd1283_fill_rect(dev, 0u, 0u, SSD1283_WIDTH, SSD1283_HEIGHT, rgb565);
}

keel_err_t ssd1283_blit(const ssd1283_t *dev, uint16_t x0, uint16_t y0, uint16_t w, uint16_t h,
                        const uint16_t *pixels)
{
    keel_err_t err = KEEL_OK;
    size_t count = 0u;

    if ((dev == NULL) || !dev->initialized || (pixels == NULL) || (w == 0u) || (h == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (((uint32_t)x0 + (uint32_t)w > SSD1283_WIDTH) ||
        ((uint32_t)y0 + (uint32_t)h > SSD1283_HEIGHT))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    err = ssd1283_set_window(dev, x0, y0, (uint16_t)(x0 + w - 1u), (uint16_t)(y0 + h - 1u));
    if (err != KEEL_OK)
    {
        return err;
    }

    count = (size_t)w * (size_t)h;
    return ssd1283_stream_pixels(dev, pixels, count, true);
}

keel_err_t ssd1283_flush(const ssd1283_t *dev, const uint16_t *framebuffer)
{
    return ssd1283_blit(dev, 0u, 0u, SSD1283_WIDTH, SSD1283_HEIGHT, framebuffer);
}
