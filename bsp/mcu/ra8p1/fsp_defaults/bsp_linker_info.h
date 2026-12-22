#ifndef BSP_LINKER_H
#define BSP_LINKER_H

#include <stdint.h>

/* clang-format off */
typedef enum e_bsp_init_mem
{
    INIT_MEM_ZERO,
    INIT_MEM_FLASH,
    INIT_MEM_DATA_FLASH,
    INIT_MEM_RAM,
    INIT_MEM_DTCM,
    INIT_MEM_ITCM,
    INIT_MEM_CTCM,
    INIT_MEM_STCM,
    INIT_MEM_OSPI0_CS0,
    INIT_MEM_OSPI0_CS1,
    INIT_MEM_OSPI1_CS0,
    INIT_MEM_OSPI1_CS1,
    INIT_MEM_QSPI_FLASH,
    INIT_MEM_SDRAM,
    INIT_MEM_SIP_FLASH,
} bsp_init_mem_t;

typedef struct st_bsp_init_type
{
    uint32_t copy_64          : 8;
    uint32_t external         : 8;
    uint32_t source_type      : 8;
    uint32_t destination_type : 8;
} bsp_init_type_t;

typedef struct st_bsp_init_zero_info
{
    uint32_t *const p_base;
    uint32_t *const p_limit;
    bsp_init_type_t type;
} bsp_init_zero_info_t;

typedef struct st_bsp_init_copy_info
{
    uint32_t *const p_base;
    uint32_t *const p_limit;
    uint32_t *const p_load;
    bsp_init_type_t type;
} bsp_init_copy_info_t;

typedef struct st_bsp_init_nocache_info
{
    uint32_t *const p_base;
    uint32_t *const p_limit;
} bsp_mpu_nocache_info_t;

typedef struct st_bsp_init_info
{
    uint32_t zero_count;
    bsp_init_zero_info_t const *const p_zero_list;
    uint32_t copy_count;
    bsp_init_copy_info_t const *const p_copy_list;
    uint32_t nocache_count;
    bsp_mpu_nocache_info_t const *const p_nocache_list;
} bsp_init_info_t;

extern const bsp_init_info_t g_init_info;
/* clang-format on */

#endif /* BSP_LINKER_H */

/* clang-format off */
#ifdef BSP_LINKER_C
extern uint32_t _sbss[];
extern uint32_t _ebss[];
extern uint32_t _sdata[];
extern uint32_t _edata[];
extern uint32_t _sidata[];
extern uint32_t _sram_fault[];
extern uint32_t _sram_fault_end[];
#if defined(BSP_CFG_SHARED_IPC_MPU) && (BSP_CFG_SHARED_IPC_MPU == 1)
extern uint32_t _sshared_ipc[];
extern uint32_t _eshared_ipc[];
#endif

static const bsp_init_zero_info_t g_keel_zero_list[] = {
    {
        .p_base = _sbss,
        .p_limit = _ebss,
        .type = {.copy_64 = 0U, .external = 0U, .source_type = INIT_MEM_ZERO, .destination_type = INIT_MEM_RAM},
    },
};

static const bsp_init_copy_info_t g_keel_copy_list[] = {
    {
        .p_base = _sdata,
        .p_limit = _edata,
        .p_load = _sidata,
        .type = {.copy_64 = 0U, .external = 0U, .source_type = INIT_MEM_FLASH, .destination_type = INIT_MEM_RAM},
    },
};

/* Pin .ram_fault (and optional .shared_ipc) as Non-Cacheable MPU regions so crash blackbox
 * and cross-core IPC writes hit physical SRAM immediately without D-Cache staleness. */
static const bsp_mpu_nocache_info_t g_keel_nocache_list[] = {
    {
        .p_base = _sram_fault,
        .p_limit = _sram_fault_end,
    },
#if defined(BSP_CFG_SHARED_IPC_MPU) && (BSP_CFG_SHARED_IPC_MPU == 1)
    {
        .p_base = _sshared_ipc,
        .p_limit = _eshared_ipc,
    },
#endif
};

const bsp_init_info_t g_init_info = {
    .zero_count = (uint32_t)(sizeof(g_keel_zero_list) / sizeof(g_keel_zero_list[0])),
    .p_zero_list = g_keel_zero_list,
    .copy_count = (uint32_t)(sizeof(g_keel_copy_list) / sizeof(g_keel_copy_list[0])),
    .p_copy_list = g_keel_copy_list,
    .nocache_count = (uint32_t)(sizeof(g_keel_nocache_list) / sizeof(g_keel_nocache_list[0])),
    .p_nocache_list = g_keel_nocache_list,
};
#endif /* BSP_LINKER_C */
/* clang-format on */
