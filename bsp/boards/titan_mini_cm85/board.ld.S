#include "board_memmap.h"

ENTRY(Reset_Handler)

MEMORY
{
  FLASH      (rx)  : ORIGIN = BOARD_FLASH_ORIGIN,      LENGTH = BOARD_FLASH_SIZE
  RAM        (xrw) : ORIGIN = BOARD_RAM_PHYS_ORIGIN,   LENGTH = BOARD_RAM_SIZE
  RAM_FAULT  (rw)  : ORIGIN = BOARD_RAM_FAULT_ORIGIN,  LENGTH = BOARD_RAM_FAULT_SIZE
  SHARED_IPC (rw)  : ORIGIN = BOARD_SHARED_IPC_ORIGIN, LENGTH = BOARD_SHARED_IPC_SIZE
}

#define KEEL_LD_EXTRA_SECTIONS_INC "extra_sections.ld.inc"
#include "bsp/mcu/common/cortex_m_sections.ld.inc"
