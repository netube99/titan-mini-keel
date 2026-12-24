#include "mcu_port.h"

#include "bsp_api.h"
#include "core/err.h"
#include "core/port.h"
#include "core/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RA8P1_SPI_CHANNEL_COUNT 2u
#define RA8P1_DMAC_CHANNEL_COUNT 8u
#define RA8P1_SPI_SPSRC_ALL_CLEAR 0xFD800000u
#define RA8P1_SPI_SPB_8BIT 7u
#define RA8P1_SPI_SPB_16BIT 15u
#define RA8P1_SPI_TXMD_TX_ONLY 1u
#define RA8P1_DMAC_MAX_CHUNK 65535u
#define RA8P1_DCACHE_LINE_SIZE 32u

/* DMTMD bit positions (RA8P1 DMAC) */
#define RA8P1_DMAC_DMTMD_DCTG_ELC 1u
#define RA8P1_DMAC_DMTMD_SZ_16BIT (1u << 8u)
#define RA8P1_DMAC_DMTMD_MD_NORMAL (0u << 14u)

/* DMAMD bit positions (RA8P1 DMAC) */
#define RA8P1_DMAC_DMAMD_DM_FIXED (0u << 6u)
#define RA8P1_DMAC_DMAMD_SM_FIXED (0u << 14u)
#define RA8P1_DMAC_DMAMD_SM_INC (2u << 14u)

/* Dedicated 32-byte-aligned scratch buffer for fixed-source DMA fills (safe for D-Cache clean). */
static uint16_t g_dma_fill_pixel KEEL_ALIGNED(RA8P1_DCACHE_LINE_SIZE);

static R_SPI_B0_Type *ra8p1_spi_reg(uint8_t channel)
{
    switch (channel)
    {
    case 0u:
        return R_SPI_B0;
    case 1u:
        return R_SPI_B1;
    default:
        return NULL;
    }
}

static R_DMAC0_Type *ra8p1_dmac_reg(uint8_t channel)
{
    switch (channel)
    {
    case 0u:
        return R_DMAC0;
    case 1u:
        return R_DMAC1;
    case 2u:
        return R_DMAC2;
    case 3u:
        return R_DMAC3;
    case 4u:
        return R_DMAC4;
    case 5u:
        return R_DMAC5;
    case 6u:
        return R_DMAC6;
    case 7u:
        return R_DMAC7;
    default:
        return NULL;
    }
}

static elc_event_t ra8p1_spi_txi_event(uint8_t channel)
{
    return (channel == 0u) ? ELC_EVENT_SPI0_TXI : ELC_EVENT_SPI1_TXI;
}

static void ra8p1_dcache_clean_range(const void *addr, size_t size_bytes)
{
    if ((size_bytes == 0u) || ((SCB->CCR & SCB_CCR_DC_Msk) == 0u))
    {
        return;
    }

    uintptr_t start = (uintptr_t)addr & ~(uintptr_t)(RA8P1_DCACHE_LINE_SIZE - 1u);
    uintptr_t end = ((uintptr_t)addr + size_bytes + (RA8P1_DCACHE_LINE_SIZE - 1u)) &
                    ~(uintptr_t)(RA8P1_DCACHE_LINE_SIZE - 1u);

    SCB_CleanDCache_by_Addr((uint32_t *)start, (int32_t)(end - start));
}

static void ra8p1_spi_set_bit_width(R_SPI_B0_Type *spi, uint32_t spb)
{
    uint32_t cmd = spi->SPCMD0;

    cmd &= ~R_SPI_B0_SPCMD0_SPB_Msk;
    cmd |= (spb << R_SPI_B0_SPCMD0_SPB_Pos);
    spi->SPCMD0 = cmd;
}

static void ra8p1_spi_calc_divider(uint32_t pclka_hz, uint32_t bitrate_hz, uint8_t *out_spbr,
                                   uint8_t *out_brdv, uint32_t *out_actual_hz)
{
    uint32_t best_spbr = 255u;
    uint32_t best_brdv = 3u;
    uint32_t best_hz = pclka_hz / (2u * 256u * 8u);

    for (uint32_t brdv = 0u; brdv <= 3u; brdv++)
    {
        uint32_t shift_mul = 2u << brdv;
        /* Ceiling division so actual SCK never exceeds requested bitrate_hz. */
        uint32_t denom = bitrate_hz * shift_mul;
        uint32_t n_plus_1 = (pclka_hz + denom - 1u) / denom;

        if (n_plus_1 < 1u)
        {
            n_plus_1 = 1u;
        }
        if (n_plus_1 <= 256u)
        {
            best_spbr = n_plus_1 - 1u;
            best_brdv = brdv;
            best_hz = pclka_hz / (shift_mul * n_plus_1);
            break;
        }
    }

    *out_spbr = (uint8_t)best_spbr;
    *out_brdv = (uint8_t)best_brdv;
    if (out_actual_hz != NULL)
    {
        *out_actual_hz = best_hz;
    }
}

keel_err_t ra8p1_spi_dma_open(const ra8p1_spi_dma_cfg_t *cfg, uint32_t bitrate_hz,
                              uint32_t *actual_bitrate_hz)
{
    R_SPI_B0_Type *spi = NULL;
    R_DMAC0_Type *dmac = NULL;
    uint32_t pclka_hz = 0u;
    uint8_t spbr = 0u;
    uint8_t brdv = 0u;
    uint32_t spcr = 0u;

    if ((cfg == NULL) || (bitrate_hz == 0u) || (cfg->spi_channel >= RA8P1_SPI_CHANNEL_COUNT) ||
        (cfg->dma_channel >= RA8P1_DMAC_CHANNEL_COUNT))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    spi = ra8p1_spi_reg(cfg->spi_channel);
    dmac = ra8p1_dmac_reg(cfg->dma_channel);
    if ((spi == NULL) || (dmac == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if ((ra8p1_pin_cfg(cfg->sck_pin, cfg->sck_pin_cfg) != KEEL_OK) ||
        (ra8p1_pin_cfg(cfg->mosi_pin, cfg->mosi_pin_cfg) != KEEL_OK))
    {
        return KEEL_ERR_FAIL;
    }

    pclka_hz = R_FSP_SystemClockHzGet(FSP_PRIV_CLOCK_PCLKA);
    if (pclka_hz == 0u)
    {
        return KEEL_ERR_FAIL;
    }
    ra8p1_spi_calc_divider(pclka_hz, bitrate_hz, &spbr, &brdv, actual_bitrate_hz);

    /* Enable SPI_B and DMAC peripheral clocks. */
    R_BSP_MODULE_START(FSP_IP_SPI, cfg->spi_channel);
    R_BSP_MODULE_START(FSP_IP_DMAC, cfg->dma_channel);
    R_DMA->DMAST = 1u;

    /* Put DMAC channel into a clean idle state. */
    R_ICU->DELSR[cfg->dma_channel] = (uint32_t)ELC_EVENT_NONE;
    dmac->DMCNT = 0u;
    dmac->DMINT = 0u;
    dmac->DMSTS = 0u;

    /* Configure SPI_B: Master, 3-wire clock sync (GPIO CS), TX-only, PCLKA sync bypass, Mode 0. */
    spi->SPCR = 0u;
    spi->SPSRC = RA8P1_SPI_SPSRC_ALL_CLEAR;
    spi->SPFCR = R_SPI_B0_SPFCR_SPFRST_Msk;

    spi->SPCR2 = 0u;
    spi->SPCR3 = ((uint32_t)spbr << R_SPI_B0_SPCR3_SPBR_Pos);
    spi->SPDCR = 0u;
    spi->SPDCR2 = 0u;
    spi->SPDECR = 0u;
    spi->SPCMD0 = ((uint32_t)brdv << R_SPI_B0_SPCMD0_BRDV_Pos) |
                  (RA8P1_SPI_SPB_8BIT << R_SPI_B0_SPCMD0_SPB_Pos);

    spcr = R_SPI_B0_SPCR_BPEN_Msk | R_SPI_B0_SPCR_SPMS_Msk |
           (RA8P1_SPI_TXMD_TX_ONLY << R_SPI_B0_SPCR_TXMD_Pos) | R_SPI_B0_SPCR_SCKASE_Msk |
           R_SPI_B0_SPCR_MSTR_Msk;

    /* Per RA8P1 hardware manual: write SPCR without MSTR first, read back, then assert MSTR. */
    spi->SPCR = spcr & ~R_SPI_B0_SPCR_MSTR_Msk;
    (void)spi->SPCR;
    spi->SPCR = spcr;

    return KEEL_OK;
}

keel_err_t ra8p1_spi_dma_write8(const ra8p1_spi_dma_cfg_t *cfg, const uint8_t *data, size_t len,
                                uint32_t timeout_ms)
{
    R_SPI_B0_Type *spi = NULL;
    uint32_t start_ms = 0u;

    if ((cfg == NULL) || ((data == NULL) && (len > 0u)))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (len == 0u)
    {
        return KEEL_OK;
    }

    spi = ra8p1_spi_reg(cfg->spi_channel);
    if (spi == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    spi->SPCR_b.SPE = 0u;
    spi->SPSRC = RA8P1_SPI_SPSRC_ALL_CLEAR;
    spi->SPFCR = R_SPI_B0_SPFCR_SPFRST_Msk;
    ra8p1_spi_set_bit_width(spi, RA8P1_SPI_SPB_8BIT);
    spi->SPCR_b.SPE = 1u;

    start_ms = keel_tick_ms();
    for (size_t i = 0u; i < len; i++)
    {
        while (spi->SPTFSR_b.TFDN == 0u)
        {
            if (keel_tick_elapsed(start_ms, timeout_ms))
            {
                spi->SPCR_b.SPE = 0u;
                return KEEL_ERR_TIMEOUT;
            }
        }
        spi->SPSRC = R_SPI_B0_SPSRC_CENDFC_Msk;
        spi->SPDR = (uint32_t)data[i];

        while ((spi->SPSR_b.CENDF == 0u) || (spi->SPSR_b.IDLNF != 0u))
        {
            if (keel_tick_elapsed(start_ms, timeout_ms))
            {
                spi->SPCR_b.SPE = 0u;
                return KEEL_ERR_TIMEOUT;
            }
        }
    }

    spi->SPCR_b.SPE = 0u;
    return KEEL_OK;
}

static keel_err_t ra8p1_spi_dma_write16_chunk(R_SPI_B0_Type *spi, R_DMAC0_Type *dmac,
                                              uint8_t spi_channel, uint8_t dma_channel,
                                              const uint16_t *src, uint16_t count,
                                              bool increment_src, uint32_t start_ms,
                                              uint32_t timeout_ms)
{
    uint16_t dmamd = RA8P1_DMAC_DMAMD_DM_FIXED |
                     (increment_src ? RA8P1_DMAC_DMAMD_SM_INC : RA8P1_DMAC_DMAMD_SM_FIXED);

    spi->SPCR &= ~(R_SPI_B0_SPCR_SPTIE_Msk | R_SPI_B0_SPCR_SPE_Msk);
    spi->SPSRC = RA8P1_SPI_SPSRC_ALL_CLEAR;
    spi->SPFCR = R_SPI_B0_SPFCR_SPFRST_Msk;
    ra8p1_spi_set_bit_width(spi, RA8P1_SPI_SPB_16BIT);

    R_ICU->DELSR[dma_channel] = (uint32_t)ELC_EVENT_NONE;
    dmac->DMCNT = 0u;
    dmac->DMSTS = 0u;
    dmac->DMSAR = (uint32_t)(uintptr_t)src;
    dmac->DMDAR = (uint32_t)(uintptr_t)&spi->SPDR;
    dmac->DMCRA = (uint32_t)count;
    dmac->DMCRB = 0u;
    dmac->DMTMD = (uint16_t)(RA8P1_DMAC_DMTMD_DCTG_ELC | RA8P1_DMAC_DMTMD_SZ_16BIT |
                             RA8P1_DMAC_DMTMD_MD_NORMAL);
    dmac->DMAMD = dmamd;
    dmac->DMINT = 0u;

    /* Arm DMAC on SPI TXI event before asserting SPE + SPTIE. */
    R_ICU->DELSR[dma_channel] = (uint32_t)ra8p1_spi_txi_event(spi_channel);
    dmac->DMCNT = 1u;
    __DSB();

    spi->SPCR |= (R_SPI_B0_SPCR_SPTIE_Msk | R_SPI_B0_SPCR_SPE_Msk);

    while ((dmac->DMCNT_b.DTE != 0u) || (dmac->DMSTS_b.ACT != 0u))
    {
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            dmac->DMCNT = 0u;
            R_ICU->DELSR[dma_channel] = (uint32_t)ELC_EVENT_NONE;
            spi->SPCR &= ~(R_SPI_B0_SPCR_SPTIE_Msk | R_SPI_B0_SPCR_SPE_Msk);
            return KEEL_ERR_TIMEOUT;
        }
    }

    spi->SPCR_b.SPTIE = 0u;
    R_ICU->DELSR[dma_channel] = (uint32_t)ELC_EVENT_NONE;

    while ((spi->SPTFSR_b.TFDN < 4u) || (spi->SPSR_b.CENDF == 0u) || (spi->SPSR_b.IDLNF != 0u))
    {
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            spi->SPCR_b.SPE = 0u;
            return KEEL_ERR_TIMEOUT;
        }
    }

    spi->SPCR_b.SPE = 0u;
    return KEEL_OK;
}

keel_err_t ra8p1_spi_dma_write16(const ra8p1_spi_dma_cfg_t *cfg, const uint16_t *data, size_t count,
                                 bool increment_src, uint32_t timeout_ms)
{
    R_SPI_B0_Type *spi = NULL;
    R_DMAC0_Type *dmac = NULL;
    const uint16_t *src = data;
    uint32_t start_ms = 0u;
    size_t remaining = count;

    if ((cfg == NULL) || ((data == NULL) && (count > 0u)))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (count == 0u)
    {
        return KEEL_OK;
    }

    spi = ra8p1_spi_reg(cfg->spi_channel);
    dmac = ra8p1_dmac_reg(cfg->dma_channel);
    if ((spi == NULL) || (dmac == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (increment_src)
    {
        ra8p1_dcache_clean_range(src, count * sizeof(uint16_t));
    }
    else
    {
        g_dma_fill_pixel = data[0];
        ra8p1_dcache_clean_range(&g_dma_fill_pixel, sizeof(g_dma_fill_pixel));
        src = &g_dma_fill_pixel;
    }

    start_ms = keel_tick_ms();
    while (remaining > 0u)
    {
        uint16_t chunk = (remaining > RA8P1_DMAC_MAX_CHUNK) ? (uint16_t)RA8P1_DMAC_MAX_CHUNK
                                                            : (uint16_t)remaining;
        keel_err_t err =
            ra8p1_spi_dma_write16_chunk(spi, dmac, cfg->spi_channel, cfg->dma_channel, src, chunk,
                                        increment_src, start_ms, timeout_ms);

        if (err != KEEL_OK)
        {
            return err;
        }
        remaining -= chunk;
        if (increment_src)
        {
            src += chunk;
        }
    }

    return KEEL_OK;
}
