/* Renesas FSP early-init / noinit variables (SystemCoreClock, etc.) in RAM. */
.ram_noinit (NOLOAD) :
{
  . = ALIGN(4);
  *(.ram_noinit)
  *(.ram_noinit*)
  . = ALIGN(4);
} >RAM :NONE

/* Non-Cacheable dual-core shared IPC SRAM (identical address on CPU0 and CPU1). */
.shared_ipc (NOLOAD) :
{
  . = ALIGN(32);
  _sshared_ipc = .;
  KEEP(*(.shared_ipc))
  KEEP(*(.shared_ipc*))
  . = ORIGIN(SHARED_IPC) + LENGTH(SHARED_IPC);
  _eshared_ipc = .;
} >SHARED_IPC :NONE

/* Aliases required by Renesas FSP SystemInit() (MSPLIM and Non-Cacheable MPU regions). */
PROVIDE(g_main_stack = _sstack);
_sram_fault_end = ORIGIN(RAM_FAULT) + LENGTH(RAM_FAULT);

ASSERT((ADDR(.shared_ipc) & 31) == 0, ".shared_ipc must be 32-byte aligned for Armv8-M MPU")
