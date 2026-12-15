---
card_id: TC-0085
title: L2 自举编译器 --ast 转储与 HLD 双前端对照表同步
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [T-17]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0085 L2 自举编译器 --ast 转储与 HLD 双前端对照表同步

## 目标
1. 在 `compiler/src/main.mtm` 实现 `--ast` 命令行转储（`=== AST ===`），并在 `tests/compiler_pkg/test.ps1` 新增 `--ast` 用例。
2. 同步 `documents/05-high-level-design.md` §3「双前端能力对照表」与 `documents/plan/roadmap.md` `T-17` 状态，使文档如实反映 L2 `compiler/` 已达成的 x64 全面自举能力（P-03 / P-04 / I-07）。

## 依据（原文引用）
- `01-charter.md` P-03：「C 前端与自举前端的能力差异必须逐项写明（`05-high-level-design.md` §3），不得用"已支持"一词掩盖差异」。
- `01-charter.md` I-07：「文档与实现一致：文档不得把未实现能力写成既有能力」。
- `T-17`：完整自举（L2 多文件 Matum 编译器）。

## 变更级别与理由
L2：修改 `compiler/src/main.mtm`、`tests/compiler_pkg/test.ps1`，并同步受控文档 `documents/05-high-level-design.md`、`documents/plan/roadmap.md`、`documents/plan/status.md`。

## 加载的上下文
- [x] `AGENTS.md`
- [x] `documents/05-high-level-design.md`
- [x] `documents/plan/roadmap.md`
- [x] `src/ast.c`
- [x] `compiler/src/ast.mtm`
- [x] `compiler/src/main.mtm`

## 允许改动的文件（白名单）
- `compiler/src/main.mtm`
- `tests/compiler_pkg/test.ps1`
- `documents/05-high-level-design.md`
- `documents/plan/roadmap.md`
- `documents/plan/status.md`

## 明确禁止
- 不得破坏 `compiler/` 11 模块自举固定点。
- 不得修改 `src/` 下 C 版编译器行为。

## 实现要点
1. 在 `tests/compiler_pkg/test.ps1` 先增加 `compiler_pkg/dump_ast` 用例，观察旧 `l2_stage3.exe --ast` 无输出（红阶段）。
2. 在 `compiler/src/main.mtm` 新增 `g_dump_ast` 与 `dump_ast_tree` 递归打印 `AstPool`（`PROGRAM`、`FUNC_DEF`、`VAR_DECL`、`RETURN`、`BLOCK`、`INT`、`BINARY` 等核心节点）。
3. 更新 `documents/05-high-level-design.md` §3 对照表（区分 `matumc.mtm` L1 与 `compiler/` L2，补充 L2 已支持能力与剩余差异如无独立 TAC IR / 无 8086-rom）及 `documents/plan/roadmap.md` `T-17` 状态，并用 `doc_version.py --bump` 升版。

## 测试计划（先于实现填写）
- 红阶段：`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category compiler_pkg -NoReport` 中 `compiler_pkg/dump_ast` 失败。
- 绿阶段：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 11 模块固定点一致，`compiler_pkg` 18/18 全绿，`.\verify.ps1` 全绿。

## 验收
- [ ] 红阶段：新增用例先失败
- [ ] 绿阶段：`compiler_pkg` 18/18、L2 固定点一致
- [ ] 受控文档已 `--bump`、`.\verify.ps1` 全绿

## 实际改动 / 偏离项（完成后填写）
- 在 `compiler/src/main.mtm` 新增 `g_dump_ast` 与 `dump_ast_tree`，在 `tests/compiler_pkg/test.ps1` 新增 `compiler_pkg/dump_ast`（红阶段 FAIL，绿阶段 18/18 PASS）。
- 更新 `documents/05-high-level-design.md` §3（C / L1 / L2 三列对照表）、`documents/plan/roadmap.md`（`T-17` 状态）与 `documents/plan/status.md`，均已 `--bump` 升版。
- 实测：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 11 模块固定点一致，`compiler_pkg` 18/18 全绿，`.\verify.ps1 -NoTests` 通过。
