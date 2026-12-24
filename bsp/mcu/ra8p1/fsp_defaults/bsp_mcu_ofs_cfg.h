#ifndef BSP_MCU_RA8P1_FSP_DEFAULTS_BSP_MCU_OFS_CFG_H
#define BSP_MCU_RA8P1_FSP_DEFAULTS_BSP_MCU_OFS_CFG_H

/* Defined for r_wdt.c register-start defaults; not emitted to Flash due to
 * BSP_BOOTLOADED_APPLICATION=1. */
#ifndef BSP_CFG_OPTION_SETTING_OFS0
#define OFS_IWDT                                                                      \
    (0xA001A001U | (1U << 1U) | (3U << 2U) | (15U << 4U) | (3U << 8U) | (3U << 10U) | \
     (1U << 12U) | (1U << 14U))
#define OFS_WDT                                                                           \
    ((1U << 17U) | (3U << 18U) | (15U << 20U) | (3U << 24U) | (3U << 26U) | (1U << 28U) | \
     (1U << 30U))
#define BSP_CFG_OPTION_SETTING_OFS0 (OFS_IWDT | OFS_WDT)
#endif

#endif /* BSP_MCU_RA8P1_FSP_DEFAULTS_BSP_MCU_OFS_CFG_H */
