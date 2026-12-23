---
title: Linux L1/L2 自举采用 Tatum 原生语法
adr_id: ADR-0041
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-23
source_of_truth: false
---

# ADR-0041 Linux L1/L2 自举采用 Tatum 原生语法

## 状态

`Accepted`（2026-12-23，用户明确要求 Linux GCC/Tatum 自举、Tatum 原生语法默认，并保留旧发射路径）。

## 背景

Linux `bootstrap.sh` 已用 GCC/CMake 构建 C11 stage0，并经 `tatum --syntax=nasm`、`tatum-link` 完成 L1 与 L2 固定点自举。L1 `matumc_linux.mtm` 和 L2 `compiler/src/codegen_x64.mtm` 都生成 NASM 兼容汇编；Linux L2 驱动也固定选择 NASM 兼容前端。Windows 则已有 MSVC 与 Tatum 两条自举路径，Tatum 路径发射 MASM 兼容语法。

本决策仅把 Linux L1/L2 自举的默认汇编方言切换为 Tatum 原生语法，同时保留原 NASM 兼容发射与显式选择能力。Windows 自举与 Linux C11 x64 ABI/freestanding 后端（TC-0129）不属于本 ADR 范围。

## 决策

1. Linux stage0 继续由 GCC/CMake 构建；L1 与 L2 默认发射 Tatum 原生语法，并由 `tatum --syntax=tatum -f elf64` 生成目标文件，再由 `tatum-link` 链接。
2. 保留现有 NASM 兼容发射器，通过显式方言选择可继续使用 `tatum --syntax=nasm -f elf64`。
3. Windows `bootstrap.ps1`、MSVC `ml64/link` 与 Tatum `--syntax=masm -f win64` 路径保持不变。
4. L1 与 L2 固定点仍分别比较相邻阶段汇编/目标的确定性输出；此决定不改变语言语义或平台无关 IR。
5. 不修改 TC-0129、Linux C11 freestanding 支持范围、macOS/Mach-O 或其他平台目标。

## 后果

- 正面：Linux 自举直接验证 Tatum 原生语法及 ELF64 生成，同时保留 NASM 兼容路径供诊断与回退。
- 负面：L1、L2 需维护两套 Linux 汇编文本渲染；native 方言回归必须由实际 Tatum 汇编、链接及固定点检查捕获。
- 中性：Windows Tatum 仍使用 MASM 兼容语法；Linux 的 native Tatum 与 Windows MASM 不要求跨平台字节一致。

## 复审触发条件

- Tatum 原生 ELF64 语法或目标格式发生不兼容变更；
- Linux native 与 NASM 兼容路径的固定点或运行结果发生分歧；
- 需要修改 Windows Tatum 方言或 TC-0129 的 ABI/目标范围。

## 关联

- 需求：FR-23、NFR-03
- 前置 ADR：ADR-0004、ADR-0006、ADR-0021、ADR-0040
- 任务卡：TC-0130
