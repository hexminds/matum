---
title: 修复 BUG-127：lower_logical 嵌套 &&/|| 时误写 sf->blocks[right_idx] 而非 cx->ssa_cur
task_id: TC-0301
status: Done
level: L2
created: 2026-12-31T10:36:00+08:00
whitelist:
  - src/ir/irgen.c
  - tests/ir_ssa/test.py
  - .ai/bug-log.md
  - .ai/task-cards/TC-0301-fix-bug127-lower-logical-ssa.md
---

# TC-0301 — 修复 `BUG-127`：`lower_logical` 嵌套 `&&`/`||` SSA 双发射缺陷

## 1. 背景与目标

排查 `stage1_o1.exe --tokens` 5s 超时时，通过单模块 `-O0`/`-O1` 混链二分与 `--ssa` 转储定位到 `src/ir/irgen.c:3328`：
`lower_logical` 在 `lower_expr(cx, node->right)` 返回后仍将 `ssa_term_branch` 写入 `&sf->blocks[right_idx]` 而非 `cx->ssa_cur`，导致右侧嵌套 `&&`/`||` 时内层块成为不可达孤儿块、`right_idx` 引用未定义 temp。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `src/ir/irgen.c`：`lower_logical` 终结符改写入 `cx->ssa_cur`；若 `ssa_right_cond` 无效则置 `cx->ssa_func->incomplete = 1` 并以常量 `0` 占位避免非法 SSA。
   - `tests/ir_ssa/test.py`：新增 `ir_ssa/test_opt_o1_nested_logical` 回归用例（覆盖 `(c >= 65 && c <= 90) || (c >= 97 && c <= 122) || c == 95` 在 `-O1` 下对 `'A'`, `'Z'`, `'a'`, `'z'`, `'_'`, `'0'`, `'{'` 的判定）。
   - `.ai/bug-log.md`：登记 `BUG-127` 并于验证后标 `Fixed`。
2. **技术取向**：最小根因修复，与 `lower_if` / `lower_while` 使用 `cx->ssa_cur` 的约定对齐。
3. **兼容性与影响面**：仅修复嵌套 `&&`/`||` 在 `--ssa` / `--ssa-codegen` / `-O1` 下的控制流构建；`-O0` 行为不变。
4. **被否决方案及理由**：
   - 否决「遇到嵌套 `&&`/`||` 直接置 `incomplete = 1` 回退」：嵌套短路条件在真实代码中极为普遍（如 `lexer`/`parser`/`main`），回退会导致 `-O1` 大面积失效。
5. **验证方式与期望值来源**：
   - 重新构建 `matumc` 后，用 `-O1` 重编 `compiler/src/lexer.mtm` / `parser.mtm` / `main.mtm` 并复验 `stage1_o1.exe --tokens hello_ok.mtm`；
   - `python tools/verify.py` 退出码 `0`。
