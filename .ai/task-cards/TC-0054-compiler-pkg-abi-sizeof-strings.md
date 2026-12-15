---
card_id: TC-0054
title: Implement >4 args Win64 ABI, size_of/align_of, and String primitives in compiler/
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0054 `compiler/` Win64 >4 Args ABI, `size_of`/`align_of` & String Ops (`T-17` Phase 2)

## Goal
Extend `compiler/src/` (`ast.mtm`, `parser.mtm`, `codegen_x64.mtm`) with the remaining core ABI and runtime features required to compile `compiler/`'s own modules:
1. `size_of(Type)` and `align_of(Type)` AST nodes (`AST_SIZEOF`, `AST_ALIGNOF`) lowered to exact compile-time byte sizes/alignments in `codegen_x64.mtm`.
2. Full Windows x64 ABI support for functions and `extern` calls with `5..16` arguments (`[rbp + 48 + (i-4)*8]` in callee prologue, `[rsp + 32 + (i-4)*8]` in caller with 16-byte stack alignment).
3. `AST_STRING` expressions (`lea rax, matum_str_K`) and built-in `str_len` / `str_byte_at` runtime helpers (supporting both `str_len(...)` and `stdio::str_len(...)`).

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 2).

## Change Level & Justification
- **Level**: `L2` — Extends `compiler/src/` (`ast.mtm`, `parser.mtm`, `codegen_x64.mtm`), `tests/compiler_pkg/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `compiler/src/ast.mtm`, `compiler/src/parser.mtm`, `compiler/src/codegen_x64.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0054-compiler-pkg-abi-sizeof-strings.md`
- `compiler/`
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` fixed point.

## Test Plan
- Extend `tests/compiler_pkg/`:
  - `compiler_pkg/compile_run_abi`: compiles and runs a program exercising `size_of(Box)`, `align_of(Box)`, a 7-argument function (summing all 7 params), and `str_len` / `str_byte_at` on a string literal, verifying exact output.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
