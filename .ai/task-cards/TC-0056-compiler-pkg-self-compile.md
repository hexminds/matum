---
card_id: TC-0056
title: Achieve L2 multi-module self-compilation & fixed point for compiler/ (T-17 Phase 3)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0056 `compiler/` Multi-Module Self-Compilation & Fixed Point (`T-17` Phase 3)

## Goal
Close the remaining codegen/runtime gaps so `compiler_mtm` (Stage1, built by Stage0 C `matumc`) compiles all modules of `compiler/src/` + `sys.mtm` + `fileio.mtm` into a working `Stage2` executable, and `Stage2` compiles them again into `Stage3` with identical `.asm` output (`Stage2.asm == Stage3.asm` fixed point!).

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 3).

## Change Level & Justification
- **Level**: `L2` — Extends `compiler/src/codegen_x64.mtm` (and `src/lib/` / `compiler/src/` as needed), `tests/compiler_pkg/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `compiler/src/codegen_x64.mtm`, `compiler/src/main.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0056-compiler-pkg-self-compile.md`
- `src/lib/sys.mtm` (`sys_file_close`)
- `compiler/`
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` fixed point.

## Test Plan
- Extend `tests/compiler_pkg/`:
  - `compiler_pkg/self_compile_fixed_point`: Stage1 (`compiler_mtm.exe`) compiles `sys.mtm` + `fileio.mtm` + all 7 `compiler/src/*.mtm` modules -> `Stage2.exe`; `Stage2.exe` compiles them -> `Stage3.exe`; verifies every module's `.asm` is byte-for-byte identical between Stage2 and Stage3 AND `Stage3.exe` compiles & runs `HelloWorld.mtm`.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
