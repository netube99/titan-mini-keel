# titan-mini-keel

Clean dual-core heterogeneous (AMP) firmware base for the **Titan Board Mini (Renesas RA8P1 / R7KA8P1KFLCAC: Cortex-M85 @ 1 GHz + Cortex-M33 @ 250 MHz)** built on **`keel` v0.1.0** and the official **[`sdk-bsp-ra8p1-titan-mini`](https://github.com/RT-Thread-Studio/sdk-bsp-ra8p1-titan-mini)** FSP SDK.

Governing rules: [AGENTS.md](AGENTS.md) · [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) · [bsp/README.md](bsp/README.md) · [docs/CODING_STYLE.md](docs/CODING_STYLE.md)

## Dual-Core Architecture & Memory Map SSOT (`bsp/boards/common/titan_mini_memmap.h`)

| Region | Origin | Size | Owner & Guarantees |
| :--- | :--- | :--- | :--- |
| **CPU0 Flash (CM85)** | `0x02000000` | `768 KB` | Primary firmware (`cm85_blinky` / `cm85_rtos`) + `.fw_info` |
| **CPU1 Flash (CM33)** | `0x020C0000` | `256 KB` | Secondary firmware (`cm33_worker`) + `.fw_info` |
| **CPU0 SRAM** | `0x22000000` | `1488 KB` | Bottom 8 KB `._stack` (`MSPLIM`), top 64 B `.ram_fault` (`0x22173FC0`) |
| **Shared IPC SRAM** | `0x22174000` | `128 KB` | Non-Cacheable MPU `.shared_ipc` (zeroed by CPU0 before releasing CPU1) |
| **CPU1 SRAM** | `0x22194000` | `256 KB` | Bottom 4 KB `._stack` (`MSPLIM`), top 64 B `.ram_fault` (`0x221D3FC0`) |

- **Peripheral Ownership (`bsp/boards/common/titan_mini_pins.h`)**:
  - **CPU0 (Cortex-M85)**: Clock tree (24 MHz XTAL -> 1 GHz PLL1P), WDT, `SCI1` console (`P707`/`P706`), SEGGER RTT, RGB LED (`P108`/`P109`/`P110`), CPU1 launch (`R_CPU_CTRL`).
  - **CPU1 (Cortex-M33)**: Inherits 250 MHz `CPUCLK1` (`BSP_CFG_SKIP_INIT=1`), optional `SCI2` console (`P801`/`P802`), attaches to `.shared_ipc` lock-free channel.
- **Zone A IPC (`middleware/ipc_channel.{h,c}`)**: Fixed-ABI, zero-pointer, lock-free dual-SPSC shared-memory frame channel with peer heartbeat supervision; verified on host under ASan/UBSan/TSan (`tests/product/test_ipc_channel.c`).

## Quick Start

```bash
# Build CPU0 (Cortex-M85) and CPU1 (Cortex-M33) firmware images
cmake --preset titan_mini_cm85_blinky && cmake --build --preset titan_mini_cm85_blinky
cmake --preset titan_mini_cm85_rtos   && cmake --build --preset titan_mini_cm85_rtos
cmake --preset titan_mini_cm33_worker && cmake --build --preset titan_mini_cm33_worker

# Run host unit, ASan/UBSan, TSan, and FreeRTOS POSIX tests (including product_ipc_tests)
cmake --preset host_tests_tsan && cmake --build --preset host_tests_tsan
ctest --test-dir build/host_tests_tsan --output-on-failure
```

## Automated Quality Gates

```bash
python3 tools/check.py format   # BARR-C:2018 clang-format
python3 tools/check.py arch     # #include DAG & LOC budget check
python3 tools/check.py all      # Format check + arch + parallel cross clang-tidy (host + CM85 + CM33)
python3 tools/check.py ci       # Full -Werror preset build & ctest matrix across all 7 presets
python3 tools/check.py stack    # Per-function stack usage report from .su files
```
