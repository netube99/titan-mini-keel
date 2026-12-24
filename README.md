# titan-mini-keel

面向 **Titan Board Mini（Renesas RA8P1 `R7KA8P1KFLCAC`，Cortex-M85 @ 1 GHz + Cortex-M33 @ 250 MHz）** 的双核异构、最小系统、干净固件开发基线。

本项目基于 [keel](https://github.com/netube99/keel)（同步自 `main` `c09c8c5`）与官方 [sdk-bsp-ra8p1-titan-mini](https://github.com/RT-Thread-Studio/sdk-bsp-ra8p1-titan-mini)（`v1.3.0`）构建，遵循 **克制、务实、规范** 的嵌入式工程原则：以编译器、链接器与 CMake 物理约束替代厚重运行期胶水，无全局 `hal/`、无 RTOS OSAL 包装、零动态堆分配。

工程规范与架构文档：[AGENTS.md](AGENTS.md) · [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) · [bsp/README.md](bsp/README.md) · [docs/CODING_STYLE.md](docs/CODING_STYLE.md)

## 硬件与双核资源规划

- **MCU**：Renesas RA8P1 `R7KA8P1KFLCAC`（24 MHz 外部晶振 → PLL1P 1000 MHz）
- **时钟分配**：CPU0 CM85 = `1000 MHz`，CPU1 CM33 = `250 MHz`，ICLK = `250 MHz`，PCLKB = `62.5 MHz`，SCICLK = `100 MHz`
- **外设归属（严格分区，避免双核无锁竞争）**：
  - **CPU0（Cortex-M85）**：时钟树、硬件看门狗（WDT）、SCI1 诊断串口（`P707`/`P706`，115200 8N1）、RGB LED（`P109`=R / `P108`=G / `P110`=B，低电平有效）
  - **CPU1（Cortex-M33）**：SCI2 诊断串口（`P801`/`P802`，115200 8N1）

### 双核内存映射（SSOT：[bsp/boards/common/titan_mini_memmap.h](bsp/boards/common/titan_mini_memmap.h)）

| 区域 | 物理地址范围 | 容量 | 归属与说明 |
| :--- | :--- | :--- | :--- |
| CPU0 Flash（MRAM） | `0x02000000 .. 0x020C0000` | 768 KB | Cortex-M85（`cm85_minimal` / `cm85_freertos`） |
| CPU1 Flash（MRAM） | `0x020C0000 .. 0x02100000` | 256 KB | Cortex-M33（`cm33_minimal`） |
| CPU0 SRAM | `0x22000000 .. 0x22174000` | 1488 KB | 栈底 `._stack` + `MSPLIM` 保护；顶部 64 B 为 CPU0 `.ram_fault`（MPU Non-Cacheable） |
| Shared IPC SRAM | `0x22174000 .. 0x22194000` | 128 KB | `NOLOAD :NONE`，CM85 侧映射为 MPU Non-Cacheable，由 CPU0 启动 CPU1 前清零 |
| CPU1 SRAM | `0x22194000 .. 0x221D4000` | 256 KB | 栈底 `._stack` + `MSPLIM` 保护；顶部 64 B 为 CPU1 `.ram_fault` |

## 目录结构

```text
├── core/                           # OS 与 ISA 无关的 C17 基础原语（零堆、32 位日志、CRC32、无锁 SPSC 环缓冲等）
├── bsp/
│   ├── keel_bsp.h                  # keel 核心硬件契约
│   ├── bsp_titan_mini.h            # Titan Board Mini 板级契约（LED 与双核启动/共享内存 IPC）
│   ├── mcu/common/                 # Armv8-M 异常黑匣子、安全跳转、SysTick、零堆 newlib 拦截与通用链接模板
│   ├── mcu/ra8p1/                  # RA8P1 芯片移植（启动、时钟、复位解码、SCI_B 轮询串口、WDT、从核激活）
│   ├── boards/common/              # 双核共享内存映射、引脚定义、IPC 共享布局与公共 cfg/sdk 配置
│   ├── boards/titan_mini_cm85/     # CPU0（Cortex-M85）板级实现与链接脚本
│   ├── boards/titan_mini_cm33/     # CPU1（Cortex-M33）板级实现与链接脚本
│   └── rtos/freertos/              # 静态分配 FreeRTOS 适配（零动态堆，端口由 mcu.cmake 委托）
├── drivers/                        # 业务芯片无关驱动（预留，遵循 *_ops_t 依赖倒置）
├── middleware/                     # 业务中间件（预留，Zone A 裸机可移植 / middleware/rtos/ 原生 RTOS）
├── targets/
│   ├── cm85_minimal/               # CPU0 裸机最小系统（1 GHz，RGB 闪烁 + 激活 CM33 + 双核 PING/PONG）
│   ├── cm85_freertos/              # CPU0 FreeRTOS 最小系统（静态任务/互斥锁 + 激活 CM33 + 双核 IPC）
│   └── cm33_minimal/               # CPU1 裸机从核最小系统（250 MHz，心跳上报 + 双核 IPC 回环）
├── tests/keel/                     # 宿主机单元测试（含 ASan/UBSan、TSan、FreeRTOS POSIX）
├── third_party/                    # 只读第三方子模块（FreeRTOS-Kernel、SEGGER RTT、官方 RA8P1 SDK）
└── tools/check.py                  # 一键质量门禁（格式、DAG、栈帧统计、严格 CI、跨工具链 clang-tidy）
```

## 环境依赖

- `cmake`（>= 3.21）、`ninja`、`python3`
- 宿主机 C17/C++17 编译器（`gcc`/`g++`）、`clang-format`、`clang-tidy`
- 交叉编译器：`arm-none-eabi-gcc`（需支持 `-mcpu=cortex-m85`，推荐 GCC 13+）
- 烧录调试工具：`probe-rs`（支持 CMSIS-DAP / J-Link 等调试器直连 `R7KA8P1KF`）

## 快速开始

### 1. 克隆仓库与子模块

```bash
git clone --recursive https://github.com/netube99/titan-mini-keel.git
cd titan-mini-keel
```

### 2. 编译双核固件

```bash
# 编译 CPU1（Cortex-M33 从核）
cmake --preset cm33_minimal && cmake --build --preset cm33_minimal

# 编译 CPU0（Cortex-M85 裸机或 FreeRTOS，二选一或全部构建）
cmake --preset cm85_minimal  && cmake --build --preset cm85_minimal
cmake --preset cm85_freertos && cmake --build --preset cm85_freertos
```

### 3. 烧录与实机运行（CMSIS-DAP + `probe-rs`）

```bash
# 先烧录 CPU1（0x020C0000），再烧录 CPU0（0x02000000），最后复位启动
probe-rs download --chip R7KA8P1KF build/cm33_minimal/firmware.elf
probe-rs download --chip R7KA8P1KF build/cm85_minimal/firmware.elf   # 或 build/cm85_freertos/firmware.elf
probe-rs reset --chip R7KA8P1KF
```

也可直接调用各固件构建目录下的 CMake `flash` 目标（`cmake --build --preset cm33_minimal --target flash`）。

上电复位后：
- CPU0 将初始化时钟至 1 GHz、配置 MPU Non-Cacheable 共享内存与 D-Cache、点亮并轮询切换板载 RGB LED，随后清零共享 IPC 内存并拉起 CPU1；
- CPU1 启动至 250 MHz 后写入就绪签名并周期刷新心跳，与 CPU0 通过 `0x22174000` 无锁环形缓冲持续交互；
- 接通 UART1（`P707`/`P706`）与 UART2（`P801`/`P802`）（115200 8N1）即可查看双核启动信息与实时 IPC 日志。

## 质量门禁

```bash
python3 tools/check.py format --check     # BARR-C:2018 格式检查
python3 tools/check.py arch               # Include DAG 与分层隔离检查
python3 tools/check.py stack              # GCC .su 单函数栈帧报告（固件硬限 320 B）
python3 tools/check.py ci --strict        # 全量 -Werror 构建、宿主机/Sanitizer/FreeRTOS ctest 与 clang-tidy
```

## 开源协议

本项目自研代码采用 [MIT License](LICENSE) 开源。`third_party/` 下的第三方子模块（FreeRTOS-Kernel、SEGGER RTT、sdk-bsp-ra8p1-titan-mini）为只读外部依赖，各自沿用其原始开源许可协议。
