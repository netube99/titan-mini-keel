/* Alias FSP system.c stack-limit symbol to keel's bottom-of-RAM ._stack start. */
PROVIDE(g_main_stack = _sstack);

/* FSP early-init RAM variables (e.g. g_clock_freq) kept out of .data Flash LMA. */
.ram_noinit (NOLOAD) :
{
  . = ALIGN(4);
  *(.ram_noinit)
  *(.ram_noinit*)
  . = ALIGN(4);
} >RAM :NONE

/* Shared dual-core IPC region (NOLOAD: owned and zeroed by CPU0 before releasing CPU1). */
.shared_ipc (NOLOAD) :
{
  . = ALIGN(32);
  _sshared_ipc = .;
  KEEP(*(.shared_ipc))
  KEEP(*(.shared_ipc*))
  . = ALIGN(32);
  _eshared_ipc = .;
} >SHARED_IPC :NONE
