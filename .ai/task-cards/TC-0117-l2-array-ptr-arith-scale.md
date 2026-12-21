---
card_id: TC-0117
title: 修复 L2 前端数组名与全局指针的 + 指针算术不按元素大小缩放（BUG-025）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-21
related_fr: [FR-33]
related_adr: [ADR-0035]
related_task: [T-19]
---

# TC-0117 修复 L2 指针算术缩放（BUG-025）

## 目标

修复 BUG-025：L2 自举前端 `codegen_x64.mtm` 的 `expr_ptr_depth` 对 `AST_IDENT` 只返回 `loc_ptr_depth`，未把局部/全局数组按 decay 视为 `ptr_depth + 1`；同时全局表完全没有 `ptr_depth` 记录（`glob_is_arr` 已有但不够），导致 `AST_BINARY` 的指针算术 `p_scale` 取 1，数组名与全局指针做 `+`/`-` 时按字节偏移而非元素大小寻址，与 C11 前端不一致（违背 I-05）。

具体：

1. 局部数组 `a: i32[4]` 的 `dereference(a + i)` 须按元素大小 4 缩放，与 C11 输出一致。
2. 全局数组 `g_arr: i32[4]` 的 `dereference(g_arr + i)` 同样按元素大小缩放；`g_big: i64[3]` 按 8 缩放。
3. 全局标量指针 `g_ptr: pointer(i32)` 的 `g_ptr + i` 与局部指针变量同口径；全局/局部的指针差 `(p + n) - p == n` 保持一致。
4. 在 `CodegenCtx` 增加 `glob_ptr_depth` 并在全局注册处写入 `cp.ptr_depth`；`expr_ptr_depth` 的 `AST_IDENT`/`AST_INDEX`/取址分支同步处理局部与全局数组/指针。
5. 双前端固定点（12 模块 SHA256）保持一致。

**本卡不做**：不改 C11 前端（其行为正确）；不改 IR/后端与调用约定；不修 `int + pointer` 操作数顺序问题（本卡探针发现，另记 BUG-026）；不改 `expr_is_array_arg`/重载规则；不扩大为全局数组元素 stride 的其它审计。

## 授权

用户 `2026-12-21T23:07:45+08:00` 指令「修复BUG-025」，授权本卡按缺陷台账建议修法开工。

## 依据

- `.ai/bug-log.md` BUG-025（Open，高，L2 前端数组名指针算术不缩放；TC-0116 实现 trait 时发现并记录）。
- I-05：C11 前端与 L2 自举前端必须同口径；I-06：正例断言具体值。
- 语言/设计契约以 C11 前端既有语义为准；本卡为缺陷修复，不改受控文档。

## 加载的上下文

- [x] `AGENTS.md`、`.ai/bug-log.md` BUG-025
- [x] `compiler/src/codegen_x64.mtm`：`CodegenCtx` 字段（401-509）、`expr_ptr_depth`（1768-1815）、`expr_pointee_base_size`（1817-1857）、`expr_pointee_size`（1859-1862）、`AST_BINARY` 指针算术缩放（3675-3767）、全局注册（7386-7428）
- [x] `compiler/src/parser.mtm`：`parse_type_into` 数组/`pointer(T)` 的 `ptr_depth`/`arr_len` 写法（230-410）
- [x] `tests/arrays/` 既有数组/指针用例与 `test.ps1`
- [x] `.ai/task-cards/TC-0113-l2-fnptr-composite-param.md`（同类 L2 缺陷修复卡格式）

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（主修：`glob_ptr_depth` 字段/分配/释放/注册 + `expr_ptr_depth` 三处分支）
- `tests/arrays/`（新增 `test_ptr_arith_arrays.mtm`、`test.ps1` 登记）
- `.ai/bug-log.md`（BUG-025 Open → Fixed、汇总表同步、BUG-026 新记 Open）
- `.ai/task-cards/TC-0117-*.md`（本卡）
- `.ai/sessions/SESSION-20261221-04.md`（本轮交接）

**禁止**：改 `src/` C11 前端；改 IR/后端/调用约定；削弱既有测试；提交/推送（本轮用户未授权版本控制写）。

## 实现要点

1. `CodegenCtx` 于 `glob_is_arr` 后增 `glob_ptr_depth: pointer(i32)`；`emit_unit_mod` 中 8192*4 分配、对应 `defer free`、全局 `AST_VAR_DECL` 注册时写入 `cp.ptr_depth`。
2. `expr_ptr_depth` 的 `AST_IDENT` 分支：
   - 局部符号：`loc_is_arr != 0` 返回 `loc_ptr_depth + 1`（数组 decay），否则返回 `loc_ptr_depth`；
   - 全局符号：查 `find_global_idx`，`glob_is_arr != 0` 返回 `glob_ptr_depth + 1`，否则返回 `glob_ptr_depth`。
3. `AST_INDEX` 分支补全局基址：数组返回 `glob_ptr_depth`（元素自身深度），指针且深度 >0 返回 `glob_ptr_depth - 1`，与局部既有逻辑同构。
4. `AST_UNARY` 取址（`address`/`borrow`/`borrow_mut`）分支补全局标识符：返回 `glob_ptr_depth + 1`，与局部一致。
5. 保持 `expr_pointee_size` 不变（`expr_ptr_depth > 1` → 8，否则 `glob_elem_sizes` 已含 i32=4 / i64=8）。

## 测试计划（先于实现填写）

- 新增 `tests/arrays/test_ptr_arith_arrays.mtm`（run）：局部 `i32[4]` 的 `a + i` 循环、全局 `i32[4]` 的 `g_arr + i` 循环、局部指针 `p + 3`、全局指针 `g_ptr + 3`、全局数组指针差 `(g_arr + 3) - g_arr`、全局 `i64[3]` 的 `g_big + 2`；断言逐行具体输出。
- `tests/arrays/test.ps1` 登记新用例，期望输出 `1..4 / 11..44 / 4 / 44 / 3 / 300`。
- 红阶段命令与预期失败：`.\test.ps1 -Category arrays -NoReport -Compiler .\bootstrap\l2_stage3.exe`（修复前 L2 新用例失败，arrays 5/6）。
- 绿阶段命令与预期：同命令 arrays 6/6；`.\test.ps1 -NoReport -Compiler .\bootstrap\l2_stage3.exe` 全量无新增失败；`.\verify.ps1` C11 全量全绿；L2 bootstrap 固定点 12 模块一致。

## 验收

- [x] 红阶段：先写用例并看到 L2 失败（2026-12-21T23:12+08:00）
  - 命令：`.\test.ps1 -Category arrays -NoReport -Compiler .\bootstrap\l2_stage3.exe` → `arrays 5/6 (1 failed)`，新用例 `arrays/test_ptr_arith_arrays FAIL`；
  - `l2_stage3.exe tests/arrays/test_ptr_arith_arrays.mtm -o .tmp_test/bug025_l2_before.exe` 运行输出：`1 33554432 131072 512 11 369098752 1441792 5632 4 5632 3 56294995342131200`；
  - C11 `build\matumc.exe` 对同一用例通过（arrays 6/6），期望输出 `1 2 3 4 11 22 33 44 4 44 3 300`。
- [x] 绿阶段：修复后 `.\test.ps1 -Category arrays -NoReport -Compiler .\bootstrap\l2_stage3.exe` → arrays 6/6；C11 同套件 6/6；修复后 L2 输出与期望逐行一致。
- [x] `.\verify.ps1` 全绿：`VERIFY OK`，C11 全量 **468/468**；文档门禁 `check_docs` 0 error / 0 warning、`doc_version` 0 error（74 份）、`docs_site` 0 error。
- [x] `bootstrap` 固定点：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → `native L2 bootstrap OK (12 modules)`，module 0–11 `l2_stage2.exe_*.asm` 与 `l2_stage3.exe_*.asm` SHA256 逐一相等；module 5（codegen）SHA256 `EE4331FB6A0C6A3F528B753115576BB1B1DB3731364BFF1CE93B01026E3A6246`。
- [x] L2 全量回归：`.\test.ps1 -NoReport -Compiler .\bootstrap\l2_stage3.exe` → **407/426**（19 条失败均为既有 L2 固有差异：`ir_ssa` 14、`functions` 3、`basics/scope_token_lex` 1、`limits/test_many_symbols` 1；新增 arrays 用例通过，无新增失败）。
- [x] 双前端同口径：新用例在 C11 与 L2（`l2_stage3.exe`）均 6/6、输出一致。
- [x] BUG-025 状态 `Open → Fixed`，汇总表同步；新发现 BUG-026（`int + pointer`）记 Open 未修。
- [x] 提示音：done（文字汇报）。
- [x] DoD 任务级清单全部勾选。

## 需要同步的文档

- 无受控文档改动：本卡修复 L2 前端对既有语言契约（I-05 C11/L2 同口径）的偏离，未新增/变更需求或公开契约，`docs/` 不升版。
- `.ai/bug-log.md`：BUG-025 Fixed、BUG-026 Open、汇总表。
- `.ai/sessions/SESSION-20261221-04.md`：本轮交接。

## 完成记录

- **完成时间**：`2026-12-21T23:18:00+08:00`
- **改动**：`compiler/src/codegen_x64.mtm` 新增 `glob_ptr_depth` 并注册 `cp.ptr_depth`；`expr_ptr_depth` 的 `AST_IDENT` 按 `loc_is_arr`/`glob_is_arr` 做 decay（`+1`），`AST_INDEX` 与取址分支补全局分支。`tests/arrays/test_ptr_arith_arrays.mtm` + `tests/arrays/test.ps1`。
- **验证**：arrays C11/L2 双端 6/6；`verify.ps1` VERIFY OK 468/468；L2 固定点 12 模块一致；L2 全量 407/426（19 条既有失败，无新增）。
- **偏离项**：超出 BUG-025 原文最小范围的两点：一是顺带修复全局标量指针 `glob_ptr_depth`（与全局数组共用同一缺失字段，属同一根因）；二是 `AST_INDEX`/取址分支补了全局对称逻辑，避免同一字段半实现。未改契约、未改 C11。
- **新发现**：BUG-026 L2 对 `int + pointer`/`int + array` 操作数顺序仍错误缩放右侧指针（C11 输出 `30 30`，L2 输出 `1310720 1310720`）；属既有通用指针算术缺陷，已记账未修。
- **状态**：TC-0117 Confirmed（完成记录 Completed）；BUG-025 Fixed。未提交（本轮未授权版本控制写）。
