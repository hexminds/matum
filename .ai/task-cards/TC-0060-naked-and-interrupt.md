---
card_id: TC-0060
title: Implement #[naked] and #[interrupt] function attributes for x64 and 8086-rom (T-15 S3c / Phase C)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0014, ADR-0015]
related_task: [T-15]
---

# TC-0060 `#[naked]` & `#[interrupt]` Hardware Primitives

## Goal
Implement `#[naked]` and `#[interrupt]` function attributes across `parser.c`, `ir/ir.h`, `ir/irgen.c`, `backend/x64_ir.c`, and `backend/backend_8086.c` (`T-15 S3c` + `next-gen-architecture.md` §3.7):
1. `#[naked]` preceding `function name(): void { asm { ... } }`:
   - Requires `void` return type and `asm { ... }` statements only in the function body.
   - Emits NO stack frame prologue (`push rbp/bp`, `mov rbp/bp, rsp/sp`, `sub rsp/sp`) and NO automatic epilogue (`ret`/`iret`).
2. `#[interrupt]` preceding `function name(): void { ... }`:
   - Requires `void` return type (cannot be combined with `#[naked]`).
   - Emits `iret` (`8086-rom`) or `iretq` (`x64`) instead of `ret` on `return;` and fallthrough epilogue.
3. Rejects `#[naked]` / `#[interrupt]` on non-function targets, non-`void` functions, `#[naked]` + `#[interrupt]` combined, or non-`asm` statements inside `#[naked]`.

## Basis
- `documents/design/next-gen-architecture.md` v0.4 §3.7 (`#[naked]`, `#[interrupt]`).
- `documents/plan/roadmap.md` (`T-15` S3c).

## Change Level & Justification
- **Level**: `L2` — Extends `ast.h`, `parser.c`, `ir/ir.h`, `ir/irgen.c`, `backend/x64_ir.c`, `backend/backend_8086.c`, `tests/rom8086/`, `tests/functions/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `src/ast.h`, `src/parser.c`, `src/ir/ir.h`, `src/ir/irgen.c`, `src/backend/x64_ir.c`, `src/backend/backend_8086.c`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0060-naked-and-interrupt.md`
- `src/ast.h`, `src/parser.c`
- `src/ir/ir.h`, `src/ir/irgen.c`
- `src/backend/x64_ir.c`, `src/backend/backend_8086.c`
- `tests/rom8086/`, `tests/functions/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` (`l1` / `l2`).

## Test Plan
- `tests/functions/`:
  - `functions/naked_x64`: `#[naked]` function with `asm { mov rax, 42; ret }` called from `main()` (or `asm { call ... }`) verifying no `push rbp`/`pop rbp` prologue and runtime execution.
  - `functions/err_naked_non_asm`: `#[naked]` function containing `let x: i32 = 1;` fails with `naked function body may only contain asm blocks`.
  - `functions/err_interrupt_non_void`: `#[interrupt]` on non-`void` function fails with `interrupt attribute requires void return type`.
- `tests/rom8086/`:
  - `rom8086/s3c_interrupt`: `#[naked]` + `#[interrupt]` handler installed into IVT vector `0x60` and invoked via `asm { int 0x60 }` in Bochs, printing `ISR!` via port `0xE9`!

## Acceptance Checklist
- [x] `.\test.ps1 -Category functions -NoReport` and `.\test.ps1 -Category rom8086 -NoReport` pass all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
