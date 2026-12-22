#ifndef BSP_MCU_OFS_CFG_H_
#define BSP_MCU_OFS_CFG_H_

/* Register-start mode default (WDT/IWDT stopped after reset); section omitted via
 * BSP_BOOTLOADED_APPLICATION=1, but r_wdt.c inspects this macro at compile time. */
#ifndef BSP_CFG_OPTION_SETTING_OFS0
#define BSP_CFG_OPTION_SETTING_OFS0 (0xFFFFFFFFU)
#endif

#endif /* BSP_MCU_OFS_CFG_H_ */
