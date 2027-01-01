---
card_id: TC-0241
title: NP-11 / ADR-0029 S1：Block-Argument SSA 结构合法性校验器与基础 Lowering
level: L3
status: Done
created: 2026-12-30T01:23:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0241 — NP-11 / ADR-0029 S1：Block-Argument SSA 结构合法性校验器与基础 Lowering

## 1. 目标与背景

按最新开发计划（`docs/plan/next-phase-plan.md` v0.19），**P1（性能第一）** 首要任务为 `NP-11`（`ADR-0029` 已 `Accepted`）。当前 `src/ir/ssa.{h,c}` 仅含数据结构、构造器与 `--ssa` 打印器，缺少：

1. **结构合法性校验器（`ssa_validate_program`）**：无法自动发现块 ID 重复、跳转目标不存在、块参数数量与跳转实参数量不匹配、非法 `SsaValue` 引用等结构性缺陷；
2. **基础 SSA → 线性 IR Lowering（`ssa_lower_to_ir`）**：无法将 Block-Argument SSA 基本块与块参数降级回线性 `IrProgram`。

本卡作为 `NP-11` 的 S1 切片，交付校验器 + 基础 lowering 并将校验器接入 `--ssa` 路径；发现并修复现有 `irgen.c` 双发射中的任何不合法项。不切换默认代码生成主路径，不动 `compiler/src/` 与 `tests/` 既有断言。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ssa.h` / `src/ir/ssa.c`：
     - 新增 `ssa_validate_program(const SsaProgram *p, const char *src_path)`（返回错误数，错误经 `stderr` 输出，格式 `<src_path>: error: ssa: <func>/block<id>: ...`）；
     - 新增 `ssa_lower_to_ir(const SsaProgram *p)`（将 `SsaProgram` 确定性降级为 `IrProgram`，包含块标签生成、边上块参数并行 `IR_MOVE` 传递、`SSA_TERM_JUMP`/`BRANCH`/`RETURN`/`ASM`/`UNREACHABLE` 翻译）。
   - `src/codegen.c`：`codegen_dump_ssa()` 在打印前调用 `ssa_validate_program()`；若返回非 0，置 `g_codegen_error = 1` 并返回失败。
   - `src/ir/irgen.c`：仅修复 `ssa_validate_program()` 在现有 `tests/ir_ssa` 全量 14 条用例及常见结构上暴露出的 SSA 双发射结构性缺陷（如有）。
   - `tests/ir_ssa/test.py` + `tests/ir_ssa/test_ssa_validate_neg.mtm`（如有必要）或新 C 校验/lowering 测试钩子：确保正例校验通过且 `--ssa` 不再吞掉结构错误。
   - `.ai/task-cards/TC-0241-*.md`、`.ai/sessions/`、`.ai/STATUS.md`。

2. **技术取向**
   - **校验器规则**：
     - 每个函数 `block_count >= 1`；
     - 每个函数内 `block->id` 唯一；
     - `SSA_TERM_JUMP` 目标存在且 `jump_arg_count == target->param_count`；
     - `SSA_TERM_BRANCH` `cond.id >= 0`，`then_block`/`else_block` 存在且实参数量分别等于目标 `param_count`；
     - `SSA_TERM_RETURN` 若 `has_ret_value` 则 `ret_value.id >= 0`；
     - 跳转实参中每个 `SsaValue.id >= 0`（禁止未初始化/无效值跨块传递）。
   - **基础 Lowering 规则**（遵循 `I-02` 平台无关）：
     - 为每个 SSA 函数生成 `IrFunc`（`entry` 块参数映射为函数形参名）；
     - 为每个 `SsaBlock` 生成确定性标签 `.ssa_<func>_b<id>`；
     - 跳转边上若 `target->param_count > 0`，先通过临时变量快照保存各实参值（避免并行赋值覆盖，例如 `jump loop(b, a)` 交换两个块参数），再依次 `IR_MOVE` 写入目标块参数对应局部/临时槽；
     - `SSA_TERM_BRANCH` 若两个目标都无块参数，直接发射 `IR_JZ` + `IR_JMP`；若有块参数，为 `then`/`else` 各生成确定性边标签 `.ssa_<func>_e<from>_<to>` 承载边上赋值；
     - 返回新分配的 `IrProgram *`，调用方负责 `ir_free_program()`。

3. **兼容性与影响面**
   - 默认编译路径（未传 `--ssa`）零行为变化、零性能影响；
   - `I-01`～`I-12` 全合规：`src/ir/ssa.{h,c}` 零寄存器名、零汇编助记符、零平台 `#ifdef`；
   - 不修改 `compiler/src/`（`05-high-level-design.md` §3 明确 L2 不实现 `--ssa`），固定点不受影响。

4. **被否决方案及理由**
   - **否决**：在本卡直接重写 `irgen.c` 补齐全部 AST 节点 SSA 发射并立即切换默认后端主路径。
     - **理由**：当前 `SsaValue` 尚未携带 `IrVarKind`/`imm`/`lit_index`/`is_array`/`is_string` 与全局/字面量池，一次切换风险过大，违背 `ADR-0029` 决策 4「受控切片推进」。先落校验器与 lowering 底座，再逐批补齐发射和切换主路径更可控。

5. **验证方式与期望值来源**
   - 改动前基线：`python tools/test.py -c ir_ssa` → `14/14 PASS`。
   - 改动后验证：
     - `python tools/verify.py`（文档/索引门禁 + 构建 + C11 全量并发测试）；
     - `tests/ir_ssa` 全部 14 条用例在 `--ssa` 路径下通过 `ssa_validate_program()` 校验且零报错。

## 3. 验收标准

- [x] `ssa_validate_program()` 实现上述全部结构校验规则，确定性输出错误到 `stderr` 并返回错误数；
- [x] `ssa_lower_to_ir()` 实现 Block-Argument SSA 到 `IrProgram` 的确定性降级（含并行块参数赋值临时快照）；
- [x] `src/codegen.c` `--ssa` 路径接入 `ssa_validate_program()`；
- [x] 校验器首次运行即暴露 `src/ir/irgen.c` 中 `ssa_merge_envs()` 取并集导致分支局部变量泄入 `join` 块参数（`ssa_invalid()` / `id = -1` 传入后继块）的真实缺陷，已修复为取交集；
- [x] 新增回归用例 `tests/ir_ssa/test_ssa_branch_local.mtm` 并通过校验。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案（按 `NP-11 / ADR-0029` S1 推进）。
- 2026-12-30：实现 `ssa_validate_program()` 与 `ssa_lower_to_ir()`，接入 `codegen.c`，修复 `ssa_merge_envs()` 并集泄漏缺陷，新增 `tests/ir_ssa/test_ssa_branch_local.mtm`。
