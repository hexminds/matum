---
card_id: TC-0046
title: Implement #[layout(auto/C/packed)] struct layouts and size_of(T) (Phase B Slice 2)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: []
related_task: []
---

# TC-0046 `#[layout(auto/C/packed)]` Struct Layouts & `size_of(T)`

## Goal
Implement explicit struct layout attributes and compile-time size introspection:
1. Lex/parse `#[layout(auto)]`, `#[layout(C)]`, and `#[layout(packed)]` attributes on `struct`/`class` declarations (rejecting invalid layout names or attributes on non-struct/class declarations).
2. Implement layout rules in `struct_registry_register`:
   - `C`: declaration order with natural field alignment and max-field-alignment tail padding.
   - `auto`: sort fields by alignment descending (preserving relative order on ties) to minimize padding.
   - `packed`: 1-byte alignment, zero padding.
   - unannotated default: preserves legacy behavior (`align >= 4`, `min 8`) for 100% backward compatibility.
3. Implement `size_of(Type)` compile-time expression folding to integer constant bytes.

## Basis
- Next-Gen Architecture Blueprint (`documents/design/next-gen-architecture.md` v0.4 §2 & §3.3):
  > `Reorderable by Default (#[layout(auto)]) + Explicit #[layout(C)] / #[layout(packed)]` and `size_of(T)`.

## Change Level & Justification
- **Level**: `L2` — Extends `tokens`/`lexer`, `ast`, `parser`, and `ir/irgen.c`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/ir/irgen.c`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0046-struct-layout-and-sizeof.md`
- `src/tokens.h`, `src/tokens.c`, `src/lexer.c`
- `src/ast.h`, `src/ast.c`, `src/parser.c`
- `src/ir/irgen.c`
- `tests/layout/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing `datatypes/` or `class/` struct layout tests.
- No target dialects in `src/ir/`.

## Test Plan (TDD: Red before Green)
- New suite `tests/layout/`:
  - `layout/layout_modes`: verifies `size_of(CBox) == 24`, `size_of(AutoBox) == 16`, `size_of(PackedBox) == 10`, `size_of(u64) == 8`, and field read/write correctness on `auto` and `packed` structs.
  - `layout/err_invalid_layout`: `compile_error` rejecting `#[layout(bogus)]`.
  - `layout/err_layout_on_func`: `compile_error` rejecting `#[layout(C)]` before a function.
- Red phase command: `.\test.ps1 -Category layout -NoReport`.

## Acceptance Checklist
- [x] Red phase recorded (`.\test.ps1 -Category layout -NoReport` 0/3 PASS, 3 FAIL before implementation)
- [x] Green phase recorded (`.\test.ps1 -Category layout -NoReport` 3/3 PASS)
- [x] `.\verify.ps1` passes
- [x] Notification sound: `done`

## Actual Changes / Deviations
- Modified: `src/tokens.h`, `src/tokens.c`, `src/lexer.c`, `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/ir/irgen.c`.
- Added suite: `tests/layout/` (`meta.json`, `test.ps1`, `layout_modes.mtm`, `err_invalid_layout.mtm`, `err_layout_on_func.mtm`).
- Synced `documents/plan/status.md` (`0.64 -> 0.65`).
