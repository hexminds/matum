---
card_id: TC-0065
title: Implement L2 defer escape checks, layout target check, and offset_of (B2c)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0065 L2 `defer` 逃逸校验、`#[layout]` 目标校验与 `offset_of`（B2c）

## Goal
在 `compiler/src/` 中补齐 `defer` 控制流逃逸检查、`#[layout]` 非结构体目标拒绝以及 `offset_of(Struct, field)` 编译期常量求值与代码生成，使 `defer`（4/4）与 `layout`（5/5）全绿：
1. `defer` 块内禁止 `return`，以及禁止 `break`/`continue` 逃逸出 `defer` 块外层循环。
2. `#[layout(...)]` 仅允许标注在 `struct`/`class` 上，标注在 `function`/`extern`/其他声明上时报错。
3. 支持 `offset_of(Struct, field)` 解析、常量求值（`static_assert`）与运行时表达式发射。

## Change Level & Justification
- **Level**: `L2` — 修改 `compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm` 与 `documents/plan/status.md`。

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0065-l2-defer-and-layout.md`
- `compiler/src/`
- `documents/plan/status.md`

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category defer -NoReport` 4/4 通过。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category layout -NoReport` 5/5 通过。
- [x] `.\verify.ps1` 全绿（`VERIFY OK`）。
