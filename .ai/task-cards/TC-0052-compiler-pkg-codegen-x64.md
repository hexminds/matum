---
card_id: TC-0052
title: Implement T-17 Phase 2 codegen_x64 module and end-to-end tatum compilation in compiler/
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0052 `compiler/` x64 Code Generator & End-to-End Compilation (`T-17` Phase 2)

## Goal
Extend `compiler/` (`T-17` Phase 2) with `codegen_x64.mtm` and driver emission/linking so `compiler_mtm.exe` can compile core Matum programs into native Windows x64 executables:
1. `src/lib/sys.mtm`: add `sys_file_open_write(path)` and `sys_file_write(handle, buf, count)` for NUL-terminated `pointer(byte)` paths/buffers.
2. `compiler/src/codegen_x64.mtm`: dynamic `AsmBuf` emitter generating CRT-free Windows x64 assembly (`matum_start`, user functions with up to 4 register args, locals, `if`/`elseif`/`else`, `while`/`break`/`continue`, `return`, arithmetic/logic/comparisons, string literals, `print`/`println`, and user function calls).
3. `compiler/src/main.mtm` & `compiler/matum.toml`: add `-S <out.asm>` and `-o <out.exe>` (invoking `tatum` + `tatum-link` via `sys::sys_exec`) while preserving 1-arg parse-stats mode.

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 2).

## Change Level & Justification
- **Level**: `L2` — Extends `src/lib/sys.mtm`, `compiler/`, `tests/compiler_pkg/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `src/lib/sys.mtm`, `compiler/matum.toml`, `compiler/src/ast.mtm`, `compiler/src/main.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0052-compiler-pkg-codegen-x64.md`
- `src/lib/sys.mtm`
- `compiler/`
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` fixed point.

## Test Plan
- Extend `tests/compiler_pkg/`:
  - `compiler_pkg/compile_run_hello`: `compiler_mtm.exe tests/basics/HelloWorld.mtm -S build/cp_hello.asm`, assembles & links with `tatum` + `tatum-link`, runs the generated `.exe`, and checks `Hello, World!`.
  - `compiler_pkg/compile_run_fib`: compiles a multi-function Matum program (recursive `fib(7)` + `while` loop + `if`/`elseif`/`else` + `println`) end-to-end with `compiler_mtm.exe` + `tatum` + `tatum-link`, runs it, and checks exact output.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
