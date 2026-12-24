# AGENTS.md — Engineering Constitution & Context Map (Titan Board Mini)

This repository is a downstream `keel` firmware baseline (synced from `keel` `main` `c09c8c5`) for the **Titan Board Mini (Renesas RA8P1 `R7KA8P1KFLCAC`, Dual-Core Cortex-M85 @ 1 GHz + Cortex-M33 @ 250 MHz)**: **Restrained · Practical · Disciplined (克制、务实、规范)** — preferring compiler/linker/CMake physics over runtime glue.

## 1. Dual Top Anchors (Co-Equal; Neither Overrides the Other)

Every change must satisfy **both** anchors simultaneously; never trade one off against the other or satisfy a rule mechanically at the expense of real engineering quality:

- **A. Physical & Engineering Realism**: Respect real MCU envelopes (MRAM/SRAM, stack, D-Cache coherency, dual-core ownership, fault safety) and right-way causality (`real constraints → minimal infra → targets`). Prefer **subtraction and root-cause simplification** over workarounds.
- **B. Hard Architectural Invariants**:
  1. **No Global `hal/` & Strict `#include` DAG**: Passive `drivers/` use injected `*_ops_t`; `bsp/` talks directly to Renesas FSP (`third_party/sdk-bsp-ra8p1-titan-mini` is read-only).
  2. **No RTOS Wrapper OSAL**: Never wrap tasks/queues/mutexes/semaphores; Zone A stays OS-free, Zone B calls native FreeRTOS APIs directly.
  3. **No Built-In Bootloader/OTA Protocol**: Multi-target memory maps and `.ram_fault` only; image format, signing, and handoff belong to the product or MCUboot.
  4. **Target-Owned `main(void)` & Non-Invasive Host Tests**: `targets/<t>/main.c` owns `int main(void)`; no POSIX exit hooks or ISA leaks in `core/`.
  5. **Compiler/Linker Physics Over Brittle Scripts or Fake SDK Mocks**: Enforce layout via `.ld` `ASSERT`, stack via `-Werror=stack-usage=`, zero-heap via `-Wl,--wrap`. Never parse `objdump`/`readelf`/`nm`/`.cmake` in automated gate scripts, and never mock vendor SDKs/registers.
  6. **No Dead Platform Code or Vendor GUI `generated/` Dumps**: Every `#if` or CMake branch containing executable C/ASM logic or data definitions must compile in an active preset or host test.

## 2. Product Ownership & Hardware Envelope (Titan Board Mini — RA8P1)

1. **Tier 0 (Keep Stable)**: §1B invariants, `core/`, `core/port.h`, `core/assert.h`, `bsp/keel_bsp.h`.
2. **Tier 1 (Product-Owned Infra)**: `bsp/mcu/common/` (Armv8-M `MSPLIM` + D-Cache fault/jump extensions), `bsp/rtos/freertos/`, `cmake/`, `CMakeLists.txt`, `tools/check.py`.
3. **Tier 2 (Uncapped Product Zone)**: `bsp/bsp_titan_mini.h`, `bsp/mcu/ra8p1/`, `bsp/boards/common/`, `bsp/boards/titan_mini_cm85/`, `bsp/boards/titan_mini_cm33/`, `drivers/`, `middleware/`, `targets/`, `tests/product/`.

### Dual-Core Hardware Envelope (`bsp/boards/common/titan_mini_memmap.h`)
- **MCU**: Renesas RA8P1 `R7KA8P1KFLCAC` (24 MHz XTAL -> PLL1P 1000 MHz; CPU0 CM85 = 1000 MHz, CPU1 CM33 = 250 MHz, SCICLK = 100 MHz).
- **Code MRAM (1024 KB @ `0x02000000`)**: CPU0 CM85 = `0x02000000..0x020C0000` (768 KB), CPU1 CM33 = `0x020C0000..0x02100000` (256 KB).
- **SRAM (1872 KB @ `0x22000000`)**:
  - CPU0 CM85 SRAM: `0x22000000..0x22174000` (1488 KB; top 64 B = CPU0 `.ram_fault`, Non-Cacheable MPU region).
  - Shared IPC SRAM: `0x22174000..0x22194000` (128 KB; `NOLOAD :NONE`, Non-Cacheable MPU region on CM85, zeroed only by CPU0 before releasing CPU1).
  - CPU1 CM33 SRAM: `0x22194000..0x221D4000` (256 KB; top 64 B = CPU1 `.ram_fault`).
- **Peripheral Ownership**: CPU0 owns Clock tree, WDT, SCI1 console (`P707`/`P706`, 115200 8N1), RGB LED (`P109`=R, `P108`=G, `P110`=B, active-low); CPU1 owns SCI2 console (`P801`/`P802`, 115200 8N1).

## 3. Progressive Disclosure Map (Read Before Editing)

| When touching or working on | Must read first |
| :--- | :--- |
| `core/*`, versioning, `.fw_info`, board revisions | [core/README.md](core/README.md) |
| `bsp/*`, `*.ld.S`, RTOS porting, crash blackbox, Tier 1 ISA/MCU extension | [bsp/README.md](bsp/README.md) |
| `drivers/*` or shared `*_ops_t` contracts | [drivers/README.md](drivers/README.md) |
| `middleware/*` (Zone A or `middleware/rtos/`) | [middleware/README.md](middleware/README.md) |
| `targets/*`, `CMake*`, cross-layer architecture | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| Any `.c` / `.h` edit or code review | [docs/CODING_STYLE.md](docs/CODING_STYLE.md) |

## 4. Commands & Verification Gate

```bash
python3 tools/check.py arch                    # ~100 ms #include DAG & isolation
python3 tools/check.py format [--check]        # BARR-C:2018 clang-format
cmake --preset cm33_minimal && cmake --build --preset cm33_minimal
cmake --preset cm85_minimal && cmake --build --preset cm85_minimal
cmake --preset cm85_freertos && cmake --build --preset cm85_freertos
probe-rs download --chip R7KA8P1KF build/cm33_minimal/firmware.elf
probe-rs download --chip R7KA8P1KF build/cm85_minimal/firmware.elf
probe-rs reset --chip R7KA8P1KF
python3 tools/check.py stack                   # Per-function GCC .su stack usage
python3 tools/check.py ci --strict             # Full -Werror build matrix, ctest & lint
```
