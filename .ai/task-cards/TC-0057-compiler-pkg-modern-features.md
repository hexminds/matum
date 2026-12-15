---
card_id: TC-0057
title: Implement enum, #[layout], #[must_use], static_assert, and radix literals in compiler/
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0057 `compiler/` Modern Features (`enum`, `#[layout]`, `#[must_use]`, `static_assert`, Radix Literals)

## Goal
Bring the self-hosted `compiler/` package up to feature parity with modern Matum Phase B constructs (`T-17` Phase 3):
1. `enum Name { A, B = 10, C }` declarations and `Name::Variant` / `Name.Variant` compile-time integer constants.
2. `#[layout(C)]` / `#[layout(auto)]` / `#[layout(packed)]` on `struct`/`class` (`packed` = 1-byte alignment, `auto` = descending alignment field reordering).
3. `#[must_use]` / `#[must_use("...")]` on functions and structs, enforced on `AST_EXPR_STMT` (with `let _ = expr;` explicit discard).
4. `static_assert(const_expr);` at top level and inside functions, evaluated at compile time (`eval_const_int`) with `static assertion failed` diagnostic on false.
5. Base-16 (`0x`), base-2 (`0b`), base-8 (`0o`) integer literals with `_` digit separators in `codegen_x64.mtm`.

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 3).

## Change Level & Justification
- **Level**: `L2` — Extends `compiler/src/` (`ast.mtm`, `parser.mtm`, `codegen_x64.mtm`), `tests/compiler_pkg/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `compiler/src/ast.mtm`, `compiler/src/parser.mtm`, `compiler/src/codegen_x64.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0057-compiler-pkg-modern-features.md`
- `compiler/`
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests, `bootstrap.ps1`, or `self_compile_fixed_point`.

## Test Plan
- Extend `tests/compiler_pkg/`:
  - `compiler_pkg/compile_run_modern`: compiles & runs a program using `enum`, `#[layout(packed)]`, `#[layout(auto)]`, `static_assert`, `#[must_use]` + `let _ = ...;`, and `0x`/`0b`/`0o` literals with `_`, verifying exact output.
  - `compiler_pkg/err_must_use` & `compiler_pkg/err_static_assert`: verifies compile-time diagnostics and non-zero exit codes.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases (including `self_compile_fixed_point`).
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
