---
card_id: TC-0055
title: Support direct -o tatum pipeline and multi-file .obj compilation in compiler/
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0055 `compiler/` Direct `-o` & Multi-File `.obj` Linking (`T-17` Phase 2/3)

## Goal
1. Verify `compiler/matum.toml` builds cleanly under `MATUM_TOOLCHAIN=tatum` and `compiler_mtm.exe <src.mtm> -o <out.exe>` works directly end-to-end with the fixed `tatum` / `tatum-link`.
2. Add `emit_unit(src, tl, pool, prog, is_lib, out_ab)` to `compiler/src/codegen_x64.mtm`:
   - Library units (`is_lib = 1`) omit `matum_start`/runtime bodies, emit `PUBLIC` for defined functions, and emit `EXTERN` for runtime helpers + cross-module calls.
   - Entry unit (`is_lib = 0`) emits `PUBLIC` for runtime helpers + defined functions and `EXTERN` for cross-module calls.
3. Update `compiler/src/main.mtm` to accept multiple `.mtm` inputs (`compiler_mtm <a.mtm> <b.mtm> ... -o <out.exe>`), assemble each to `.obj` with `tatum`, and link all `.obj`s with `tatum-link`.

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 2 & Phase 3).

## Change Level & Justification
- **Level**: `L2` — Extends `compiler/src/` (`codegen_x64.mtm`, `main.mtm`), `tests/compiler_pkg/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `compiler/src/codegen_x64.mtm`, `compiler/src/main.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0055-compiler-pkg-multifile-direct.md`
- `compiler/`
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` fixed point.

## Test Plan
- Extend `tests/compiler_pkg/`:
  - `compiler_pkg/build_pkg_tatum`: builds `compiler/matum.toml` under `MATUM_TOOLCHAIN=tatum`.
  - `compiler_pkg/direct_o_hello`: runs `compiler_mtm.exe tests/basics/HelloWorld.mtm -o ...` directly and verifies `Hello, World!`.
  - `compiler_pkg/multifile_link`: compiles and links a 2-file program (`math_lib.mtm` + `app_main.mtm`) via `compiler_mtm.exe` and verifies exact output.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
