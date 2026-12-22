#ifndef BSP_BOARDS_COMMON_TITAN_MINI_MEMMAP_H
#define BSP_BOARDS_COMMON_TITAN_MINI_MEMMAP_H

/* Titan Board Mini (RA8P1 R7KA8P1KFLCAC) dual-core physical memory map SSOT.
 * Shared by CPU0 (Cortex-M85) and CPU1 (Cortex-M33) for both C17 static assertions
 * and preprocessed board.ld.S linker scripts.
 */
#ifdef __LINKER__
#define KEEL_ADDR(x) x
#else
#include "core/types.h"
#define KEEL_ADDR(x) (x##U)
#endif

/* Physical on-chip Code Flash (MRAM): 1024 KB @ 0x02000000 */
#define TITAN_FLASH_ORIGIN KEEL_ADDR(0x02000000)
#define TITAN_FLASH_SIZE KEEL_ADDR(0x00100000)
#define TITAN_FLASH_PAGE_SIZE KEEL_ADDR(0x00008000) /* 32 KB erase block */
#define TITAN_VTOR_ALIGN KEEL_ADDR(0x00000400)      /* 1024 B vector table alignment */

/* Dual-core Flash partition: CPU0 = 768 KB, CPU1 = 256 KB */
#define TITAN_CM85_FLASH_ORIGIN KEEL_ADDR(0x02000000)
#define TITAN_CM85_FLASH_SIZE KEEL_ADDR(0x000C0000)
#define TITAN_CM33_FLASH_ORIGIN KEEL_ADDR(0x020C0000)
#define TITAN_CM33_FLASH_SIZE KEEL_ADDR(0x00040000)

/* Optional CPU0 firmware slots inside CPU0 Flash (BOOT 64 KB + APP 704 KB) */
#define TITAN_CM85_BOOT_ORIGIN KEEL_ADDR(0x02000000)
#define TITAN_CM85_BOOT_SIZE KEEL_ADDR(0x00010000)
#define TITAN_CM85_APP_ORIGIN KEEL_ADDR(0x02010000)
#define TITAN_CM85_APP_SIZE KEEL_ADDR(0x000B0000)

/* Physical on-chip SRAM partitions (matching official RA8P1 dual-core layout):
 *   CPU0 SRAM   : 0x22000000 .. 0x22174000 (1488 KB; top 64 B = CPU0 .ram_fault)
 *   Shared IPC  : 0x22174000 .. 0x22194000 ( 128 KB; Non-Cacheable MPU region)
 *   CPU1 SRAM   : 0x22194000 .. 0x221D4000 ( 256 KB; top 64 B = CPU1 .ram_fault)
 */
#define TITAN_CM85_RAM_ORIGIN KEEL_ADDR(0x22000000)
#define TITAN_CM85_RAM_SIZE KEEL_ADDR(0x00174000)
#define TITAN_SHARED_IPC_ORIGIN KEEL_ADDR(0x22174000)
#define TITAN_SHARED_IPC_SIZE KEEL_ADDR(0x00020000)
#define TITAN_CM33_RAM_ORIGIN KEEL_ADDR(0x22194000)
#define TITAN_CM33_RAM_SIZE KEEL_ADDR(0x00040000)

#define TITAN_FAULT_RAM_SIZE KEEL_ADDR(0x00000040) /* 64 B per-core fault blackbox */
#define TITAN_CM85_MIN_STACK KEEL_ADDR(0x00002000) /* 8 KB CPU0 main stack */
#define TITAN_CM33_MIN_STACK KEEL_ADDR(0x00001000) /* 4 KB CPU1 main stack */

#ifndef __LINKER__
/* Flash layout invariants */
KEEL_STATIC_ASSERT((TITAN_CM85_FLASH_ORIGIN % TITAN_VTOR_ALIGN) == 0u,
                   "CPU0 Flash base must be VTOR aligned");
KEEL_STATIC_ASSERT((TITAN_CM33_FLASH_ORIGIN % TITAN_VTOR_ALIGN) == 0u,
                   "CPU1 Flash base must be VTOR aligned");
KEEL_STATIC_ASSERT((TITAN_CM85_FLASH_SIZE % TITAN_FLASH_PAGE_SIZE) == 0u,
                   "CPU0 Flash size must be page aligned");
KEEL_STATIC_ASSERT((TITAN_CM33_FLASH_SIZE % TITAN_FLASH_PAGE_SIZE) == 0u,
                   "CPU1 Flash size must be page aligned");
KEEL_STATIC_ASSERT((TITAN_CM85_FLASH_ORIGIN + TITAN_CM85_FLASH_SIZE) <= TITAN_CM33_FLASH_ORIGIN,
                   "CPU0 and CPU1 Flash regions overlap");
KEEL_STATIC_ASSERT((TITAN_CM33_FLASH_ORIGIN + TITAN_CM33_FLASH_SIZE) <=
                       (TITAN_FLASH_ORIGIN + TITAN_FLASH_SIZE),
                   "CPU1 Flash exceeds physical Flash");

/* SRAM & Shared IPC non-overlap and 32 B Armv8-M MPU alignment invariants */
KEEL_STATIC_ASSERT((TITAN_CM85_RAM_ORIGIN % 32u) == 0u, "CPU0 RAM base must be 32 B aligned");
KEEL_STATIC_ASSERT((TITAN_SHARED_IPC_ORIGIN % 32u) == 0u, "Shared IPC base must be 32 B aligned");
KEEL_STATIC_ASSERT((TITAN_SHARED_IPC_SIZE % 32u) == 0u, "Shared IPC size must be 32 B aligned");
KEEL_STATIC_ASSERT((TITAN_CM33_RAM_ORIGIN % 32u) == 0u, "CPU1 RAM base must be 32 B aligned");
KEEL_STATIC_ASSERT((TITAN_CM85_RAM_ORIGIN + TITAN_CM85_RAM_SIZE) <= TITAN_SHARED_IPC_ORIGIN,
                   "CPU0 RAM and Shared IPC overlap");
KEEL_STATIC_ASSERT((TITAN_SHARED_IPC_ORIGIN + TITAN_SHARED_IPC_SIZE) <= TITAN_CM33_RAM_ORIGIN,
                   "Shared IPC and CPU1 RAM overlap");
KEEL_STATIC_ASSERT((TITAN_FAULT_RAM_SIZE % 32u) == 0u, "Fault RAM must be 32 B aligned");
KEEL_STATIC_ASSERT(TITAN_FAULT_RAM_SIZE >= 64u, "Fault RAM must hold 64 B fault record");
#endif /* __LINKER__ */

#endif /* BSP_BOARDS_COMMON_TITAN_MINI_MEMMAP_H */
