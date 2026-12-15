---
card_id: TC-0047
title: Implement static_assert(cond), align_of(T), and offset_of(Struct, field)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: []
related_task: []
---

# TC-0047 `static_assert`, `align_of`, & `offset_of`

## Goal
Complete compile-time ABI & layout introspection on top of `TC-0046`:
1. `align_of(Type)` -> compile-time `usize` constant (1/2/4/8 for primitives, `total_align` for structs).
2. `offset_of(Struct, field)` -> compile-time `usize` constant byte offset of `field` in `Struct` (errors if unknown struct or field).
3. `static_assert(const_expr);` (usable at top level or inside functions) -> evaluates constant integer/boolean expressions at compile time and aborts compilation if false (or non-constant).

## Basis
- Next-Gen Architecture Blueprint (`documents/design/next-gen-architecture.md` v0.4 §3.8):
  > `Built-in compile-time introspection and checks: static_assert(cond), size_of(T), align_of(T), and offset_of(Struct, field).`

## Change Level & Justification
- **Level**: `L2` — Extends `tokens`/`lexer`, `ast`, `parser`, and `ir/irgen.c`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/ir/irgen.c`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0047-static-assert-align-and-offset.md`
- `src/tokens.h`, `src/tokens.c`, `src/lexer.c`
- `src/ast.h`, `src/ast.c`, `src/parser.c`
- `src/ir/irgen.c`
- `tests/layout/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing `datatypes/` or `class/` tests or `bootstrap` fixed point.

## Test Plan (TDD: Red before Green)
- Extend `tests/layout/`:
  - `layout/static_assert_ok`: top-level and in-function `static_assert(...)` checking `size_of`, `align_of`, and `offset_of` across `C`, `auto`, and `packed` structs.
  - `layout/err_static_assert`: failing `static_assert(size_of(PackedBox) == 16);` emits `static assertion failed`.
- Red phase command: `.\test.ps1 -Category layout -NoReport`.

## Acceptance Checklist
- [x] Red phase recorded (`.\test.ps1 -Category layout -NoReport` 3/5 PASS, 2 FAIL before implementation)
- [x] Green phase recorded (`.\test.ps1 -Category layout -NoReport` 5/5 PASS)
- [x] `.\verify.ps1` passes
- [x] Notification sound: `done`

## Actual Changes / Deviations
- Modified: `src/tokens.h`, `src/tokens.c`, `src/lexer.c`, `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/ir/irgen.c`.
- Added `tests/layout/static_assert_ok.mtm`, `tests/layout/err_static_assert.mtm`, and extended `tests/layout/test.ps1`.
- Synced `documents/plan/status.md` (`0.65 -> 0.66`).
