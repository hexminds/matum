---
card_id: TC-0165
title: 修复 BUG-066：L2 expr_agg_ref 未识别模块限定枚举变体常量
level: L2
status: Done
owner: funnyddq
created: 2026-12-26
related_fr: [FR-27, FR-32, FR-34]
related_adr: [ADR-0034, ADR-0048]
related_bug: [BUG-066]
---

# TC-0165 修复 BUG-066：L2 模块限定枚举变体作聚合负载被误拒

## 目标

修复 L2 自举前端 `compiler/src/codegen_x64.mtm` 的 `expr_agg_ref` 在 `AST_FIELD` 分支只支持
`Enum::VARIANT`（base 为单个 `AST_IDENT`）、不支持 `module::Enum::VARIANT`（base 为 `AST_FIELD` 链）的缺陷，
使 `Result::Err(core::AllocError::OUT_OF_MEMORY)` 等带模块限定的枚举变体常量在带负载枚举构造中能与
`node_agg_ref` 得到的名义负载类型身份一致，清零 `allocator/test_alloc_layer_vec` 这一 L2 唯一非驱动层失败；
不削弱用例断言、不改变 C11 前端行为。

## 依据（原文引用）

- FR-34（`docs/03-requirements.md`）：每个切片 C11 与 L2 双前端一致 + 固定点复验。
- ADR-0034（Accepted，`0034-explicit-allocator-trait.md`）、ADR-0048（Accepted，
  `0048-aggregate-payload-match-and-question-mark.md`）：聚合负载按名义类型（结构体/枚举注册身份）精确匹配。
- `docs/plan/next-phase-plan.md` NP-03：定位 `bootstrap/l2_stage3.exe` 编译运行
  `tests/allocator/test_alloc_layer_vec.mtm` 的根因，修复 `compiler/src/` 缺陷并按 `LLD` §12 核查全仓同类模式，
  不弱化用例断言。

## 变更级别与理由

**L2**：改动 L2 自举前端 `compiler/src/codegen_x64.mtm` 的表达式聚合身份推断（跨模块自举编译器源码），
不改 AST/IR 结构、不改语法契约、不改不变量；复用既有 Accepted ADR。

## 加载的上下文

- [x] AGENTS.md、docs/03-requirements.md（FR-27、FR-32、FR-34）
- [x] docs/adr/0034-explicit-allocator-trait.md、0048-aggregate-payload-match-and-question-mark.md
- [x] compiler/src/codegen_x64.mtm（`expr_agg_ref`、`node_agg_ref`、`enum_payload_arg_ok`、`find_enum_idx`、
  `enum_find_variant`、`resolve_import_alias`、`resolve_sr_enum_val`、`eval_const_int`、`emit_expr` 的 `AST_FIELD` 分支）
- [x] src/lib/alloc.mtm、src/lib/core.mtm、tests/allocator/test_alloc_layer_vec.mtm

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`
- `tests/allocator/test_alloc_layer_vec.mtm`（仅在不弱化既有断言前提下追加覆盖；或另增新 `.mtm`）
- `tests/allocator/test.ps1`（若新增用例）
- `docs/plan/status.md`（升一轮 +0.1）
- `docs/site/`（`gen_docs_site.py` 派生产物，不入库但门禁比对）
- `.ai/task-cards/TC-0165-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`、`.ai/sessions/**`

## 明确禁止

- 不改 `src/` C11 前端（顺手发现的 C11 同类问题另记 BUG-067，不在本卡范围）。
- 不改 `tests/allocator/test.ps1` 中既有 `ExpectOutput` 与用例断言。
- 不提交、不推送、不写任何其它仓库。

## 验收标准

1. [x] `.\test.ps1 -Category allocator -Compiler bootstrap\l2_stage3.exe -NoReport` 全绿（**17/17 PASS**，退出码 0）。
2. [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 退出码 0，L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 固定点一致（L1 未改 `matumc.mtm`）。
3. [x] L2 全量 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 实测 **513/554**（Failed **41**，较基线 42 条减少 `allocator/test_alloc_layer_vec` 且新增 0）。
4. [x] `.\verify.ps1` 全绿（**693/693 PASS**，`VERIFY OK`，退出码 0）。
5. [x] TDD 证据：红阶段 `allocator` L2 16/17（`test_alloc_layer_vec` 报 `enum variant 'Result::Err' payload type mismatch in argument 1`）；绿阶段记录于 `docs/plan/status.md` 与 `.ai/sessions/SESSION-20261226-31.md`。

## 提示音

`done`（收口时执行 `python tools/notify.py --type done`）
