---
card_id: TC-0045
title: Implement deterministic defer cleanup statement (Phase B Slice 1)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-29]
related_adr: []
related_task: []
---

# TC-0045 Deterministic `defer` Scope-Exit Cleanup

## Goal
Implement `defer <stmt>` / `defer { ... }` deterministic cleanup in Matum:
1. Execute deferred statements in LIFO order upon normal block exit, early `return` (after evaluating return expression), `break`, and `continue`.
2. Reject `return` inside `defer` and reject `break`/`continue` that attempt to jump out of a `defer` block.

## Basis
- Next-Gen Architecture Blueprint (`documents/design/next-gen-architecture.md` v0.4 §3.5):
  > `defer executes cleanup in LIFO order on scope exit without C++ exception tables.`

## Change Level & Justification
- **Level**: `L2` — Extends `tokens`/`lexer`, `ast`/`parser`, and `ir/irgen.c`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `src/tokens.h`, `src/ast.h`, `src/parser.c`, `src/ir/irgen.c`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0045-defer-deterministic-cleanup.md`
- `src/tokens.h`, `src/tokens.c`, `src/lexer.c`
- `src/ast.h`, `src/ast.c`, `src/parser.c`
- `src/ir/irgen.c`
- `tests/defer/`
- `documents/plan/status.md`

## Explicitly Forbidden
- No runtime exception/unwinding tables; no target dialects in `src/ir/`.
- Do NOT break existing tests or `bootstrap` fixed point.

## Test Plan (TDD: Red before Green)
- New suite `tests/defer/`:
  - `defer/lifo_and_return`: LIFO order on block exit + early `return` evaluates return value before running `defer`s.
  - `defer/loop_break_continue`: `defer` inside `while` runs per iteration on `continue` and on `break`, without triggering outer defers until function exit.
  - `defer/err_return_in_defer`: `compile_error` rejecting `return` inside `defer`.
  - `defer/err_break_escape`: `compile_error` rejecting `break` escaping `defer`.
- Red phase command: `.\test.ps1 -Category defer -NoReport`.

## Acceptance Checklist
- [x] Red phase recorded (`.\test.ps1 -Category defer -NoReport` 0/4 PASS, 4 FAIL before implementation)
- [x] Green phase recorded (`.\test.ps1 -Category defer -NoReport` 4/4 PASS)
- [x] `.\verify.ps1` passes
- [x] Notification sound: `done`

## Actual Changes / Deviations
- Modified: `src/tokens.h`, `src/tokens.c`, `src/lexer.c`, `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/ir/irgen.c`.
- Added suite: `tests/defer/` (`meta.json`, `test.ps1`, `lifo_and_return.mtm`, `loop_break_continue.mtm`, `err_return_in_defer.mtm`, `err_break_escape.mtm`).
- Synced `documents/plan/status.md` (`0.63 -> 0.64`).
