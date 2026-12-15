---
title: ADR-0022 x64 裸机目标（--target=x64-freestanding）与无运行时契约
adr_id: ADR-0022
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-16
source_of_truth: false
---

# ADR-0022 x64 裸机目标（--target=x64-freestanding）与无运行时契约

## 状态

`Accepted`（2026-12-16 经用户批准，进入 T-18a 实施）。

## 背景

当前 `matumc`（C11 前端与 `compiler/` 自举前端）的 `--target=` 仅支持 `8086-rom`（`src/main.c`），默认 x64 目标假设运行于宿主操作系统之上：
- 前端无条件读取并合并 `src/lib/stdio.mtm` 及其平台依赖（`stdio_win.mtm`、`memory.mtm` 等）；
- `backend_masm.c` 与 `compiler/src/codegen_x64.mtm` 无条件发射 `matum_start`、`ExitProcess`、`GetProcessHeap` / `HeapAlloc` / `HeapReAlloc` / `HeapFree`；
- `win_masm.c` 硬编码调用 `tatum --syntax=masm -f win64` 与 `tatum-link ... -l kernel32` 生成 Windows PE 可执行文件。

因此，使用 `matum` 与 `tatum` 构建无宿主 OS 依赖的 x64 内核或命令行解释器（在 Bochs 中由 16→32→64 引导器加载）时，产物无法脱离 `kernel32.dll` 运行。

## 约束

- 遵守 **I-01 / I-02 / I-12**：IR 层保持平台无关，裸机差异仅存在于前端参数、运行时合并开关与 `backend`/`platform` 层。
- 遵守 **I-04**：目标代码仍经外部汇编器与链接器（`tatum` / `tatum-link`）生成，编译器不直接写出二进制镜像或 ELF/PE 文件。
- 遵守 **I-05**：C11 前端与 `compiler/` 自举前端必须同步支持，且不得破坏 `bootstrap.ps1 -Mode l2` 12 模块固定点。
- 不破坏现有 Windows x64（`win64`）与 `8086-rom` 全部既有测试。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 新增 `--target=x64-freestanding`（及 `--no-runtime`、`--entry <sym>`） | 与现有 `--target=8086-rom` 机制一致；可同时产出供 `tatum` 链接的目标文件或 `-S` 裸机汇编，零宿主符号污染 | 需要双前端同步改造与新增 `tests/freestanding/` 套件 | **采纳** |
| B 仅用 `matumc -S` 后处理脚本剥离 `matum_start` 与 `EXTERN` | 无需改编译器 | 脆弱，无法阻止用户误用宿主 `stdio`/`new`，自举前端无法原生支持 | 否决 |
| C 将 `--target=8086-rom` 扩展为同时生成 16/32/64 混合镜像 | 单一工具产完整磁盘镜像 | 破坏 `8086-rom` 64KB BIOS ROM 语义（ADR-0014/0015），且违背 I-04 | 否决 |

## 决策

1. **CLI 扩展**：
   - 新增 `--target=x64-freestanding`：启用 x64 裸机代码生成模式（隐含 `--no-runtime`）。
   - 新增 `--no-runtime`：跳过预置宿主库 `stdio.mtm` 的读取与 AST 合并。
   - 新增 `--entry <symbol>`（默认 `kernel_main`）：指定裸机入口符号（配合 `-c` / `-S` / `tatum` 使用）。
2. **代码生成边界（`backend_masm.c` 与 `compiler/src/codegen_x64.mtm`）**：
   - 在 `x64-freestanding` 模式下，**禁止**发射 `matum_start`、`ExitProcess`、`GetProcessHeap`、`HeapAlloc`、`HeapReAlloc`、`HeapFree` 及任何 `kernel32` `EXTERN` 声明。
   - 仅发射用户模块的代码段（`.code`）、只读数据与全局数据段（`.data` / `.bss`），以及用户显式声明的 `extern` 符号。
   - 若程序未自定义 `malloc` / `free` 却使用 `new` / `delete` / `String` 等堆分配特性，交由链接阶段报未定义符号或在语义检查阶段给出明确诊断（"freestanding target requires custom allocator or avoid heap allocation"）。
3. **工具链输出形态**：
   - 支持 `-S` 输出纯净 MASM 语法汇编与 `-c` 调用 `tatum --syntax=masm -f win64`（或 `-f elf64`）产出可重定位目标文件，以便与 `tatum` 汇编的引导桩/ISR 跳板（`mbr.asm`、`loader.asm`、`isr.asm`）组合生成裸机内核镜像。
   - 16 位 MBR（`0x7C00`）与 16→32→64 模式切换代码由 `tatum` 汇编提供，不在 Matum 中新增 32 位保护模式后端。

## 理由

- 保持与 `ADR-0014`（`--target=8086-rom`）相同的目标分发架构，最小化对 `irgen` 的侵入。
- `tatum` 已原生支持 `bits 16/32/64` 与 `-f bin` / `-f elf64` / `-f win64`，将多模式引导交给 `tatum` 符合 `I-04` 与 Matum 的系统语言定位。

## 后果

- **正面**：Matum 获得正式、可测试的 x64 OS 内核与裸机开发能力，无需维护脆弱的汇编后处理脚本。
- **负面**：C11 前端与 `compiler/` 自举前端均需维护一套 freestanding 分支，增加测试矩阵维度。
- **中性 / 后续义务**：需新增 `tests/freestanding/` 套件，并同步 `03-requirements.md`、`06-low-level-design.md`、`07-traceability.md` 与 `plan/roadmap.md`（T-18a）。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 管线单向 | 否 | 仅在入口参数与后端发射阶段分支 |
| I-02 IR 平台无关 | 否 | 不修改 `src/ir/` |
| I-04 外部汇编链接 | 否 | 仍通过 `tatum` / `tatum-link` 生成目标文件与镜像 |
| I-05 自举确定性 | 是 | 需验证 C11 与 `compiler/` 双前端对齐及 `l2` 固定点不变 |
| I-12 平台隔离 | 否 | 外部工具调用仍局限在 `src/platform/**` |

## 复审触发条件

- 新增除 Windows x64 / 8086-rom / x64-freestanding 之外的第四个编译目标；
- 决定在 Matum 中引入独立 32 位 x86 后端或内建链接器。

## 关联

- 任务组：`T-18`（M6 裸机与 OS 开发支持）
- 任务卡：`TC-0087`
- 关联 ADR：`ADR-0013`、`ADR-0014`、`ADR-0021`、`ADR-0023`
