---
card_id: TC-0158
title: 修复 BUG-055：L2 expr_type_tag 对 dereference 误判为指针类型
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-32, FR-34]
related_adr: [ADR-0033, ADR-0038, ADR-0048]
related_bug: [BUG-055]
---

# TC-0158 修复 BUG-055：L2 expr_type_tag 对 dereference 误判为指针类型

## 目标

修复 L2 自举前端 `compiler/src/codegen_x64.mtm` 的 `expr_type_tag` 在 `AST_UNARY` 分支未区分
`dereference(...)` 与算术/取反一元表达式、直接把操作数指针类型标签（`TY_PTR`）当作解引用结果类型的缺陷，
使 `match` 臂内直接书写 `dereference(binding.ptr)` / `dereference(field.ptr + i)` 能推断出 pointee 基础类型标签，
与 C11 前端行为一致；`address`/`borrow`/`borrow_mut` 与双重指针解引用仍保持 `TY_PTR`。

## 依据（原文引用）

- FR-32（`docs/03-requirements.md`）：「解引用：显式 `dereference(r)`，作用于 `ref(T)`/`mut ref(T)` 为安全操作，
  作用于 `pointer(...)` 仍须 `unsafe`」；验收口径「C11 与 L2 双前端一致」（原文「双前端一致，固定点复验」）。
- FR-34（`docs/03-requirements.md`）：「每个切片 C11 与 L2 双前端一致 + 根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致」。
- ADR-0033（Accepted，`0033-reference-types.md`）、ADR-0038（Accepted，`0038-result-s2-match.md`）、
  ADR-0048（Accepted，`0048-aggregate-payload-match-and-question-mark.md`）。
- `.ai/bug-log.md` BUG-055 建议修法：统一 `dereference` 字段访问的表达式类型标签按 pointee 基础类型解析，
  补 C11+L2 双前端对拍用例。

## 变更级别与理由

**L2**：改动 L2 前端代码生成器 `compiler/src/codegen_x64.mtm` 的类型标签推断逻辑（跨模块自举编译器源码），
不改 AST/IR 结构、不改语法契约、不改 C11 源码、不触碰 I-01～I-12 不变量；复用既有 ADR-0033 / ADR-0038 / ADR-0048。

## 加载的上下文

- [x] AGENTS.md、docs/03-requirements.md（FR-32、FR-34）
- [x] docs/adr/0033-reference-types.md、0038-result-s2-match.md、0048-aggregate-payload-match-and-question-mark.md（frontmatter `status: Accepted`）
- [x] compiler/src/codegen_x64.mtm（`expr_type_tag`、`expr_base_type_tag`、`expr_ptr_depth`、`expr_pointee_size`、
  `node_base_elem_size`、`match_push_preview`、`match_result_tag`、`match_unify_tag`、`emit_match`、`emit_expr` 的 `dereference` 分支）
- [x] compiler/src/parser.mtm（`dereference` 解析为 `AST_UNARY`，`tok_idx` 指向关键字 `dereference`）
- [x] tests/memory/test.ps1、tests/memory/test_str_slice_checked.mtm、tests/generics/err_match_arm_type.mtm

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`
- `tests/memory/test_deref_match_arm.mtm`（新增）
- `tests/memory/test.ps1`
- `docs/plan/status.md`、`docs/07-traceability.md`（各升一轮 +0.1：`status.md` 0.146→0.147，`07-traceability.md` 0.76→0.77）
- `docs/site/`（`gen_docs_site.py` 派生产物，不入库但门禁比对）
- `.ai/task-cards/TC-0158-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`、`.ai/sessions/**`

## 明确禁止

- 不改 C11 前端与 IR 指令集；不改 `emit_expr` 的 `dereference` 加载宽度/指令生成（除非修复必需且经测试证明）。
- 不放宽或删除既有测试断言（如 `generics/err_match_arm_type` 必须继续编译失败）；不为绕过 L2 缺口改期望输出。
- 不顺手修 BUG-056/057 或浮点指针解引用的 `emit_load_sized` 既有行为；不 `git commit`；不按进程名杀进程。

## 实现要点

1. `expr_type_tag` 的 `AST_UNARY` 分支在 `"address"`/`"borrow"`/`"borrow_mut"` 判断之后、`TK_MINUS` 之前新增
   `"dereference"` 文本分支（与 `emit_expr` 第 5504 行一致按 token 文本判断）：
   - `expr_ptr_depth(cg, np.a) > 1` 时返回 `TY_PTR()`（多重指针解一层仍是指针）；
   - 否则返回 `expr_base_type_tag(cg, np.a)`（pointee 基础类型标签，复用 `volatile_read` 同款点穿逻辑；
     对 `AST_FIELD` 经 `fld_elem_sizes` 取点穿基础元素大小得到整型/字节标签，与整数臂 `match_unify_tag` 正常统一）。
   - `out_sidx` 已由函数入口置 `-1`，`dereference` 标量点穿无需改写；不修改 `node_base_elem_size`
     （其 `np.ptr_depth > 0` 分支本就返回 `elem_tok` 基础元素大小，无误）。

## 测试计划（先于实现填写）

- 新增双前端正例 `memory/test_deref_match_arm`（`tests/memory/test_deref_match_arm.mtm`，`run` 类型）：
  覆盖 `Result(Str, StringError)` 的 `Ok(sub)` 聚合预览绑定内 `dereference(sub.ptr)`（不加 `cast` 直接作臂结果）、
  指针算术字段解引用 `dereference(sub.ptr + 1)`、算术组合、首臂为 `Err`（`i32`）而 `Ok` 臂为 `byte`（含 `0xE4`=228
  高位字节值）、边界空切片（只读 `sub.length` 不解引用空/边界指针）、越界 `Err` 路径不执行解引用返回 `-42`、
  普通局部 `Str`（非 `match` 绑定）字段指针在 `match` 臂内解引用。
- 既有负例保护：`generics/err_match_arm_type`（`bool` 与 `i32` 臂）在 L2 仍须编译失败且诊断匹配。
- 红阶段命令：
  - `.\test.ps1 -Category memory -NoReport`（C11 预期 13/13，证明用例本身在 C11 正确）；
  - `.\test.ps1 -Category memory -Compiler bootstrap\l2_stage3.exe -NoReport`（L2 预期 12/13，新增用例报
    `match arm type mismatch: expected 'pointer', got 'i32'`）。
- 绿阶段命令：重建 L2 后上述两条命令均 13/13，再跑 `.\test.ps1 -Category generics -Compiler bootstrap\l2_stage3.exe -NoReport`
  （含负例复核）、`.\bootstrap.ps1 -NoClean -Mode l2`、`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport`
  （与改前全量 L2 基线同失败集比对，不新增失败）与 `.\verify.ps1`。

## 验收

- [x] 红阶段：L2 `memory` 12/13（新增用例 `test_deref_match_arm` FAIL exit=1，探针诊断为 `match arm type mismatch: expected 'pointer', got 'i32'`），C11 `memory` 13/13
- [x] 绿阶段：C11 与 L2 `memory` 均 13/13；C11 与 L2 `generics` 均 49/49
- [x] `.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0，12 模块固定点一致
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 不新增失败（实测 482/524，42 failed 与改前基线 42 条既有失败逐条相同，仅 `test_deref_match_arm` 由失败转为通过）
- [x] `.\verify.ps1` 全绿（664/664、`VERIFY OK`，三项文档门禁 0 error）；受控文档各升一轮 +0.1 且 `docs/site/` 重建
- [x] BUG-055 置 `Fixed`、本卡回填 Done、写会话交接
- [x] 提示音：完成后由交付回复统一播放一次（用户偏好）

## 需要同步的文档

- [x] `docs/07-traceability.md` FR-34 测试列补 `memory/test_deref_match_arm`（TC-0158 修复 BUG-055），版本 0.76→0.77
- [x] `docs/plan/status.md` §1 记录本轮实测命令与数字，版本 0.146→0.147
- [x] `.ai/bug-log.md` BUG-055 置 `Fixed` 并同步汇总表；`docs/site/` 用 `gen_docs_site.py` 重建（92 页）

## 实际改动 / 偏离项（完成后填写）

**实际改动**

- `compiler/src/codegen_x64.mtm` `expr_type_tag`：`AST_UNARY` 分支新增 `"dereference"` 文本分支，
  `expr_ptr_depth(cg, np.a) > 1` 返回 `TY_PTR()`，否则返回 `expr_base_type_tag(cg, np.a)`；其余行未改。
- 测试：新增 `tests/memory/test_deref_match_arm.mtm`（7 行具体输出断言），`tests/memory/test.ps1` 注册
  `memory/test_deref_match_arm`。
- 台账/文档：`.ai/bug-log.md` BUG-055 `Fixed` 与汇总同步、`docs/plan/status.md` 0.147、`docs/07-traceability.md` 0.77、
  `docs/site/` 重建、本卡与 README、`.ai/sessions/SESSION-20261225-24.md`。

**偏离项 / 剩余风险**

1. 改前 L2 全量基线运行途中加入了新测试注册，故改前基线显示 43 failed（含 `test_deref_match_arm`）；剔除该条后
   基线 42 条既有失败与修复后 42 条失败经脚本比对**集合完全一致**（仅多出 `test_deref_match_arm` 转绿）。
2. `node_base_elem_size` 经核查本就正确处理 `ptr_depth > 0`（取 `elem_tok` 基础元素大小），按最小改动原则未改。
3. `expr_base_type_tag` 对结构体/浮点点穿按元素大小回退标签（既有 `volatile_read` 同口径）；浮点 `dereference`
   的浮点加载指令选择沿用既有 `emit_expr` 行为，不在本卡扩展范围。BUG-056/057 等其他既有缺口未触碰。
