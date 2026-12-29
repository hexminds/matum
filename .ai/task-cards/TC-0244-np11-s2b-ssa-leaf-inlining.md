---
card_id: TC-0244
title: NP-11 / ADR-0029 S2b：SSA 单块叶子小函数内联（与常量折叠/DCE 固定点协同）
level: L3
status: Done
created: 2026-12-30T01:40:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0244 — NP-11 / ADR-0029 S2b：SSA 单块叶子小函数内联

## 1. 目标与背景

承接 `TC-0243`（NP-11 S2：常量传播/折叠、分支折叠、不可达块清理、级联 DCE、死块参数消除），继续推进 `NP-11 S2` 中的轻量函数内联能力：

在 Block-Argument SSA 上实现确定性、无 CFG 重写的**单块叶子小函数内联**（`ssa_inline_small_funcs`），并纳入 `ssa_optimize_program()` 固定点循环，使内联后暴露出的常量表达式与死代码能够被后续折叠/DCE 轮次直接消除。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ssa.c`：
     - 新增 `ssa_is_inlinable_leaf()` 与 `ssa_inline_func_calls()`；
     - 在 `ssa_optimize_program()` 固定点循环中，先执行一次内联再执行常量折叠、不可达块清理、DCE 与死块参数消除；
     - 设置单函数内联次数上限（如 16）与指令总数上限（防代码膨胀）。
   - `tests/ir_ssa/test_ssa_constfold_dce.mtm`：将 `side_effect()` 改为带条件分支的双块函数（保留其作为「不可内联外部副作用调用」的保护断言）；
   - `tests/ir_ssa/test_ssa_inline.mtm` + `tests/ir_ssa/test.py`：新增 `NP-11 S2b` 内联专项回归用例，验证：
     - 单块叶子小函数 `add_one(41)` 内联并经固定点折叠为 `ret 42`；
     - 含 `volatile_read` 的单块叶子函数内联后仍保留 `load_ind.volatile`；
     - 多块函数与含递归/调用函数不被内联（保留 `call @...`）。
   - `.ai/task-cards/TC-0244-*.md`、`.ai/sessions/`、`.ai/STATUS.md`。

2. **技术取向**
   - **可内联谓词（保守安全）**：
     - `callee != caller`（禁止自递归）；
     - `callee->block_count == 1`（单基本块，无需拆分控制流）；
     - `callee->blocks[0].term.kind == SSA_TERM_RETURN`（排除 `ASM` / `UNREACHABLE`）；
     - `callee->blocks[0].instr_count <= 6`（小函数阈值，避免膨胀）；
     - 指令不含 `IR_CALL`（仅叶子）、`IR_LOCAL_DECL`、`IR_NEW`、`IR_DELETE`、`IR_FENCE`、`IR_ASM`；
     - `call->arg_count == callee->blocks[0].param_count`；
     - 若 `call->has_result`，要求 `callee->blocks[0].term.has_ret_value`。
   - **克隆与重映射**：
     - 建立 `id_map` 并将 `callee` entry 参数映射到调用实参；
     - 为每条克隆指令的结果分配新 `SsaValue.id` 与 `%tN` 展示名；
     - 保持 `flags`、`imm`、`text`、`type`、`line` 完整复制；
     - 在末尾补一条 `IR_MOVE` 将重映射后的返回值写入 `call->result`（若无返回值则直接省略）。
   - **合规**：`src/ir/ssa.c` 零寄存器名、零汇编助记符、零平台 `#ifdef`（`I-02`）；遍历顺序确定（`NFR-01`）。

3. **兼容性与影响面**
   - 默认编译路径与 `--ssa` 输出零变化；
   - 仅影响 `--ssa-opt` 及后续接入 `ssa_optimize_program()` 的路径；
   - 不修改 `compiler/src/`，固定点不受影响。

4. **被否决方案及理由**
   - **否决**：在本卡实现多基本块任意 CFG 内联与过程间调用图拓扑排序。
     - **理由**：需要拆分调用块、重编号目标块、处理多 `return` 汇合，复杂度显著上升；单块叶子小函数内联零 CFG 重写、零递归风险，且已能覆盖访问器/算术包装函数与常量折叠联动的主要收益。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release && python tools/test.py -c ir_ssa` → `17/17 PASS`；
   - `python tools/gen_ai_index.py && python tools/verify.py --gates-only` → `VERIFY OK（gates-only）`。

## 3. 验收标准

- [x] 单块叶子小函数被确定性内联，并与常量折叠/DCE 联动（`add_one(41)` → `ret 42`，进一步在 `main()` 中折叠为 `+ 42, %t3323`）；
- [x] 含 `volatile_read` 的叶子函数内联后副作用指令保留；
- [x] 多块函数、非叶子函数、自递归函数不被内联；
- [x] 优化前后均通过 `ssa_validate_program()` 与 `ssa_lower_to_ir()` 往返校验；
- [x] `tests/ir_ssa` 17/17 PASS。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案。
- 2026-12-30：实现 `ssa_inline_func_calls()` 并补充整数 `IR_CAST` 常量折叠与 `IR_MOVE.text` 同步，`tests/ir_ssa` 17/17 PASS（`4.5s`）。
