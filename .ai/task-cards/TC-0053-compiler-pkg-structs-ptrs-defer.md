---
card_id: TC-0053
title: Implement structs, pointers, arrays, globals, externs, and defer in compiler/ codegen_x64
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0053 `compiler/` Structs, Pointers, Arrays, Globals, Externs & `defer` (`T-17` Phase 2)

## Goal
Expand `compiler/src/ast.mtm`, `parser.mtm`, and `codegen_x64.mtm` to compile the core systems-programming features used by `compiler/` itself:
1. `extern function ...;`: emit `EXTERN name:PROC` and support calling external Win32/runtime functions (including >4 stack args like `malloc`/`free`/`HeapAlloc` or 1..4 reg args).
2. Top-level global scalar variables (`let g: T [= const];` in `.data`).
3. `struct` declarations (`struct S { ... }`), local struct variables (`let s: S;`), struct field reads/writes (`s.field`, `p.field` through `pointer(S)`).
4. Pointers & memory: `address(x)`, `address(arr[i])`, `dereference(p)`, `dereference(p) = val;`, pointer `+`/`-` integer scaling (`8` bytes for `pointer(pointer/usize/i64)`, `4` for `i32/u32`, `1` for `byte`).
5. Local fixed arrays (`let arr: T[N];`) and indexing (`arr[i]`, `arr[i] = val;`).
6. Deterministic `defer` cleanup (LIFO unwinding on scope exit, `return`, `break`, and `continue`).

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 2).

## Change Level & Justification
- **Level**: `L2` — Extends `compiler/src/` (`ast.mtm`, `parser.mtm`, `codegen_x64.mtm`), `tests/compiler_pkg/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `compiler/src/ast.mtm`, `compiler/src/parser.mtm`, `compiler/src/codegen_x64.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0053-compiler-pkg-structs-ptrs-defer.md`
- `compiler/`
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` fixed point.

## Test Plan
- Extend `tests/compiler_pkg/`:
  - `compiler_pkg/compile_run_sys`: compiles and runs a program exercising `struct`, `pointer(Struct)` field mutation, `address`/`dereference`, local array indexing, global variable, `extern function malloc/free`, and LIFO `defer` across `return` & `break`, verifying exact output.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
