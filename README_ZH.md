# stm32f4-freertos-deterministic-node

[![Dual-Track CI](https://github.com/ShileiXia/stm32f4-freertos-deterministic-node/actions/workflows/ci.yml/badge.svg)](https://github.com/ShileiXia/stm32f4-freertos-deterministic-node/actions/workflows/ci.yml)
![C11](https://img.shields.io/badge/C-11%20Strict-00599C?logo=c&logoColor=white)
![FreeRTOS](https://img.shields.io/badge/FreeRTOS-v11.1.0%20Static-0F766E)
![Target](https://img.shields.io/badge/MCU-STM32F407VG%20CM4F-1E3A8A)
![Zero Heap](https://img.shields.io/badge/Dynamic%20Heap-0%20Bytes-115E59)
![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)

**[English](README.md) | [简体中文](README_ZH.md)**

100% 洁净室编写的 **STM32F407VG（ARM Cortex-M4F）+ 静态 FreeRTOS v11.1.0** 零动态堆高可靠嵌入式 **C11** 节点工程：内置链接期防堆陷阱（`--wrap`）、掉电安全双扇区乒乓 NVM、`.noinit` 跨复位故障黑匣子、CRC16 校验的 CAN 2.0B 防阻塞背压队列、DWT WCET 与栈涂色水位监测、多任务联合 `IWDG` 看门狗监督，以及**双轨 CI**（主机 `ASan + UBSan` 故障注入 + 真实 ARM ELF 交叉编译与零堆符号审计）。

> **全栈嵌入式作品集矩阵**  
> - **国产 NPU**：[`convnext-rknn-nchw-opt`](https://github.com/ShileiXia/convnext-rknn-nchw-opt)（`RK3588 / RK3572`，纯 NCHW 图重构 + 零依赖 C++17 多核推理池）  
> - **NVIDIA GPU**：[`convnext-trt-cuda-opt`](https://github.com/ShileiXia/convnext-trt-cuda-opt)（`RTX 5060 sm_120`，TensorRT 10.9 + 手写 CUDA `LayerNorm2d` + INT8 Q/DQ + `nsys`）  
> - **实时下位机 MCU（本仓）**：`stm32f4-freertos-deterministic-node`（`STM32F407VG`，纯 C11 + 静态 FreeRTOS v11.1.0 + 零动态堆高可靠机制）

> **验证边界诚实披露**：本仓库为**洁净室无板卡验证工程**，全部结论严格依托真实 `arm-none-eabi-gcc 14.3.1` Cortex-M4F ELF 链接/符号审计与主机端 GCC `ASan + UBSan` 故障注入测试，**未附带或伪造任何物理示波器/实板波形数据**。

---

## 1. 静态 FreeRTOS 四优先级任务拓扑

![RTOS 架构图](docs/rtos_architecture.svg)

全部内核对象严格使用静态分配 API（`xTaskCreateStatic`、`xSemaphoreCreateMutexStatic`、`xEventGroupCreateStatic`），关闭动态分配（`configSUPPORT_DYNAMIC_ALLOCATION=0`）且**不编译任何 `heap_*.c`**：

| 优先级 | 任务 | 周期 / 触发 | 确定性核心职责 | 静态栈位置 |
| ---: | --- | --- | --- | --- |
| `4` | `ControlTask` | `1 kHz`（`vTaskDelayUntil`） | `DWT->CYCCNT` 回绕安全 WCET 统计、优先级继承 Mutex 更新共享状态、签到 `bit 0` | **CCMRAM**（`256 words = 1,024 B`） |
| `3` | `CanCommTask` | 事件驱动（`vTaskNotifyGiveFromISR`） | `bxCAN1` RX0 ISR → 16 槽命令 FIFO（`ESTOP` 队首抢占）、防阻塞背压最新值覆盖遥测槽 | SRAM（`256 words`） |
| `2` | `StorageDiagTask` | `10 Hz` | 双扇区乒乓 NVM 原子落盘（`CRC32` + 提交标志）、`uxTaskGetStackHighWaterMark()` 栈水位审计 | SRAM（`384 words`） |
| `1` | `WatchdogTask` | `100 ms`（`EventGroup`） | **仅当** `bit 0..2` 在 `500 ms` 内全部签到才喂硬件 `IWDG`；任一任务卡死即记 `missed_mask` 入 `.noinit` 等待安全复位 | SRAM（`192 words`） |

---

## 2. 真实链接内存布局与双扇区乒乓 NVM

![STM32F407 内存布局与双扇区 NVM 状态机](docs/nvm_pingpong_memory.svg)

通过 `scripts/check_firmware_elf.py` 对 `arm-none-eabi-gcc 14.3.1`（`-O3`、`--specs=nano.specs`、`-Wl,--gc-sections`）实测 ELF 审计获得：

| 内存区域 / 段 | 实测字节 | 区域上限 | 占比 | 说明 |
| --- | ---: | ---: | ---: | --- |
| `FLASH`（`.isr_vector` + `.text` + `.rodata` + `.data`） | **`14,936 B`** | `768 KiB` | **`1.90%`** | `.isr_vector=148 B`、`.text=14,644 B`、`.rodata=140 B`、`.data=4 B` |
| `NVM_A`（Sector 10）/ `NVM_B`（Sector 11） | `0 B`（保留） | `256 KiB` | — | 双 `128 KiB` 独立扇区（`0x080C0000` / `0x080E0000`） |
| `SRAM`（`.data` + `.bss` + `.noinit` + `.stack`） | **`8,428 B`** | `128 KiB` | **`6.43%`** | `.bss=6,276 B`、`.noinit=96 B`、`.stack=2,052 B`（启动涂色 `0xA5A5A5A5`） |
| `CCMRAM`（`.ccmram`） | **`1,024 B`** | `64 KiB` | **`1.56%`** | `ControlTask` 静态栈置于零等待紧耦合 RAM |
| **动态堆（`nm` 审计 + `--wrap` 链接陷阱）** | **`0 B`** | `0 B` | **`通过`** | `malloc`/`calloc`/`realloc`/`free`/`pvPortMalloc`/`_sbrk` 已定义/未定义符号均为 **`0`** |

### 双扇区 4 步原子提交协议
1. 擦除备用扇区（活动扇区保持完好）。
2. 写入 16 B 头部前缀（`commit_marker` 维持擦除态 `0xFFFFFFFF`）与载荷。
3. 全量回读头部前缀与载荷并校验 `CRC32`。
4. **最后单独写入 `commit_marker`（`0xA55A3CC3`）** 并二次回读确认后再切换 `active_sector`。

---

## 3. 主机端 `ASan + UBSan` 故障注入测试结果

基于 `gcc 11.4.0` 开启 `-std=c11 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wsign-conversion -fsanitize=address,undefined -fno-omit-frame-pointer` 实跑：

| 测试套件 | 注入故障与校验覆盖 | 结果 |
| --- | --- | --- |
| `test_nvm_powerloss` | 空片挂载、20 轮乒乓翻转、**全部 140 个字节级写撕裂切点（0..139）**、擦除中途掉电、单比特载荷翻转自动回退、回读故障中止、过小 `out_cap` 容量越界拒绝 | **通过**（`0.01 s`） |
| `test_fault_blackbox` | 冷启动垃圾 RAM 拦截、`HardFault` 寄存器栈帧跨复位恢复、`IWDG` 超时位图与栈溢出任务记录、单比特 SRAM 篡改 CRC 拒绝 | **通过**（`0.01 s`） |
| `test_can_backpressure` | 非法 DLC/CRC16 拦截、16 槽 FIFO 满溢丢弃计数、`ESTOP` 队首抢占、背压遥测槽非阻塞最新值覆盖 | **通过**（`0.01 s`） |
| `test_rt_monitor_and_wdg` | 32 位 `DWT->CYCCNT` 回绕安全 WCET、`0xA5A5A5A5` 栈涂色水位测算、三任务联合喂狗单任务卡死拒喂判定 | **通过**（`0.01 s`） |

---

## 4. 构建与复现指南

### 轨道 1：主机纯 C11 单元测试（ASan + UBSan）
```bash
bash scripts/run_host_tests.sh
```

### 轨道 2：ARM Cortex-M4F + 静态 FreeRTOS v11.1.0 交叉编译与零堆审计
```bash
# 默认通过 CMake 原生 file(DOWNLOAD/ARCHIVE_EXTRACT) 自动拉取 FreeRTOS-Kernel V11.1.0（也可传入 -DFREERTOS_KERNEL_DIR=<本地路径>）
cmake -S . -B build_arm -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi-cm4f.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_FIRMWARE=ON
cmake --build build_arm

python3 scripts/check_firmware_elf.py \
  --elf build_arm/stm32f407_deterministic_node.elf \
  --size-tool arm-none-eabi-size \
  --nm-tool arm-none-eabi-nm
```

---

## 开源协议

基于 [MIT License](LICENSE) 发布。纯洁净室手写实现，第三方 `FreeRTOS-Kernel`（MIT）仅在构建配置阶段拉取，不随仓库提交。
