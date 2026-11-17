---
card: TC-0015
title: 内联汇编改用 tatum 语法子集（T-14）
level: L2
status: Completed
owner: AI 协作（WorkBuddy）
created: 2026-11-17T18:40:00+08:00
related_requirements: [FR-15, FR-20, NFR-06]
related_adr: [ADR-0013]
related_risks: []
---

# TC-0015 内联汇编改用 tatum 语法子集

## 背景

T-14（2026-11-16 用户指示）：`asm { ... }` 现在是**目标汇编器的原文**——MASM 下 `mov dword ptr [sym], eax`，GAS 下同一符号要写 `[rip + sym]`。同一份 `.mtm` 无法同时喂给两个后端，且 asm 块是唯一不受编译器检查、报错行号还指向 `.asm` 的地方。

设计已写在 `documents/adr/0013-inline-asm-tatum-subset.md`（Proposed）：在 `src/backend/` 解析 tatum 语法的一个明确子集，按 MASM / GAS 两张规则表渲染。

## 前置条件

- **ADR-0013 转 `Accepted`**（I-10：语言行为变更必须先有 Accepted ADR）。**已满足**：2026-11-17 用户批准 T-14，ADR-0013 由 `Proposed` 转 `Accepted`（version 0.2）。

## 目标

1. `asm { }` 的内容按 tatum 语法解析：标签、指令、`//` 与 `/* */` 注释、`;` 作语句分隔符。
2. 操作数：寄存器、立即数、内存 `[base ± disp]` / `[base + index*scale + disp]` / `[sym]` / `[sym ± disp]`，以及显式宽度前缀 `byte|word|dword|qword`。
3. 渲染成 MASM 与 GAS（Intel 语法）两种文本；差异只有「符号内存是否加 `rip +`」与宽度前缀的拼写。
4. 拒绝而不是退回透传：`#` 元语句、数据/段伪指令、`ptr` 关键字、`%reg`、手写 `[rip + ...]`、未闭合注释/方括号、宽度歧义——统一 `文件:行: error: inline asm: <原因>`。
5. 迁移用例与 golden asm，补 5 条 `compile_error`。

## 范围（白名单）

- 新增 `src/backend/inline_asm.c`、`src/backend/inline_asm.h`（解析 + 渲染）
- `src/backend/x64_ir.c`（`IR_ASM` 分支改为调用渲染器）、`src/ir/ir.c`/`ir.h`（`IR_ASM` 若需携带源行号）
- `tests/asm/*.mtm`、`tests/asm/inline_asm.asm`、`tests/asm/test.ps1`、`tests/asm/meta.json`
- `documents/03-requirements.md`（FR-15）、`documents/05-high-level-design.md`、`documents/06-low-level-design.md`（asm 契约与迁移对照表）、`documents/07-traceability.md`、`documents/plan/roadmap.md`、`documents/plan/status.md`
- `.ai/` 本卡与会话记录

不允许改动：`matumc.mtm`（自举前端无 `asm {}` 块，见 ADR-0013 的不变量检查）、`src/lexer.*` 的捕获逻辑（继续按花括号深度捕获原文）、其他套件。

## 风险与规避

| 风险 | 规避 |
| --- | --- |
| 破坏性变更让现有 asm 用例全红 | 先迁移用例再改实现？不——先实现再迁移，保证每条红都有对应解释；迁移后 golden asm 人工比对 MASM 段 |
| 渲染结果与汇编器期望不符（宽度、`ptr`） | 用 `ml64` 实际汇编生成的 `.asm`，不只比文本 |
| 行号换算错位 | 新增 1 条「块内第 3 行」的 `compile_error` 用例锁行号 |
| 与 `src/ir/` 的 I-02 冲突 | 行号只作为整数随 `IR_ASM` 传递，方言规则不出 backend |

## 验收标准

| # | 判据 | 检查方式 |
| --- | --- | --- |
| R1 | 迁移后的 `asm/inline_asm` 在 MASM 下编译运行输出不变 | 套件通过 |
| R2 | 同一份 asm 块在 GAS 下生成的文本可被 `as` 接受（语法层） | `-S` 产物 + GNU as 汇编（沿用 GAP-01 的口径，不声明运行证据） |
| R3 | 5 条 `compile_error` 覆盖 `ptr` 残留、`;` 注释、伪指令、宽度歧义、未闭合块注释 | 套件通过，断言带 `文件名:行:` |
| R4 | 全量不回归（132 + 新增） | `.\test.ps1` |
| R5 | 固定点不变 | `.\bootstrap.ps1 -NoClean`，stage1 = stage2 |
| R6 | 文档一致（FR-15 改写、06 有迁移对照表、07 关联 ADR-0013） | `check_docs` / `doc_version` / `docs_site` |

## 实现记录（2026-11-17T22:15:00+08:00）

| # | 判据 | 结果 |
| --- | --- | --- |
| R1 | 迁移后 `asm/inline_asm` 在 MASM 下输出不变 | 通过：输出 `1234` / `1235`；MASM 段人工比对为 `mov eax, 1234` + `mov dword ptr [matum_g_value], eax` + `add dword ptr [matum_g_value], 1` |
| R2 | 同一份 asm 块在 GAS 下的文本可被 `as` 接受 | 通过（语法层）：用 `src/platform/linux/` 替掉平台层编出临时 `matumc_gas.exe`，`-S` 产物为 `mov dword ptr [rip + matum_g_value], eax`；交 MSYS2 GNU as（binutils 2.47）汇编退出码 0 |
| R3 | 5 条 `compile_error` 覆盖五类拒绝路径 | 通过：`asm/test_inline_asm_ptr`（`:7`）、`_semicolon_comment`（`:6`）、`_directive`（`:6`）、`_ambiguous`（`:7`）、`_block_comment`（`:7`），断言均带 `文件名:行:` |
| R4 | 全量不回归 | 通过：**137/137**、15 套件、退出码 0（`asm` 3→8） |
| R5 | 固定点不变 | 通过：`554DCF9A…21083A`，stage1 = stage2（`matumc.mtm` 未改） |
| R6 | 文档一致 | 通过：`check_docs` 0 / `doc_version` 0（47 份）/ `docs_site` 0（48 页） |

实现要点与偏离：

- **行号用独立字段而非复用 `imm`**：`IrInstr` 新增 `int line`，`irgen` 写 `node->line`。`imm` 已是「偏移/尺寸/scale/元素个数」，再塞行号会让同一字段两义。
- **错误通路单独开**：`x64_emit_had_error()` + `codegen.c` 检查，不让 backend 直接改 `codegen` 的全局状态；诊断仍统一走 `diag_error`。
- **渲染缩进改为固定 4 空格、标签顶格**：解析后语句不再保留源码空白，所以 golden asm 的这 8 行随之变化（`tests/asm/*.asm` 被 `.gitignore` 忽略，只能现生成比对）。
- **ADR-0013 §2 补了一句**：`rip +` 只在内存操作数里**不含寄存器**时加；原文没写清 `[rax + sym]` 这类形态。
- **未做**：助记符白名单（ADR 明确不做）、`#` 元语句、`[rel/abs]`、AVX-512 装饰符——都留在复审触发条件里。

## 收口

- 状态：`Completed`（2026-11-17T22:15:00+08:00）。
- 改动：新增 `src/backend/inline_asm.c/.h`；`src/ir/ir.h`（`IrInstr.line`）、`src/ir/irgen.c`（填行号）、`src/backend/x64_ir.c/.h`（`IR_ASM` 走渲染器 + 错误标志 + 源路径）、`src/codegen.c`（检查发射错误）、`CMakeLists.txt`；用例与文档同步升版。
- 入库：`97ac549 feat(backend)`（26 文件，+1044/−31）+ `b055767` / `739f715` / `c0f1526 docs(status)`。

## 补充轮：正向护栏（2026-11-17T22:45:00+08:00）

主轮留了两条欠账，本轮补齐并把新暴露的问题一起修掉。

| 项 | 结果 |
| --- | --- |
| 正向护栏 | 新增 `asm/inline_asm_features`（`run`，期望 `100/25/30`）：标签 + `jl` 回跳 + `lock` 前缀 + `lea` 后索引寻址 + 符号位移 + `;` 一行两语句 + 块注释 |
| 新增拒绝路径 | `[sym + rcx*4]` / `[rax + sym]` 生成 ADDR32 重定位 → 链接期 `LNK2017`，渲染器改为显式报错并给写法；`asm/inline_asm_symbol_index`（断言 `:8`）锁住 |
| 套件规模 | `asm` 8 → 10；全量 **139/139**、15 套件 |
| 文档 | ADR-0013（0.3）补混用理由；`03` FR-15 验收列两条正向用例 + 6 条拒绝路径；`06` §1.1 拒绝清单与迁移对照表；`07` FR-15 用例列 |
| 固定点 | `554DCF9A…21083A` 未变（未动 `matumc.mtm`） |
| 入库 | `1106253 feat(backend)`（9 文件，+109/−21）+ `638f373 docs(status)` |

遗留（与主轮一致）：GAS 侧仍只有语法层证据（RISK-02 / T-06）；`tests/asm/*.asm` 被 `*.asm` 规则忽略，golden 无法入库。
