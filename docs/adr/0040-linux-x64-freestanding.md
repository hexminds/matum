---
title: Linux C11 前端支持 x64-freestanding ELF64 目标
adr_id: ADR-0040
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-23
source_of_truth: false
---

# ADR-0040 Linux C11 前端支持 x64-freestanding ELF64 目标

## 状态

`Accepted`（2026-12-23，经用户批准；TC-0129 已完成实现与 SysV AMD64 定向验证）。

## 背景

Linux 主机已有 C11 前端构建与普通 Linux 目标工具链：`platform_linux.c` 选择 `backend_gas.c`，Linux 普通目标路径将其输出交给 Tatum 的 NASM 兼容方言 `--syntax=nasm` 生成 ELF64 并链接。但 `platform_assemble_freestanding` 目前明确报错，拒绝在 Linux 主机上为 `--target=x64-freestanding` 组装目标文件。

Tatum 当前原生方言 `--syntax=tatum` 使用卫生 `#` 宏展开，与 `%` 宏隔离的 `--syntax=nasm` 是两套独立方言。用户明确要求本次后端发射原生 Tatum `#` 方言，由平台层以 `--syntax=tatum -f elf64` 生成对象，而不是调用 NASM 兼容前端。现有 x64-freestanding 代码生成契约由 ADR-0022 建立，当前 Windows 路径生成 MASM/COFF64。用户本次将范围收敛为 Linux 主机上的 C11 前端与 ELF64 输出；macOS/Mach-O 与 L2 自举前端不在本 ADR 范围内。

宪章 P-01 与 NFR-01 的确定性描述未限定目标平台。用户确认：同一源码、编译器版本及目标平台内要求逐字节确定；不同目标平台允许汇编与目标文件不同。I-05 的自举 stage1/stage2 固定点要求不变。

## 约束

- 仅支持 Linux 主机上的 C11 前端；不改变 `compiler/` 自举前端及 Windows 行为。
- 输出目标为 ELF64 relocatable object，遵守 SysV AMD64 ABI。
- 保持 I-01、I-02、I-04、I-05、I-10、I-12；IR 不携带平台方言，目标文件仍由外部工具生成。
- freestanding 产物不得引入 Linux syscall、libc、`matum_start` 或其他宿主运行时胶水。
- macOS/Mach-O 后续另立任务；本 ADR 不宣称 macOS 支持。
- 同一主机、同一目标和同一编译器版本的汇编输出保持确定；跨主机/目标格式不要求字节相同。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 扩展 Linux 后端以发射 Tatum 原生 `#` 方言，并由 Linux 平台层调用 `tatum --syntax=tatum -f elf64` | 使用 Tatum 当前原生方言与卫生宏；对象格式与 Linux 工具链一致 | 需补齐 freestanding 发射边界，并把后端的方言模板从 NASM 兼容语法迁移到 Tatum 原生语法 | **建议采纳** |
| B 在 POSIX 主机继续生成 MASM/COFF64 与 Microsoft ABI | 最大限度沿用 Windows freestanding 产物 | 不符合本次选择的 ELF64/SysV Linux 目标；额外引入跨平台 COFF 工具链假设 | 否决 |
| C 调用 Tatum 的 NASM 兼容方言 `--syntax=nasm` 汇编 | 可复用现有普通 Linux 代码路径 | 不满足明确要求的 Tatum 原生 `#` 宏方案；`#macro` 在 NASM 方言下被拒绝 | 否决 |
| D 仅支持 `-S`，不支持目标文件 | 可先验证汇编文本 | 不满足 Linux ELF64 freestanding 目标文件的使用与验收需要 | 否决 |
| E 同时交付 macOS/Mach-O | 一次完成两个 POSIX 主机 | 增加 Mach-O 方言、符号与工具链边界，扩大本次范围 | 延后，另立任务 |

## 决策

1. Linux C11 前端支持现有 `--target=x64-freestanding` 参数；后端生成 Tatum 原生汇编源，使用 `#macro` 等原生元语句，不生成 NASM `%` 预处理语法。`-S` 只写汇编；`-c <asm> -o <object>` 通过 Linux 平台层调用 `tatum --syntax=tatum -f elf64 -o <object> <asm>` 生成 ELF64 relocatable object。
2. freestanding 代码使用 SysV AMD64 调用约定，导出用户指定的 `--entry` 符号；不调用链接器，不注入 Linux 普通目标的 syscall/runtime 支持。
3. 后端输出、目标格式及符号约定允许与 Windows MASM/COFF64 版本不同，但在同一目标平台内保持确定性。NFR-01 与 P-01 明确限定为相同目标平台；I-05 仍要求 stage1/stage2 固定点一致。
4. 只在 C11 前端与 `src/platform/linux/` 落地；不改 L2 自举前端，不实现 macOS/Mach-O。
5. 依本 ADR 修改 FR-20 的平台范围，更新 NFR-03、宪章 Non-goals/P-01、详细设计、追踪矩阵、路线图与风险登记。

## 理由

Linux 普通目标已经选择 `CODEGEN_GAS`，其现有发射文本走 Tatum 的 NASM 兼容方言。Tatum 原生方言提供独立的卫生 `#macro` 展开阶段，并原生支持 `-f elf64`。本方案复用 Tatum 的 ELF64 对象输出能力，但要求后端适配原生方言；不能把 NASM 兼容模式误当成原生 Tatum 方案。

Windows 与 Linux 使用不同方言、对象格式及 ABI 是平台目标的既有差异。确定性应约束同一目标平台的重复编译，而非要求 MASM/COFF64 与 NASM/ELF64 的字节相同；自举固定点仍独立由 I-05 保证。

## 后果

- **正面**：Linux 主机可生成无宿主 OS 运行时的 ELF64 x64 目标文件；Linux 与 Windows 共用语言语义，但保留各自目标 ABI。
- **负面**：Linux 后端需维护原生 Tatum 方言与 freestanding 发射逻辑；Linux 测试需要可用的 Tatum ELF64 汇编器。
- **中性 / 后续义务**：macOS/Mach-O 另开任务；更新 Linux 平台操作与测试说明；重开 RISK-02 的 Linux freestanding 验证部分并保留 macOS 未验证边界。

## TC-0129 实施复核

Linux C11 后端按 SysV AMD64 规则对当前语言类型做八字节分类：INTEGER/SSE 类分别分配 GP/XMM 参数寄存器；聚合值需要的寄存器不能整体满足时回退到栈；超过 16 字节或不可分类的值按内存参数处理。至多 16 字节可直接返回的聚合值使用 `RAX`/`RDX` 与 `XMM0`/`XMM1`，内存类返回使用隐藏 sret 指针。String `{ptr,len}` 按两个 INTEGER 八字节传递。

`tests/freestanding/test_linux.py` 使用 GCC C 驱动验证 Linux 普通目标、freestanding ELF64、同目标汇编确定性，以及 Matum/C 双向调用中的 scalar/SSE/aggregate/String 与栈回退。`extern` struct 按值参数可用并纳入互操作覆盖；`irgen` 仍拒绝 `extern` struct 按值返回（`struct by value is not supported for extern functions`），不属于 TC-0129 扩展范围。Linux 全量语言套件与 macOS/Mach-O 未验证/未实现。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 编译管线单向 | 否 | 仍由 irgen 降级至 backend/platform |
| I-02 IR 平台无关 | 否 | 方言只存在于 backend/platform |
| I-04 外部汇编链接 | 是 | 继续调用外部 Tatum 汇编器，不自写 ELF |
| I-05 自举确定性 | 否 | stage1/stage2 固定点契约不变 |
| I-10 语言与平台契约先有 Accepted ADR | 是 | 本 ADR 获批后才允许实施 |
| I-12 平台隔离 | 是 | Tatum 调用限定于 `src/platform/linux/` |

## 复审触发条件

- Linux freestanding 目标文件出现宿主 syscall、libc 或启动胶水符号；
- 同一 Linux 目标平台重复编译产生不同汇编；
- 需要将 macOS/Mach-O 或 L2 自举前端纳入支持范围；
- Tatum 不再支持本决策所需的 ELF64 输出。

## 关联

- 需求：FR-20、NFR-01、NFR-03
- 前置 ADR：ADR-0006、ADR-0007、ADR-0022
- 文档：`01-charter.md` §3.2/§4、`03-requirements.md` §3/§4、`06-low-level-design.md` §7
- 追踪矩阵：FR-20、NFR-01、NFR-03 行
- 任务卡：TC-0129（Done；Linux SysV AMD64 ABI 定向验证完成）
