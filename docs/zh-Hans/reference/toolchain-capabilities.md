---
title: Matum 工具链与自举能力现状
doc_id: REF-TOOLCHAINS
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum 工具链与自举能力现状

> 本文盘点 Matum 多工具链自举能力的**当前保留状态**：哪些历史路径仍在、哪些已关闭、默认链路是什么。它是 [bootstrap-guide.md](./bootstrap-guide.md) 的能力总览补充；本文不承载运行数字（运行数字只写在 [status.md](../../development-status.md)）。

## 1. 历史脉络

Matum 的自举路径经历四次演进，均与「换汇编器 / 换平台」有关：

| 阶段 | 历史 | 关键工具 |
| --- | --- | --- |
| ① Windows 首次自举 | 在 VS/MSVC 下用 `ml64` + `link` 走通 C → 原生 → 原生 | `cl`、`ml64`、`link` |
| ② Windows L2 自举 | 接入 Tatum 工具链，`tatum --syntax=masm -f win64` + `tatum-link` 完成 L2 多模块自举 | `tatum`、`tatum-link` |
| ③ Linux 首次自举 | 迁到 Linux，用 GCC（CMake）编译 C11 宿主前端作 stage0 | `gcc`、`cmake` |
| ④ Linux L2 自举 | Linux 上以 Tatum 原生语法完成 L1/L2 自举 | `tatum --syntax=tatum -f elf64`、`tatum-link` |

## 2. 能力保留状态总表

| 能力 | 状态 | 切换开关 | 依据 |
| --- | --- | --- | --- |
| Windows MSVC（ml64/link）自举 | 保留（非默认） | `python tools/bootstrap.py --toolchain msvc` | §3.1 |
| Windows Tatum（masm）L2 自举 | 保留（默认） | `python tools/bootstrap.py --mode l2 --toolchain tatum` | §3.2 |
| Linux GCC stage0 | 保留 | `python tools/bootstrap.py` stage0（CMake） | §3.3 |
| Linux Tatum 原生 L1/L2 自举 | 保留（默认） | `python tools/bootstrap.py --asm-dialect tatum` | §3.4 |
| Linux NASM 兼容回退 | 保留 | `python tools/bootstrap.py --asm-dialect nasm` | §3.4 |
| 8086 实模式 ROM（NASM `-f bin`） | 保留 | `--target=8086-rom` | §3.5 |
| GNU as（GAS）汇编路径 | **已关闭** | —（不可用） | §4 |

## 3. 各路径详述

### 3.1 Windows MSVC（ml64/link）

[tools/bootstrap.py](../../../tools/bootstrap.py) 的工具链参数 `--toolchain` 枚举 `msvc | tatum`，默认 `tatum`；显式 `--toolchain msvc` 时走 `ml64 /nologo /c` 汇编 + `link.exe` 链接。对应平台层 `src/platform/windows/win_masm.c`：`MATUM_TOOLCHAIN=msvc` 时走 ml64/link，否则走 tatum。这条「VS 下第一次自举」的路径仍在，只是不再是默认。

### 3.2 Windows Tatum（masm）

`python tools/bootstrap.py` 默认 `--toolchain tatum`：`tatum --syntax=masm -f win64` + `tatum-link`。这是 [ADR-0021](../../adr/0021-win64-crt-free-and-tatum-bootstrap.md) 的落地结果（Windows x64 剥离 CRT 静态库依赖并接入 Tatum）。此路径依赖 Tatum 对 COFF64 长符号名编码的修复（见 [BUG-064](../../../tracking/bug-log.md)）。

### 3.3 Linux GCC stage0

[tools/bootstrap.py](../../../tools/bootstrap.py) 的 stage0 经 `tools/build.py`（CMake）编译 `src/` 下的 C11 宿主前端——GCC 只承担这一步。**GCC 只负责 stage0 的「C → 编译器二进制」；之后的 `.asm → .o → 可执行` 在 Linux 上完全走 tatum，不再经过 GCC/gas。**

### 3.4 Linux Tatum 原生 + NASM 回退

`python tools/bootstrap.py` 默认 `--asm-dialect tatum`，L1/L2 均用 `tatum --syntax=tatum -f elf64` + `tatum-link -e _start`；L2 以 `--target=linux-x64` 编译并校验多模块固定点。这是 [ADR-0041](../../adr/0041-linux-tatum-native-bootstrap.md) 的落地结果，同时保留 `--asm-dialect nasm` 回退。对应平台层 `src/platform/linux/linux_asm.c`。

### 3.5 8086 实模式 ROM（NASM）

`--target=8086-rom` 生成 NASM `-f bin` 的 flat ROM 镜像（[ADR-0014](../../adr/0014-8086-real-mode-target.md)），需要 NASM 与 Bochs。

## 4. 已关闭路径：GNU as（GAS）

早期「用 MSYS2 GNU as 汇编旧 GAS 输出」的路径已被**主动关闭**，不作为交付目标、不声称可用：

- [roadmap.md](../../plan/roadmap.md) M3：旧 GAS 路径曾按范围收缩关闭；GAS 门禁走「明确写下不支持」分支——FR-20 改为只承诺 MASM，T-06 关闭为不做，RISK-02 关闭。
- [status.md](../../development-status.md) 2026-11-17 范围收缩记录：`src/backend/backend_gas.c` 与 `src/platform/linux/` **保留在树里继续参与编译，但不作为交付目标、不声称可用**；GAS 生成物语法与内联汇编 GAS 渲染仅作历史证据。
- [charter.md](../../charter.md) §1：`backend_gas.c` 是**历史文件名**，当前由 Tatum 原生语法生成 ELF64，不代表 GNU as 方言或 macOS 支持。

结论：GCC 目前只用于 Linux stage0；GAS 语法兼容不再是能力项，只以历史证据形式留存。

## 5. 默认链路一览

| 平台 | stage0 | 汇编 | 链接 | 自举形态 |
| --- | --- | --- | --- | --- |
| Windows | CMake（MSVC `cl`） | `tatum --syntax=masm -f win64` | `tatum-link` | L1 单文件 + L2 多模块 |
| Linux | CMake（GCC） | `tatum --syntax=tatum -f elf64` | `tatum-link -e _start` | L1 单文件 + L2 多模块 |

显式可选路径：Windows `--toolchain msvc`（ml64/link）；Linux `--asm-dialect nasm`（tatum 的 NASM 语法兼容发射）。

## 6. 未验证面

- Linux 全量语言套件尚未验证（[T-06](../../plan/roadmap.md) 状态说明：「这不是 Linux 全量语言套件或 macOS 支持声明」）。
- macOS / Mach-O 后端未支持（[charter.md](../../charter.md) §1）。

## 7. 关联文档

- [bootstrap-guide.md](./bootstrap-guide.md) —— 自举操作指南
- [roadmap.md](../../plan/roadmap.md) —— 阶段与任务（M3、T-06、门禁 G2）
- [status.md](../../development-status.md) —— 实测状态与运行数字
- [ADR-0021](../../adr/0021-win64-crt-free-and-tatum-bootstrap.md)、[ADR-0040](../../adr/0040-linux-x64-freestanding.md)、[ADR-0041](../../adr/0041-linux-tatum-native-bootstrap.md)
