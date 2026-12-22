# CPU0 (Cortex-M85) FreeRTOS minimal system: static tasks, UART+RTT, dual-core IPC ping/echo.
set(KEEL_TARGET_VERSION "0.1.0")
set(KEEL_TARGET_RUNTIME "freertos")
set(KEEL_TARGET_DIAG "both")
set(KEEL_TARGET_LOG_LEVEL "INFO")
set(KEEL_TARGET_STACK_LIMIT 320)
set(KEEL_TARGET_BOARD_MODULES "ipc")
set(KEEL_TARGET_DRIVERS "")
set(KEEL_TARGET_MIDDLEWARE "ipc_channel")
