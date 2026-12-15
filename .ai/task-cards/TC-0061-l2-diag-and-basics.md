---
card_id: TC-0061
title: Fix L2 cross-module String return type in print/println and basics gaps (B0)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-17]
---

# TC-0061 L2 诊断输出对齐与 basics 基础语法补齐（B0）

## Goal
1. 修复 `compiler/src/codegen_x64.mtm` 中 `print`/`println` 对函数返回值类型为 `String`（含跨模块 `diag::diag_last_msg()` 等）的识别缺失，使 `l2_stage3.exe` 编译出的编译器能正确输出字符串诊断信息而非指针整数，`tests/compiler_pkg` 在 `l2_stage3.exe` 下达到 17/17。
2. 对齐 `compiler/` 词法/解析/代码生成与 `tests/basics/` 用例的缺口（字面量边界/错误校验、位运算等），提升 `basics` 套件通过率。

## Change Level & Justification
- **Level**: `L2` — 修改 `compiler/src/` 多模块源码与 `documents/plan/status.md`。

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0061-l2-diag-and-basics.md`
- `compiler/src/`
- `documents/plan/status.md`

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category compiler_pkg -NoReport` 17/17 通过。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category basics -NoReport` 通过率显著提升并记录实测结果（`2/11` → `5/11`，`test_literals`/`test_literal_contexts`/`test_bitwise` 转绿；剩余为 `f64`、诊断前缀格式与 `--tokens`）。
- [x] `.\verify.ps1` 全绿（`VERIFY OK`）。
