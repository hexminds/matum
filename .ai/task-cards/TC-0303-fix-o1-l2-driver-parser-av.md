---
title: 排查并修复 -O1 下 L2 driver / parser 的 0xC0000005 AV 崩溃及 SSA 校验补强
task_id: TC-0303
status: Done
level: L2
created: 2026-12-31T10:45:00+08:00
whitelist:
  - src/ir/irgen.c
  - src/ir/ssa.c
  - src/backend/x64_ssa.c
  - tests/ir_ssa/test.py
  - .ai/bug-log.md
  - .ai/task-cards/TC-0303-fix-o1-l2-driver-parser-av.md
---

# TC-0303 — 排查并修复 `-O1` 下 L2 `driver` / `parser` 的 `0xC0000005` AV 崩溃

## 1. 背景与目标

`TC-0301`（`8e0f3ba`）修复 `BUG-127`（`lower_logical` 嵌套 `&&`/`||`）后，单模块 `-O0`/`-O1` 混链复测结果：
- `only lexer = O1_fixed` → **`rc=0, len=290`**（已恢复）
- `only driver = O1_fixed` → **`rc=3221225477`（`0xC0000005` AV）**
- `only parser = O1_fixed` → **`rc=3221225477`（`0xC0000005` AV）**
- 完整 `stage1_o1_fixed.exe --tokens hello_ok.mtm` 仍超时。

本卡目标是定位并修复 `driver` 与 `parser` 在 `-O1` 下触发的 AV 崩溃，使 `stage1_o1.exe --tokens hello_ok.mtm` 稳定通过（`rc=0, len=290`），并顺带评估给 `ssa_validate_program` 补齐「未定义/非支配 temp 引用」校验。

## 2. 建议排查步骤

1. 用 `matumc -O0/-O1 --manifest compiler/matum.toml -c ...` 重新导出 12 模块 `.asm` 到 `tests/_test_tmp/`（用完删除）；
2. 对 `driver.asm`（`main.mtm`）与 `parser.asm`（`parser.mtm`）按函数级二分或直接检查 `0xC0000005` 崩溃指令（对比 `-O0` vs `-O1` 汇编）；
3. 发现已入库缺陷须先登记 `BUG-xxx` 至 `.ai/bug-log.md`，修复时单独使用 `fix(...)` 提交并引用 `BUG-xxx`。

## 3. 根因与修复记录（`BUG-149`）

1. **函数级二分定位**：
   - `driver::matum_fn_cmd_append_str`（`rc=3221225477`，`0xC0000005` AV）：`matum_L4621` 读取未初始化栈槽 `dword ptr [rbp -64]`。
   - `parser::matum_fn_parser__parse_mul`（超时）：`matum_L3009` 读取未初始化栈槽 `dword ptr [rbp -112]`。
2. **根因**：与 `BUG-127` 同根，`src/ir/irgen.c` 的 `lower_while` 在 `lower_expr(cx, node->while_cond)` 返回后仍将 `ssa_term_branch` 写进旧 `&sf->blocks[header_idx]` 而非 `cx->ssa_cur`，且实参使用 `ssa_snapshot_values(header_snap, header_count)` 而未按 `entry_snap` 键集对齐。
3. **修复**：
   - `src/ir/irgen.c`：`lower_while` 改用 `ssa_term_branch(cx->ssa_cur, ...)`，用 `ssa_args_for_keys(header_snap, header_count, entry_snap, entry_count)` 对齐块参数，`!ssa_value_valid(ssa_cond)` 时置 `incomplete = 1` 并以常量 `0` 占位。
   - `tests/ir_ssa/test.py`：新增 `ir_ssa/test_opt_o1_while_logical`（`-O1` 运行返回 `460`）。
4. **全仓 `ssa_term_branch`/`ssa_term_jump` 审计**：`src/ir/irgen.c` 共 13 处调用，除 `lower_while` 外，`lower_if` 在 `lower_expr` 之后重取 `head_idx`，其余均写入 `cx->ssa_cur` 或刚进入的已知块。

## 4. 验收标准

1. `stage1_o1.exe --tokens hello_ok.mtm` 返回 `rc=0, len=290`（无超时、无 AV）；
2. 补充最小回归用例至 `tests/ir_ssa/test.py`；
3. `python tools/verify.py` 退出码 `0`。
