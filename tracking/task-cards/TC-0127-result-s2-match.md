---
card_id: TC-0127
title: Result 推广 S2：match 模式匹配（变体解构、绑定与穷尽性检查）
level: L3
status: Done
owner: funnyddq
created: 2026-12-23T14:00:00+08:00
related_fr: [FR-34, FR-12]
related_adr: [ADR-0036, ADR-0037, ADR-0038]
related_task: [TC-0126]
---

# TC-0127 Result 推广 S2：match 模式匹配（变体解构、绑定与穷尽性检查）

> **状态：In Progress**。依据 ADR-0036 决策 2 与 ADR-0038，按 TDD 推进，C11 与 L2 双前端同步。

## 目标

为带负载枚举增加 `match` 表达式：`match <enum-var> { <Variant>(<bind>...)? => <expr>, _, ... }`，支持变体模式、可选负载绑定、`_` 通配与穷尽性检查；纯降级到既有 IR/汇编分支，不新增 IR 指令、无 RTTI/堆。

**本卡不做**：不改 `src/lib/alloc.mtm`（S4）、不实现 `?`（S3）、不做闭包/高阶函数/动态分派、不支持聚合负载绑定/聚合结果、不支持嵌套模式/guard/块臂、不做 L2 8086 直出后端实现（仅诊断）。

## 授权

ADR-0038 已 `Accepted`（2026-12-23，用户选定 S2 并批准按 ADR-0036 既定形态落地，L3）。本卡承接 ADR-0038 决策 1～8。

## 依据（原文引用）

- ADR-0036 决策 2（S2 冻结范围）：`match <expr> { <Variant>(<bind>)? => <expr>, _ => <expr> }`，`match` 关键字、变体模式、可选绑定、通配 `_`、穷尽性检查（缺变体且无 `_` → `compile_error`）；纯 irgen 降级、无闭包/高阶/动态分派。
- ADR-0037：带负载枚举布局（判别位偏移 0，负载联合 `payload_offset`/对齐递增）；S1 不提供负载读取，负载由 S2 消费。
- I-05（双前端同步 + 固定点）、I-06（正例 + 诊断负例）、I-03（语义只解析一次）。

## 变更级别与理由

L3：新增语言关键字 `match` 与运算符 `=>`、新增 AST 节点与表达式的语义/类型规则，双前端同步；属于语言行为扩展。

## 允许改动的文件（白名单）

- C11 前端：`src/tokens.h`、`src/tokens.c`、`src/lexer.c`、`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/ir/irgen.c`
- L2 自举前端：`compiler/src/tokens.mtm`、`compiler/src/lexer.mtm`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/main.mtm`、`compiler/src/backend_8086.mtm`
- 测试：`tests/generics/`（新增用例与 `test.ps1` 登记）
- 受控文档：`docs/adr/0038-result-s2-match.md`、`docs/adr/README.md`、`docs/00-index.md`、`docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/design/keywords.md`、`docs/design/design.md`
- 记录：`.ai/task-cards/TC-0127-*.md`、`.ai/bug-log.md`（如有）、`.ai/sessions/`

## 明确禁止

- 不得改 `src/lib/alloc.mtm`、不得实现 `?`、不得改 S1 构造/布局语义与存量 tagless enum 行为。
- 不得新增 IR 指令或改后端 x64/8086 IR 语义。
- 不得削弱既有测试断言。
- 不得未获授权 `git commit`/`git push`/建分支。

## 实现要点

1. **词法**：C11 `TOK_MATCH`/`TOK_FATARROW`，L2 `is_keyword_span` 加 `match`、`TK_FATARROW`，lexer 识别 `=>`；L2 codegen 冲突局部变量 `match` 改名。
2. **AST**：C11 新增 `AST_MATCH`/`AST_MATCH_ARM`（scrutinee、arms、arm 变体名/绑定名列表/臂表达式），补齐 free/print/clone_subst/module rewrite；L2 新增 `AST_MATCH`/`AST_MATCH_ARM` 常量，a=scrutinee、子链=arms、arm.a=臂表达式、arm 子链=绑定 `AST_IDENT`，补齐 mono clone/walk 与 `ast_kind_name`。
3. **解析**：C11/L2 在 `parse_primary` 支持 `match` 表达式，解析臂与 `=>`；C11 `parse_stmt` 增加 `TOK_MATCH` 语句（`;` 结束）；空 match 报诊断。
4. **降级（C11 irgen / L2 codegen）**：
   - 校验 scrutinee 为枚举变量（`expr_enum_idx` / 局部/全局枚举表），读判别位，按臂顺序比较判别值分支；
   - 变体臂绑定：按负载布局从 scrutinee 读取标量负载到唯一隐藏局部，绑定名在臂内可见（C11 绑定表 / L2 `find_local_idx` 绑定表），臂结束弹出；
   - 臂表达式求值并按公共结果类型写入隐藏结果槽，跳结束；结束后载入结果（整数/指针 rax，浮点 xmm0）；
   - 校验：未知变体、重复臂、绑定个数/重名、通配位置/绑定、聚合负载、穷尽性、空 match、标量结果、臂类型不一致（诊断文案按 ADR-0038 决策 7 逐字一致）。
   - C11 与 L2 均不做 SSA 双发射。
5. **L2 8086 直出后端**：遇到 `AST_MATCH` 报 `match is not supported on target 8086-rom`。

## 测试计划（先于实现）

- **套件**：`tests/generics/` 追加 `test_match_*.mtm` / `err_match_*.mtm` 并在 `test.ps1` 登记。
- **正例**（`run`）：
  - `test_match_result`：`Result(i32, i32)` 风格带负载枚举，`Ok(v) => v + 1`、`Err(e) => e - 1`；多种构造结果不同。
  - `test_match_multi_payload`：多负载变体 `Line(a, b)` 绑定与忽略绑定 `_`；通配 `_` 臂。
  - `test_match_tagless`：tagless 枚举穷尽匹配（无 `_`）。
  - `test_match_generic`：泛型 `Option(i32)` 带负载匹配，含嵌套在 `let`/`return`/调用实参中的 match，以及整数臂类型对齐（i64 臂 + i32 字面量臂）。
- **负例**（`compile_error`）：`err_match_nonexhaustive`、`err_match_unknown_variant`、`err_match_duplicate_arm`、`err_match_bind_count`、`err_match_non_enum`、`err_match_wildcard_last`、`err_match_dup_binding`、`err_match_aggregate_payload`、`err_match_arm_type`、`err_match_empty`。
- **红阶段**：`.\\test.ps1 -Category generics -NoReport`，新增正例因无 `match` 支持失败、负例因无目标诊断失败（记录失败数）。
- **绿阶段**：C11 `.\\test.ps1 -Category generics -NoReport`；L2 重建后 `.\\test.ps1 -Category generics -NoReport -Compiler bootstrap\\l2_stage3.exe`；再跑 `.\verify.ps1 -Bootstrap` 与 `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点。

## 验收

- [x] 红阶段用例失败已记录（C11 `generics 16/30`，14 条新增用例失败）
- [x] C11 `generics` 30/30、`datatypes` 36/36 通过（新增 match 用例通过）
- [x] L2 前端重建后 `generics` 30/30 通过（双前端诊断逐字一致）
- [x] `verify.ps1 -Bootstrap` 通过（沙箱内使用 `tatum/build/bin/Release` 新二进制（设 `MATUM_TATUM`/`MATUM_TATUM_LINK`）：C11 **497/504**、L2 `-SkipRom8086` **426/433**，仅 7 条 `git/*` 因沙箱限制失败；用户已在非沙箱终端复跑 `test.ps1 -Category git -NoReport` **8/8 通过**，合并判定全量通过）
- [x] `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致（模块 5 SHA256 `59039F67161D2452154273FE6508CE4FFDF6FC4F6EE537DF872F157AA1CEDEA5`）
- [x] 受控文档版本 +0.1 / 新 ADR 0.1 / `doc_version.py --check`、`check_docs.py`、`gen_docs_site.py --check` 通过
- [x] `.ai/sessions/` 交接、提示音 attention

## 实际改动 / 偏离项

- **C11 前端**：`src/tokens.h`、`src/tokens.c`、`src/lexer.c`（`TOK_MATCH` / `TOK_FATARROW` / `match` 关键字与 `=>`）；`src/ast.h`、`src/ast.c`（`AST_MATCH` / `AST_MATCH_ARM` 节点、构造/释放/clone/打印）；`src/parser.c`（`parse_match`、`parse_primary` / `parse_stmt` 接入）；`src/module.c`（臂绑定作用域重写）；`src/ir/irgen.c`（绑定表、预览类型推断、`lower_match_expr` 校验/统一/链式判别位分支/标量负载读取/隐藏结果槽）。
- **L2 自举前端**：`compiler/src/tokens.mtm`、`lexer.mtm`、`ast.mtm`、`parser.mtm`（同上词法/AST/解析）；`codegen_x64.mtm`（隐藏绑定表 `g_mb_*`、类型预览 `g_pb_*`、`match_*` 辅助、`emit_match` 校验/降级、`find_local_idx`/`expr_type_tag`/`expr_ptr_depth` 接入、mono clone/walk、局部变量 `match` 改名 `hit`）；`backend_8086.mtm`（`match is not supported on target 8086-rom`）；`main.mtm`（AST dump 名称）。
- **测试**：`tests/generics/` 新增 4 正例 + 10 `compile_error` 负例并登记；修正 `err_match_aggregate_payload.mtm` 的 struct 字段分号语法。
- **文档**：新增 `docs/adr/0038-result-s2-match.md`（0.1 Accepted）；升版 `docs/adr/README.md` 0.28→0.29、`docs/00-index.md` 0.31→0.32、`docs/03-requirements.md` 0.30→0.31、`docs/06-low-level-design.md` 0.41→0.42、`docs/07-traceability.md` 0.57→0.58、`docs/design/keywords.md` 0.5→0.6、`docs/design/design.md` 0.3→0.4；重新生成 `docs/site/`。
- **偏离项**：无功能偏离；未触及 `src/lib/alloc.mtm`、未实现 `?`、未改 S1/tagless 语义。
- **未完成项**：无（本卡范围）。另：本仓 `src/platform/windows/win_masm.c` 自动探测优先取 `../tatum/build-release/bin/Release`，会命中旧二进制而忽略较新的 `../tatum/build/bin/Release`；本次验证通过 `MATUM_TATUM`/`MATUM_TATUM_LINK` 指向新二进制，未改动该文件（超出本卡白名单）。未执行 `git commit` / `git push`（未授权）。
