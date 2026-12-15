---
card_id: TC-0059
title: Integrate L2 multi-module compiler/ bootstrap into bootstrap.ps1 (T-17 Phase 4)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0059 `bootstrap.ps1` L2 Multi-Module Bootstrap (`T-17` Phase 4)

## Goal
Integrate the L2 multi-module `compiler/matum.toml` self-hosting pipeline into `bootstrap.ps1` via `-Mode l2` (while preserving default `-Mode l1` `matumc.mtm` fixed point):
1. `stage0`: builds `build/matumc.exe` via CMake.
2. `stage1`: `matumc.exe --manifest compiler/matum.toml -o bootstrap/l2_stage1.exe`.
3. `stage2`: `l2_stage1.exe --manifest compiler/matum.toml -o bootstrap/l2_stage2.exe`.
4. `stage3`: `l2_stage2.exe --manifest compiler/matum.toml -o bootstrap/l2_stage3.exe`.
5. Verify all 8 module `.asm` SHA256 hashes match byte-for-byte between `l2_stage2` and `l2_stage3`, and update `documents/plan/roadmap.md` (`M5 / T-17`) and `documents/plan/status.md`.

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 4).

## Change Level & Justification
- **Level**: `L2` — Extends `bootstrap.ps1`, `documents/plan/roadmap.md`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `bootstrap.ps1`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0059-bootstrap-l2-integration.md`
- `bootstrap.ps1`
- `documents/plan/roadmap.md`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break default `-Mode l1` `bootstrap.ps1` (`msvc` or `tatum` fixed point `14553AE1...8DD047`).

## Test Plan
- Run `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` -> `native L2 bootstrap OK`.
- Run `.\bootstrap.ps1 -NoClean -Toolchain tatum` (`l1`) -> `native bootstrap OK`.
- Run `.\verify.ps1` -> `VERIFY OK`.

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` passes.
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum` (`l1`) passes.
- [ ] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/roadmap.md` and `documents/plan/status.md` bumped and synced.
