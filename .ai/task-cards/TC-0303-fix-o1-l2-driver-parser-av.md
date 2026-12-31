---
title: 排查并修复 -O1 下 L2 driver / parser 的 0xC0000005 AV 崩溃及 SSA 校验补强
task_id: TC-0303
status: Ready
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

## 3. 验收标准

1. `stage1_o1.exe --tokens hello_ok.mtm` 返回 `rc=0, len=290`（无超时、无 AV）；
2. 补充最小回归用例至 `tests/ir_ssa/test.py`；
3. `python tools/verify.py` 退出码 `0`。
