---
card_id: TC-0048
title: Implement #[must_use] attribute and wildcard discard (let _ = expr;)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: []
related_task: []
---

# TC-0048 `#[must_use]` Attribute & Wildcard Discard

## Goal
Implement Phase B Slice ③ (`#[must_use]` return-value checking and explicit `let _ = expr;` discard):
1. `#[must_use]` (and optional `#[must_use("reason")]`) attribute before `function`, `extern function`, `struct`, or `class` declarations (with or without visibility modifiers `public`/`package`/`private`/`export`).
2. Reject `#[must_use]` on `void`-returning functions or invalid targets (`let`, etc.) at compile time.
3. Reject unused return values in expression statements (`AST_EXPR_STMT`) when calling a `#[must_use]` function/method or a function/method returning a `#[must_use]` struct/class.
4. Propagate `is_must_use` across module boundaries (`module.c` `AST_EXTERN_DECL`).
5. Support `let _ = expr;` (without requiring `: type`) as an explicit discard in both block statements and `irgen.c`.

## Basis
- Next-Gen Architecture Blueprint (`documents/design/next-gen-architecture.md` v0.4 §3.6):
  > `#[must_use]` so errors/status codes cannot be silently discarded (must be used or explicitly ignored via `let _ = ...;`).

## Change Level & Justification
- **Level**: `L2` — Extends `ast`, `parser`, `module`, and `ir/irgen.c`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/module.c`, `src/ir/irgen.c`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0048-must-use-and-discard.md`
- `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/module.c`, `src/ir/irgen.c`
- `tests/must_use/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap` fixed point.

## Test Plan (TDD: Red before Green)
- New suite `tests/must_use/`:
  - `must_use_ok`: `#[must_use]` on function, `#[must_use("reason")]` on struct, and `#[must_use]` method used via assignment, `return`, `if`, and explicit `let _ = ...;` discard.
  - `err_discard_func`: discarding a `#[must_use]` function return value as an expression statement fails with `unused return value of must_use`.
  - `err_discard_struct`: discarding a function returning a `#[must_use]` struct fails with `unused return value of must_use`.
  - `err_must_use_void`: applying `#[must_use]` to a `void` function fails with `must_use attribute cannot be applied to void function`.
  - `err_must_use_target`: applying `#[must_use]` to `let` fails with `must_use attribute must precede`.

## Acceptance Checklist
- [x] `.\test.ps1 -Category must_use -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
