---
card_id: TC-0068
title: Align L2 literal diagnostics and --tokens dump for basics suite (B2f)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-17]
---

# TC-0068 L2 字面量诊断文案对齐与 `--tokens` 转储（B2f）

## Goal
在 `compiler/src/` 中补齐无效字面量诊断的 `'...'` 字面量后缀、`-0xFF` 诊断列号对齐以及 `--tokens` 词法快照输出，使 `basics` 套件中除 `f64` 浮点依赖外的 5 条用例（`test_invalid_separator`、`test_invalid_octal`、`test_invalid_literal`、`test_negative_prefixed_literal`、`scope_token_lex`）全部转绿（`basics` 10/11）：
1. `diag.mtm` / `lexer.mtm` / `parser.mtm`：为 `invalid integer literal`、`invalid octal literal`、`invalid binary literal` 与 `'-' cannot prefix a hexadecimal, octal or binary literal` 拼装 `'...'` 原文后缀，并对齐行号格式。
2. `main.mtm`：支持 `--tokens` 打印 `line <line>: <KIND> '<text>'` 格式（兼容 `tests/basics/test.ps1` `scope_token_lex` 断言）。

## Change Level & Justification
- **Level**: `L2` — 修改 `compiler/src/diag.mtm`、`compiler/src/lexer.mtm`、`compiler/src/parser.mtm`、`compiler/src/main.mtm` 与 `documents/plan/status.md`。

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0068-l2-basics-diags-and-tokens.md`
- `compiler/src/`
- `documents/plan/status.md`

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致。
- [x] `basics` 套件通过 10/11（`test_invalid_separator`、`test_invalid_octal`、`test_invalid_literal`、`test_negative_prefixed_literal`、`scope_token_lex` 全部转绿）。
- [x] `.\verify.ps1` 全绿（`VERIFY OK`）。
