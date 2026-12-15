---
card_id: TC-0050
title: Implement T-17 Phase 2 compiler/ multi-module package scaffold (diag, tokens, lexer, driver)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-17]
---

# TC-0050 `compiler/` Package Scaffold & Lexer (`T-17` Phase 2)

## Goal
Start `T-17` Phase 2 by scaffolding the multi-module Matum compiler package under `compiler/`:
1. `compiler/matum.toml`: `[[module]]` DAG (`diag`, `tokens`, `lexer`, `driver`).
2. `compiler/src/diag.mtm`: diagnostic counters & formatted `file:line:col: error:` reporting.
3. `compiler/src/tokens.mtm`: token kind constants & keyword/operator recognition.
4. `compiler/src/lexer.mtm`: dynamic heap-backed lexer (`HeapAlloc`/`HeapReAlloc` via `memory`) supporting identifiers, keywords, decimal/hex/bin/octal integer literals with `_` separators, strings, comments (`//`, `/* ... */`), `::`, `#[...]`, and operators.
5. `compiler/src/main.mtm`: CLI driver reading a source file via `sys_argv` + `fileio`, lexing it, and printing token count / diagnostics.

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 2).

## Change Level & Justification
- **Level**: `L2` — Adds `compiler/` package sources, `tests/compiler_pkg/`, and updates `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `tests/multimod/ns_use/matum.toml`
- [x] `src/lib/sys.mtm`, `src/lib/fileio.mtm`, `src/lib/memory.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0050-compiler-pkg-lexer.md`
- `compiler/`
- `src/lib/sys.mtm`
- `src/module.c` (`AST_DEFER` & `AST_IF` `elseif` namespace rewrite fixes)
- `src/backend/backend_masm.c`, `src/backend/x64_ir.c` (`malloc`/`realloc`/`free` `PUBLIC`/`EXTERN` for multi-module units)
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` fixed point.

## Test Plan
- New suite `tests/compiler_pkg/`:
  - Compiles `compiler/matum.toml` with `matumc --manifest` (under `tatum` + `tatum-link`), runs the produced native `compiler.exe` on a sample `.mtm` file, and verifies exact token count, line/col tracking, and error exit code on unterminated strings.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
