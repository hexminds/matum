---
card_id: TC-0128
title: Result 推广 S3：? 错误传播（后缀 ? 运算符、Err 早退与 defer LIFO）
level: L3
status: Confirmed
owner: funnyddq
created: 2026-12-23T16:00:00+08:00
related_fr: [FR-34, FR-13]
related_adr: [ADR-0036, ADR-0038, ADR-0039]
related_task: [TC-0127]
---

# TC-0128 Result 推广 S3：? 错误传播（后缀 ? 运算符、Err 早退与 defer LIFO）

> **状态：Confirmed（立项确认，待实现）**。依据 ADR-0036 决策 3 与 ADR-0039，按 TDD 推进，C11 与 L2 双前端同步。

## 目标

为带负载枚举增加后缀 `?` 运算符，实现「`Ok` 取负载继续、`Err` 按 `defer` LIFO 早退返回」的错误传播；零成本降级为条件分支，无 unwinding、无运行时 helper、不新增 IR 指令。

**本卡不做**：不改 `src/lib/alloc.mtm`（S4）、不做错误码枚举化与全库迁移（S4）、不做闭包/高阶函数/动态分派（ADR-0026）、不支持聚合负载、L2 8086 直出后端不实现（仅诊断）。

## 授权

ADR-0039 已 `Accepted`（2026-12-23，用户选定 S3 并批准按 ADR-0036 既定形态落地，L3）。本卡承接 ADR-0039 决策 1～10。

## 依据（原文引用）

- FR-34：「新增后缀 `?` 运算符做错误传播（`Ok` 取 payload、`Err` 按 `defer` LIFO 早退返回，零成本降级为条件分支，无 unwinding）」；「S3 `?` 传播与 `defer` LIFO（正例 + 非 `Result` 上 `?` `compile_error`）」；「每个切片 C11 与 L2 双前端一致 + 根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致」。
- ADR-0036 决策 3（S3 冻结范围）：新增后缀 `?` 运算符，仅作用于 `Result(T,E)`（按 `Ok`/`Err` 变体名约定识别）；`Ok(v)` 取 `v`；`Err(e)` 执行作用域内已注册 `defer`（LIFO）后早退返回 `Err(e)`；零成本降级为条件分支，无 unwinding、无运行时 helper；`?` 与 `#[must_use]` 正交。
- ADR-0039 决策 1～10：词法 `TOK_QUESTION`/`TK_QUESTION`；后缀表达式解析（`f()?`、`x.field?`）；`Result` 形状识别（变体集恰为 `{Ok, Err}`、各变体 1 个负载）；函数返回类型约束；标量约束；纯控制流降级（读判别位 → 比较 → 读负载 → 早退）；`defer` LIFO 复用 TC-0045 早退 `return` 路径；`#[must_use]` 正交；5 条双前端逐字诊断文案；L2 8086 直出拒绝。
- 不变量：I-02（不新增 IR 指令、无 RTTI）、I-03（语义只解析一次）、I-05（双前端同步 + 固定点）、I-06（正例 + 诊断负例）、NFR-01（确定性）。

## 变更级别与理由

L3：新增后缀运算符 token `?`、新增 AST 节点与表达式的语义/类型规则，双前端同步；属语言行为扩展。

## 加载的上下文（开工前逐项确认）

- [x] AGENTS.md
- [x] ADR-0036、ADR-0038、ADR-0039
- [x] `docs/03-requirements.md` FR-34、`docs/07-traceability.md`
- [x] TC-0127（S2 落地参照：判别位/负载布局读取、隐藏临时槽、绑定表模式）
- [x] TC-0045（`defer` LIFO 早退路径）、TC-0048（`#[must_use]` 丢弃诊断）

## 允许改动的文件（白名单）

- C11 前端：`src/tokens.h`、`src/tokens.c`、`src/lexer.c`、`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/ir/irgen.c`
- L2 自举前端：`compiler/src/tokens.mtm`、`compiler/src/lexer.mtm`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/main.mtm`、`compiler/src/backend_8086.mtm`
- 测试：`tests/generics/`（新增用例与 `test.ps1` 登记）
- 受控文档：`docs/adr/0039-result-s3-question-mark.md`、`docs/adr/README.md`、`docs/00-index.md`、`docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/design/keywords.md`
- 记录：`.ai/task-cards/TC-0128-*.md`、`.ai/bug-log.md`（如有）、`.ai/sessions/`

## 明确禁止

- 不得改 `src/lib/alloc.mtm`、不得做错误码枚举化/全库迁移、不得改 S1/S2 构造/匹配语义与存量 tagless enum 行为。
- 不得新增 IR 指令或改后端 x64/8086 IR 语义。
- 不得削弱既有测试断言。
- 不得未获授权 `git commit`/`git push`/建分支。

## 实现要点

1. **词法**：C11 `TOK_QUESTION` / L2 `TK_QUESTION`，单字符 token；matum 无 `?:`，无词法歧义。
2. **AST**：C11 新增 `AST_QUESTION`（scrutinee 子节点），补齐 free/print/clone_subst；L2 新增 `AST_QUESTION` 常量，补齐 mono clone/walk 与 `ast_kind_name`。
3. **解析**：`postfix ?` 绑定到完整后缀表达式链（`f()?`、`x.field?` 分别按 `(f())?`、`(x.field)?` 解析），优先级高于所有二元运算符；`expr?` 为表达式，可用在 `let` 初始化、赋值右侧、`return`、调用实参、二元表达式等任意表达式位置，类型为 `Ok` 负载类型。
4. **降级（C11 irgen / L2 codegen，纯控制流，不新增 IR）**：求值 scrutinee → 写隐藏临时槽；读偏移 0 的 `i32` 判别位，与 `Err` 变体实际判别值比较；相等读 `Err` 负载、构造返回 `Err(e)`、复用 TC-0045 早退 `return` 路径跑 `defer` LIFO 后跳 epilogue；不等读 `Ok` 负载作为结果值继续。形状校验（变体集恰为 `{Ok, Err}`、各 1 个负载）、函数返回类型约束（非 `Result` 返回 / `E` 不匹配）、标量约束、`defer` 块内禁止——诊断文案按 ADR-0039 决策 9 逐字一致。
5. **L2 8086 直出后端**：遇 `AST_QUESTION` 报 `'?' is not supported on target 8086-rom`。

## 测试计划（先于实现填写）

- **套件**：`tests/generics/` 追加 `test_qmark_*.mtm` / `err_qmark_*.mtm` 并在 `test.ps1` 登记。
- **正例**（`run`）：`Ok` 路径取负载继续、`Err` 路径早退返回 `Err(e)` 且 `defer` LIFO 执行、`?` 嵌套在调用/`return` 中、泛型 `Result(T,E)` 上 `?`、`?` 与 `match` 混用消费、`?` 结果继续参与运算。
- **负例**（`compile_error`）：`err_qmark_non_result`、`err_qmark_non_result_fn`、`err_qmark_err_type_mismatch`、`err_qmark_aggregate_payload`、`err_qmark_in_defer`。
- **红阶段**：`.\\test.ps1 -Category generics -NoReport`，新增正例因无 `?` 支持失败、负例因无目标诊断失败（记录失败数）。
- **绿阶段**：C11 `.\\test.ps1 -Category generics -NoReport`；L2 重建后 `.\\test.ps1 -Category generics -NoReport -Compiler bootstrap\\l2_stage3.exe`；再跑 `.\\verify.ps1 -Bootstrap` 与 `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点。

## 验收

- [x] 红阶段用例失败已记录（命令 + 失败数）：`.\test.ps1 -Category generics -NoReport` 30/38（8 failed，全部为新增 `?` 用例）
- [x] C11 `generics`/`datatypes` 通过（`generics 38/38`、`datatypes 36/36`）
- [x] L2 前端重建后通过（`generics 38/38`、`datatypes 36/36`，双前端诊断逐字一致）
- [x] `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点 12 模块 SHA256 一致
- [x] 受控文档版本 +0.1 一轮 / `doc_version.py --check`、`check_docs.py` 通过（随后复跑 `.\verify.ps1`）

## 需要同步的文档

- [x] `docs/03-requirements.md` FR-34 状态段（S3 落地，`v0.32`）
- [x] `docs/07-traceability.md` FR-34 追踪行（`v0.59`）
- [x] `docs/06-low-level-design.md`（类型/诊断契约登记 `?`，`v0.43`）
- [x] `docs/design/keywords.md` §5 运算符表新增 `?`（非关键字，`v0.7`）
- [x] `docs/00-index.md`（`v0.33`）、`docs/adr/README.md`（`v0.30`）

## 实际改动 / 偏离项（完成后填写）

- **C11 前端**：`src/tokens.{h,c}`、`src/lexer.c`、`src/ast.{h,c}`、`src/parser.c`（补齐 `TYPE_ENUM` 参数/返回值 `struct_name` 保留与 `parse_postfix`）、`src/module.c`、`src/ir/irgen.c`（payload enum `sret` 返回、`enum_is_result_shape`、`question_scrutinee_enum`、`lower_question_expr`，修复 `IR_STORE_IND` 目标/值操作数顺序为 `dst`/`a`）。
- **L2 自举前端**：`compiler/src/{tokens,lexer,ast,parser,main,backend_8086,codegen_x64}.mtm`（补齐 `TK_QUESTION`/`AST_QUESTION`、`fn_payload_enum_ret_idx`、`cur_ret_eidx`、payload enum `sret`、`emit_question`、`emit_lvalue_addr` 对 `AST_QUESTION` 的分发、`mono_clone_node`/`mono_walk_node` 与 8086-rom 显式拒绝）。
- **测试**：`tests/generics/` 新增 3 正例（`test_qmark_basic`、`test_qmark_defer`、`test_qmark_generic`）与 5 负例（`err_qmark_non_result`、`err_qmark_non_result_fn`、`err_qmark_err_type_mismatch`、`err_qmark_aggregate_payload`、`err_qmark_in_defer`）并登记进 `tests/generics/test.ps1`。
- **偏离项**：
  1. 本会话接手时发现远端 Ubuntu 工作区同时存在同号未提交任务 `TC-0128-linux-x64-freestanding.md` / `ADR-0039-linux-x64-freestanding.md`；按用户指令本轮仅处理本地工作，远端工作区未改动，编号冲突待后续合并时重编其一。
  2. 测试夹具中 `show(o: Outcome)` 按值传 payload enum 形参未纳入 ADR-0039 范围，正例改用局部 `let r = ...; println(match r ...)` 验收 `?` 语义，避免无关 ABI 扩面。