---
card_id: TC-0058
title: Implement native --manifest matum.toml package compilation in compiler/ (T-17 Phase 4)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016, ADR-0018]
related_task: [T-17]
---

# TC-0058 `compiler/` Native `--manifest` Package Driver (`T-17` Phase 4)

## Goal
Add `--manifest <matum.toml>` support to `compiler/src/main.mtm` so the self-hosted Matum compiler can build multi-module packages directly from `matum.toml` (matching Stage0 `matumc.exe --manifest ... -o ...`):
1. Parse `--manifest <path>` from CLI arguments.
2. Read `matum.toml` and extract `[[module]]` `sources = ["...", ...]` entries, resolving paths relative to the manifest directory.
3. Automatically include `src/lib/sys.mtm` when `import "sys";` is referenced by package sources, then run the 2-pass `StructReg` + `.asm` -> `tatum` `.obj` -> `tatum-link` `.exe` pipeline.

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 4).

## Change Level & Justification
- **Level**: `L2` — Extends `compiler/src/main.mtm`, `tests/compiler_pkg/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `compiler/matum.toml`, `compiler/src/main.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0058-compiler-pkg-manifest-driver.md`
- `compiler/src/main.mtm`
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests, `bootstrap.ps1`, or `self_compile_fixed_point`.

## Test Plan
- Extend `tests/compiler_pkg/`:
  - `compiler_pkg/manifest_self_build`: Stage1 compiles `compiler/matum.toml` via `--manifest`? No, Stage1 (`OutExe`) runs `--manifest compiler\matum.toml -o Stage2.exe`, and `Stage2.exe` runs `--manifest compiler\matum.toml -o Stage3.exe`, and `Stage3.exe` compiles & runs `HelloWorld.mtm` -> `Hello, World!`.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
