# CPU1 (Cortex-M33) baremetal minimal worker: attaches to .shared_ipc, echoes frames & heartbeat.
set(KEEL_TARGET_VERSION "0.1.0")
set(KEEL_TARGET_RUNTIME "baremetal")
set(KEEL_TARGET_DIAG "uart")
set(KEEL_TARGET_LOG_LEVEL "INFO")
set(KEEL_TARGET_STACK_LIMIT 320)
set(KEEL_TARGET_BOARD_MODULES "ipc")
set(KEEL_TARGET_DRIVERS "")
set(KEEL_TARGET_MIDDLEWARE "ipc_channel")
