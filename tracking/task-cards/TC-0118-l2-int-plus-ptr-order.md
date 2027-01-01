---
card_id: TC-0118
title: 修复 L2 前端 int + pointer/array 操作数顺序按右侧指针缩放（BUG-026）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-21T23:24:00+08:00
related_fr: [FR-33, FR-08]
related_adr: []
related_task: [T-19]
---

# TC-0118 修复 L2 `int + pointer/array` 缩放（BUG-026）

## 目标

修复 BUG-026：L2 自举前端 `codegen_x64.mtm` 的 `AST_BINARY` 指针算术只按左操作数判断指针，`p_scale` 取 `expr_pointee_size(np.a)` 后无条件对右操作数 `np.b` 乘缩放。当指针/数组在右侧（`int + pointer`、`int + array`）时右侧指针被错误放大，左侧整数未缩放；与 C11 前端「只缩放整数侧」不一致（违背 I-05）。

具体：

1. `i + p`、`i + a`（局部/全局 `i32` 数组、`pointer(i32)`）按 4 缩放整数侧，结果与 C11 一致。
2. 右侧指针指向 `i64`（局部/全局 `i64[3]`、`pointer(i64)`）时按 8 缩放。
3. `(i + p) - p` 指针差仍按指针元素大小求商；`int - pointer` 不属于 C11 支持契约，本卡不处理。
4. `u32 + pointer/array` 不截断 64 位指针结果。
5. `int + pointer` 参与后续指针差时，`expr_pointee_base_size` / `expr_base_type_tag` 选择指针一侧而非固定取 `np.a`。

**本卡不做**：不改 C11 前端；不改 IR/后端与调用约定；不补 `int - pointer` 诊断；不改 `promote_int_type`；不改受控文档。

## 授权

用户 `2026-12-21T23:19:09+08:00` 指令「继续修复」，承接上一回合对 BUG-026 的下一步建议，授权按缺陷台账修法开工。

## 依据

- `.ai/bug-log.md` BUG-026（Open，低～中，L2 `int + pointer/array` 操作数顺序缩放）。
- I-05：C11 前端与 L2 自举前端必须同口径；I-06：正例断言具体值。
- `docs/03-requirements.md` FR-08：指针算术按元素大小缩放、同类型指针相减得 `isize`（C11 `src/ir/irgen.c` 2019–2094 为语义基线）。

## 加载的上下文

- [x] `AGENTS.md`、`.ai/bug-log.md` BUG-026
- [x] `compiler/src/codegen_x64.mtm`：`expr_ptr_depth`、`expr_pointee_base_size`、`expr_base_type_tag`、`expr_pointee_size`、`AST_BINARY` 发射分支（3675–3790 附近）
- [x] `src/ir/irgen.c` 2019–2094（C11 指针算术语义基线）
- [x] `tests/arrays/test.ps1` 与既有指针用例
- [x] `.ai/task-cards/TC-0117-l2-array-ptr-arith-scale.md`（同类缺陷修复卡格式）

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（`AST_BINARY` 缩放分支与发射；`expr_pointee_base_size`/`expr_base_type_tag` 的指针侧选择）
- `tests/arrays/`（新增 `test_ptr_arith_order.mtm`、`test.ps1` 登记）
- `.ai/bug-log.md`（BUG-026 Open → Fixed、汇总表同步）
- `.ai/task-cards/TC-0118-*.md`（本卡）
- `.ai/sessions/SESSION-20261221-05.md`（本轮交接）

**禁止**：改 `src/` C11 前端；改 IR/后端/调用约定；削弱既有测试；提交/推送（本轮用户未授权版本控制写）。

## 实现要点

1. `AST_BINARY` 计算 `p_scale` 时记录缩放侧：`scale_a`（右侧指针，`opk == +`）或 `scale_b`（左侧指针 +/指针 - 整数）；指针差保持 `is_ptr_diff = 1` 且两侧都不缩放，结果事后按 `p_scale` 求商。
2. 发射顺序：`emit_expr(a)` → `scale_a > 1` 时 `imul rax, scale_a` → `push rax` → `emit_expr(b)` → `scale_b > 1` 时 `imul rax, scale_b` → `mov rcx, rax; pop rax`。
3. `u32` 结果零扩展条件加 `ptr_db == 0`，避免 `u32 + pointer` 把指针截成 32 位。
4. `expr_pointee_base_size` / `expr_base_type_tag` 遇到 `AST_BINARY` 时先看 `expr_ptr_depth(np.a) > 0`，否则看 `np.b`，最后回落 `np.a`（保证 `(i + p) - p` 取到指针侧的元素大小）。

## 测试计划（先于实现填写）

- 新增 `tests/arrays/test_ptr_arith_order.mtm`（run）：局部/全局 `i32[4]` 与 `pointer(i32)` 的 `i + x`，局部/全局 `i64[3]` 与 `pointer(i64)` 的 `i + x`，`(i + q) - q` 指针差，`u32 + pointer` 不截断；逐行断言具体值。
- `tests/arrays/test.ps1` 登记新用例，期望输出 `3 / 3 / 30 / 30 / 9 / 9 / 2 / 300 / 300 / 2 / 3`。
- 红阶段命令与预期失败：`.\test.ps1 -Category arrays -NoReport -Compiler .\bootstrap\l2_stage3.exe`（修复前 L2 新用例失败，arrays 6/7）；C11 同套件 7/7。
- 绿阶段命令与预期：同命令 arrays 7/7；`.\verify.ps1` 全绿；`.\test.ps1 -NoReport -Compiler .\bootstrap\l2_stage3.exe` 无新增失败；L2 bootstrap 固定点 12 模块一致。

## 验收

- [x] 红阶段：先写用例并看到 L2 失败（2026-12-21T23:25+08:00）
  - 命令：`.\test.ps1 -Category arrays -NoReport -Compiler .\bootstrap\l2_stage3.exe` → `arrays 6/7 (1 failed)`，新用例 `arrays/test_ptr_arith_order FAIL`；
  - `l2_stage3.exe tests/arrays/test_ptr_arith_order.mtm -o .tmp_test/bug026_l2_before.exe` 输出：`131072 131072 1310720 1310720 0 0 0 0 0 0 131072`；
  - C11 `build\matumc.exe` 同用例通过（arrays 7/7），期望输出 `3 3 30 30 9 9 2 300 300 2 3`。
- [x] 绿阶段：重建 L2 后 `.\test.ps1 -Category arrays -NoReport -Compiler .\bootstrap\l2_stage3.exe` → arrays 7/7；C11 同套件 7/7；L2 输出与期望逐行一致。
- [x] `.\verify.ps1` 全绿：`VERIFY OK`，C11 全量 **469/469**；文档门禁 `check_docs` 0 error / 0 warning、`doc_version` 0 error（74 份）、`docs_site` 0 error。
- [x] `bootstrap` 固定点：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → `native L2 bootstrap OK (12 modules)`，stage2/stage3 模块 0–11 SHA256 逐一相等；module 5（codegen）SHA256 `5E64B7D8A16DBD033509EC3726AD415F583369622297E6DCCCE5F0598E83B672`。
- [x] L2 全量回归：`.\test.ps1 -NoReport -Compiler .\bootstrap\l2_stage3.exe` → **408/427**（19 条失败均为既有 L2 固有差异：`ir_ssa` 14、`functions` 3、`basics/scope_token_lex` 1、`limits/test_many_symbols` 1；新增 arrays 用例通过，无新增失败）。
- [x] 双前端同口径：新用例在 C11 与 L2（`l2_stage3.exe`）均 7/7、输出一致。
- [x] BUG-026 状态 `Open → Fixed`，汇总表同步。
- [x] 提示音：done（文字汇报）。
- [x] DoD 任务级清单全部勾选。

## 需要同步的文档

- 无受控文档改动：本卡修复 L2 对既有语言契约（I-05 C11/L2 同口径、FR-08 指针算术）的偏离，未新增/变更需求或公开契约，`docs/` 不升版。
- `.ai/bug-log.md`：BUG-026 Fixed、汇总表。
- `.ai/sessions/SESSION-20261221-05.md`：本轮交接。

## 完成记录

- **完成时间**：`2026-12-21T23:27:12+08:00`
- **改动**：`compiler/src/codegen_x64.mtm`：`AST_BINARY` 用 `scale_a`/`scale_b` 区分缩放侧（右指针 `+` 缩放左整数、左指针 `+`/`-` 缩放右整数、指针差不缩放改为事后求商）；`u32` 零扩展加 `ptr_db == 0`；`expr_pointee_base_size`/`expr_base_type_tag` 的 `AST_BINARY` 分支选择指针侧。新增 `tests/arrays/test_ptr_arith_order.mtm` + `tests/arrays/test.ps1` 登记。
- **验证**：arrays C11/L2 双端 7/7；`verify.ps1` VERIFY OK 469/469；L2 固定点 12 模块一致；L2 全量 408/427（19 条既有失败，无新增）。
- **范围外未改**：`int - pointer`（C11 报不支持，L2 仍不诊断）；未改 C11/IR/后端。
- **状态**：TC-0118 Confirmed（完成记录 Completed）；BUG-026 Fixed。未提交（本轮未授权版本控制写）。
