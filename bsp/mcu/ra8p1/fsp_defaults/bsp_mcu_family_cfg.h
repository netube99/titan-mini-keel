#ifndef BSP_MCU_FAMILY_CFG_H_
#define BSP_MCU_FAMILY_CFG_H_

#include "bsp_clock_cfg.h"
#include "bsp_mcu_device_cfg.h"
#include "bsp_mcu_device_pn_cfg.h"
#include "bsp_mcu_info.h"
#include "bsp_override.h"
#include "r_adc_device_types.h"

/* clang-format off */
#define BSP_MCU_GROUP_RA8P1 (1)
#define BSP_MCU_GROUP_RA8_GEN2 (1)

#define CPU0 (0)
#define CPU1 (1)
#if (_RA_CORE == CPU1)
#define BSP_CFG_CPU_CORE (1)
#define BSP_CFG_SKIP_INIT (1)
#define BSP_SECONDARY_CORE_BUILD (1)
#else
#define BSP_CFG_CPU_CORE (0)
#define BSP_CFG_SKIP_INIT (0)
#define BSP_SECONDARY_CORE_BUILD (0)
#endif

#ifndef BSP_TZ_NONSECURE_BUILD
#define BSP_TZ_NONSECURE_BUILD (0)
#endif
#ifndef BSP_TZ_SECURE_BUILD
#define BSP_TZ_SECURE_BUILD (0)
#endif

#define BSP_LOCO_HZ (32768)
#define BSP_MOCO_HZ (8000000)
#define BSP_SUB_CLOCK_HZ (0)
#if BSP_CFG_HOCO_FREQUENCY == 0
#define BSP_HOCO_HZ (16000000)
#elif BSP_CFG_HOCO_FREQUENCY == 1
#define BSP_HOCO_HZ (18000000)
#elif BSP_CFG_HOCO_FREQUENCY == 2
#define BSP_HOCO_HZ (20000000)
#elif BSP_CFG_HOCO_FREQUENCY == 4
#define BSP_HOCO_HZ (32000000)
#elif BSP_CFG_HOCO_FREQUENCY == 7
#define BSP_HOCO_HZ (48000000)
#else
#error "Invalid HOCO frequency chosen (BSP_CFG_HOCO_FREQUENCY) in bsp_clock_cfg.h"
#endif

#define BSP_CFG_FLL_ENABLE (0)
#define BSP_CORTEX_VECTOR_TABLE_ENTRIES (16U)
#define BSP_VECTOR_TABLE_MAX_ENTRIES (112U)
#define BSP_CFG_INLINE_IRQ_FUNCTIONS (1)

#ifndef BSP_CLOCK_CFG_MAIN_OSC_WAIT
#define BSP_CLOCK_CFG_MAIN_OSC_WAIT (9)
#endif

#ifndef BSP_CFG_DCACHE_ENABLED
#if (BSP_CFG_CPU_CORE == 0)
#define BSP_CFG_DCACHE_ENABLED (1)
#else
#define BSP_CFG_DCACHE_ENABLED (0)
#endif
#endif

#ifndef BSP_CFG_DCACHE_FORCE_WRITETHROUGH
#if (BSP_CFG_CPU_CORE == 0)
#define BSP_CFG_DCACHE_FORCE_WRITETHROUGH (1)
#else
#define BSP_CFG_DCACHE_FORCE_WRITETHROUGH (0)
#endif
#endif

#ifndef BSP_CFG_IOPORT_VOLTAGE_MODE_VCC
#define BSP_CFG_IOPORT_VOLTAGE_MODE_VCC (0)
#endif

#ifndef BSP_CFG_IOPORT_VOLTAGE_MODE_VCC2
#define BSP_CFG_IOPORT_VOLTAGE_MODE_VCC2 (0)
#endif

#ifndef BSP_CFG_SDRAM_ENABLED
#define BSP_CFG_SDRAM_ENABLED (0)
#endif

#ifndef BSP_CFG_OSPI_B_STARTUP_ENABLED
#define BSP_CFG_OSPI_B_STARTUP_ENABLED (0)
#endif

#define BSP_PRV_IELS_ENUM(vector) (ELC_##vector)
/* clang-format on */

#endif /* BSP_MCU_FAMILY_CFG_H_ */
