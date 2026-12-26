# stm32f4-freertos-deterministic-node

[![Dual-Track CI](https://github.com/ShileiXia/stm32f4-freertos-deterministic-node/actions/workflows/ci.yml/badge.svg)](https://github.com/ShileiXia/stm32f4-freertos-deterministic-node/actions/workflows/ci.yml)
![C11](https://img.shields.io/badge/C-11%20Strict-00599C?logo=c&logoColor=white)
![FreeRTOS](https://img.shields.io/badge/FreeRTOS-v11.1.0%20Static-0F766E)
![Target](https://img.shields.io/badge/MCU-STM32F407VG%20CM4F-1E3A8A)
![Zero Heap](https://img.shields.io/badge/Dynamic%20Heap-0%20Bytes-115E59)
![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)

**[English](README.md) | [简体中文](README_ZH.md)**

Clean-room, **zero-dynamic-allocation** embedded **C11** reference node targeting **STM32F407VG (ARM Cortex-M4F)** with **static FreeRTOS v11.1.0**, featuring a link-time heap trap (`--wrap`), power-loss-safe dual-sector ping-pong NVM, `.noinit` post-mortem fault blackbox, CRC16-protected CAN 2.0B backpressure queues, DWT WCET & stack-painting monitors, cooperative multi-task `IWDG` supervision, and **dual-track CI** (host ASan/UBSan + real ARM ELF audit).

> **Full-Stack Embedded Portfolio Matrix**  
> - **Domestic NPU**: [`convnext-rknn-nchw-opt`](https://github.com/ShileiXia/convnext-rknn-nchw-opt) (`RK3588 / RK3572`, pure-NCHW graph rewrite + C++17 multi-core pool)  
> - **NVIDIA GPU**: [`convnext-trt-cuda-opt`](https://github.com/ShileiXia/convnext-trt-cuda-opt) (`RTX 5060 sm_120`, TensorRT 10.9 + custom CUDA `LayerNorm2d` + INT8 Q/DQ + `nsys`)  
> - **Real-Time MCU (this repo)**: `stm32f4-freertos-deterministic-node` (`STM32F407VG`, pure C11 + static FreeRTOS v11.1.0 + zero-heap safety mechanisms)

> **Verification Boundary Disclosure**: This is a **clean-room, board-free verification repository**. All claims are strictly backed by real `arm-none-eabi-gcc 14.3.1` Cortex-M4F ELF linking/symbol auditing and host-side GCC `ASan + UBSan` fault-injection tests; **no physical board oscilloscope traces or hardware-in-the-loop waveforms are claimed**.

---

## 1. Architecture & Static FreeRTOS Topology

![RTOS Architecture](docs/rtos_architecture.svg)

All kernel objects use strictly static APIs (`xTaskCreateStatic`, `xSemaphoreCreateMutexStatic`, `xEventGroupCreateStatic`) with `configSUPPORT_DYNAMIC_ALLOCATION=0` and **no `heap_*.c` compiled**:

| Priority | Task | Period / Trigger | Key Deterministic Responsibilities | Stack Location |
| ---: | --- | --- | --- | --- |
| `4` | `ControlTask` | `1 kHz` (`vTaskDelayUntil`) | `DWT->CYCCNT` wrap-safe WCET measurement, Mutex with priority inheritance, heartbeat bit `0` | **CCMRAM** (`256 words = 1,024 B`) |
| `3` | `CanCommTask` | Event (`vTaskNotifyGiveFromISR`) | `bxCAN1` RX0 ISR → 16-slot Cmd FIFO (ESTOP preempts front), non-blocking backpressure telemetry slot | SRAM (`256 words`) |
| `2` | `StorageDiagTask` | `10 Hz` | Dual-sector ping-pong NVM persistence (`CRC32` + commit marker), `uxTaskGetStackHighWaterMark()` audit | SRAM (`384 words`) |
| `1` | `WatchdogTask` | `100 ms` (`EventGroup`) | Feeds hardware `IWDG` **only** when bits `0..2` all check in within `500 ms`; stalls log `missed_mask` to `.noinit` | SRAM (`192 words`) |

---

## 2. Real Linked Memory Map & Dual-Sector Ping-Pong NVM

![STM32F407 Memory Map & Dual-Sector NVM](docs/nvm_pingpong_memory.svg)

Measured directly via `scripts/check_firmware_elf.py` (`arm-none-eabi-gcc 14.3.1`, `-O3`, `--specs=nano.specs`, `-Wl,--gc-sections`):

| Region / Section | Used Bytes | Limit | Utilization | Notes |
| --- | ---: | ---: | ---: | --- |
| `FLASH` (`.isr_vector` + `.text` + `.rodata` + `.data`) | **`14,936 B`** | `768 KiB` | **`1.90%`** | `.isr_vector=148 B`, `.text=14,644 B`, `.rodata=140 B`, `.data=4 B` |
| `NVM_A` (Sector 10) / `NVM_B` (Sector 11) | `0 B` (reserved) | `256 KiB` | — | Dual `128 KiB` sectors at `0x080C0000` / `0x080E0000` |
| `SRAM` (`.data` + `.bss` + `.noinit` + `.stack`) | **`8,428 B`** | `128 KiB` | **`6.43%`** | `.bss=6,276 B`, `.noinit=96 B`, `.stack=2,052 B` (painted `0xA5A5A5A5`) |
| `CCMRAM` (`.ccmram`) | **`1,024 B`** | `64 KiB` | **`1.56%`** | `ControlTask` static stack in zero-wait-state CCMRAM |
| **Dynamic Heap (`nm` audit + `--wrap` trap)** | **`0 B`** | `0 B` | **`PASS`** | `0` defined/undefined `malloc`/`calloc`/`realloc`/`free`/`pvPortMalloc`/`_sbrk` symbols |

### Atomic 4-Step NVM Commit Protocol
1. Erase standby sector (active sector remains intact).
2. Program 16-byte header prefix (`commit_marker` left erased `0xFFFFFFFF`) + payload.
3. Read back every header & payload byte and verify `CRC32`.
4. Program `commit_marker` (`0xA55A3CC3`) **last** and perform second readback verification before flipping `active_sector`.

---

## 3. Host Fault-Injection Verification (`ASan + UBSan`)

Built with `gcc 11.4.0` using `-std=c11 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wsign-conversion -fsanitize=address,undefined -fno-omit-frame-pointer`:

| Test Suite | Faults Injected & Verified | Result |
| --- | --- | --- |
| `test_nvm_powerloss` | Blank Flash mount, 20 ping-pong cycles, **all 140 byte-level torn-write cut points (0..139)**, mid-erase power loss, 1-bit payload corruption fallback, readback I/O failure, undersized `out_cap` rejection | **PASS** (`0.01 s`) |
| `test_fault_blackbox` | Cold-boot garbage RAM rejection, `HardFault` stacked frame recovery across reset, `IWDG` missed mask & stack-overflow recording, 1-bit SRAM corruption CRC rejection | **PASS** (`0.01 s`) |
| `test_can_backpressure` | Invalid DLC / CRC16 frame rejection, 16-slot FIFO overflow drop count, `ESTOP` front-of-queue preemption, telemetry latest-value overwrite without blocking | **PASS** (`0.01 s`) |
| `test_rt_monitor_and_wdg` | 32-bit `DWT->CYCCNT` wraparound WCET, `0xA5A5A5A5` stack-painting watermark, cooperative watchdog refusal when 1 of 3 tasks stalls | **PASS** (`0.01 s`) |

---

## 4. Build & Reproduce

### Track 1: Host Pure-C11 Unit Tests (ASan + UBSan)
```bash
bash scripts/run_host_tests.sh
```

### Track 2: ARM Cortex-M4F + Static FreeRTOS v11.1.0 Firmware & Zero-Heap Audit
```bash
# Automatically downloads and extracts FreeRTOS-Kernel V11.1.0 via native CMake file() commands (or pass -DFREERTOS_KERNEL_DIR=<path>)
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

## License

Released under the [MIT License](LICENSE). Clean-room implementation; `FreeRTOS-Kernel` (MIT) is fetched at configure time and never vendored into this repository.
