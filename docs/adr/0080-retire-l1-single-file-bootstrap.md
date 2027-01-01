---
title: Retire Legacy L1 Single-File Bootstrap and Rename Multi-Module Bootstrap to stage{1,2,3}
adr_id: ADR-0080
version: 0.1
status: Proposed
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0080 Retire Legacy L1 Single-File Bootstrap and Rename Multi-Module Bootstrap to `stage{1,2,3}`

## Status

`Proposed` (2027-01-01; awaiting explicit user approval before deleting L1 files and renaming artifacts).

## Background and Problem

The repository currently carries two generations of self-hosted Matum compilers:

1. **L1 single-file bootstrap** (`matumc.mtm`, `matumc_linux.mtm`): created during M0, no longer updated for modern Matum features (`unsafe`, `comptime`, `dynamic(Trait)`, `#[cfg]`, `ADR-0058`–`ADR-0079`). Its artifacts (`bootstrap/stage1.exe`, `bootstrap/stage2.exe`) are not built by `python tools/verify.py --bootstrap`.
2. **L2 multi-module bootstrap** (`compiler/matum.toml`, 28 modules under `compiler/src/`): the **only** actively maintained self-hosted frontend. All dual-frontend parity work (`I-05`) and `verify.py --bootstrap` target this compiler, emitting `bootstrap/l2_stage{1,2,3}.exe` (or `l2_stage{1,2,3}` on POSIX).

Maintaining both causes concrete friction:
- Every test run prints `[WARN] bootstrap/stage1.exe not found: bootstrap suite will skip stage1.` even when L2 `bootstrap/l2_stage{1,2,3}.exe` are freshly built.
- New contributors and AI sessions can easily confuse L1 (`stage1.exe`) with L2 (`l2_stage1.exe`).
- `tools/bootstrap.py`, `tools/verify.py`, `tools/test.py`, and `tests/bootstrap/test.py` carry dead L1 code paths (`--mode l1`, `--mode all`, `matumc.mtm`, `matumc_linux.mtm`).

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Proposed)**: Delete `matumc.mtm` / `matumc_linux.mtm` (preserved in git history), remove `--mode l1` / `--mode all`, and rename `bootstrap/l2_stage{1,2,3}` → `bootstrap/stage{1,2,3}` | Single unambiguous self-hosted compiler (`compiler/`); eliminates stale warnings and dead code paths; clean artifact names | Breaking change for anyone invoking `bootstrap.py --mode l1` or referencing `bootstrap/l2_stage3.exe` directly | **Proposed** |
| **Option B (Rejected)**: Freeze L1 in place and suppress the `test.py` warning | Zero deletions | Leaves two stale ~5k-line compilers at the repo root that no longer match the language spec | Rejected |

## Decision

1. **Retire L1**: Remove root `matumc.mtm` and `matumc_linux.mtm` (recoverable anytime via git history).
2. **Unify bootstrap driver (`tools/bootstrap.py`)**:
   - Remove `_run_l1_windows` and POSIX/macOS L1 branches.
   - Simplify CLI: default builds the 28-module `compiler/matum.toml` self-hosted compiler (`matumc` → `stage1` → `stage2` → `stage3`, binary SHA-256 fixed point `stage2 == stage3`).
   - Keep `--mode` temporarily rejected or removed cleanly (pre-1.0: no backwards-compatibility guarantee per `AGENTS.md` §3).
3. **Rename artifacts**:
   - Windows: `bootstrap/l2_stage{1,2,3}.exe` → `bootstrap/stage{1,2,3}.exe`.
   - POSIX (Linux/macOS): `bootstrap/l2_stage{1,2,3}` → `bootstrap/stage{1,2,3}`.
4. **Update callers and tests**:
   - Update `tools/verify.py`, `tools/test.py`, `.github/workflows/ci.yml`, `tests/bootstrap/test.py`, and `tests/compiler_pkg/test.py` to use `bootstrap/stage3[.exe]` and remove L1-only `stage1.exe` warning/branches.
   - Update controlled docs (`docs/operations.md`, `docs/high-level-design.md`, `AGENTS.md` §8.2) only as needed in the execution card (`TC-0353`).

## Positive / Negative Examples

### Positive (after ADR-0080)
```sh
python tools/bootstrap.py              # builds bootstrap/stage{1,2,3}[.exe] and checks SHA-256 fixed point
python tools/verify.py --bootstrap     # runs gates + C11 + stage2==stage3 fixed point + stage3 full suite
python tools/test.py --compiler bootstrap/stage3.exe -c arrays
```

### Negative (removed by ADR-0080)
```sh
python tools/bootstrap.py --mode l1    # removed: L1 single-file bootstrap retired
matumc.exe matumc.mtm                  # removed: matumc.mtm deleted (see git history)
```

## Invariant Compliance Check

- `I-05` (Dual-frontend consistency): Strengthened — dual-frontend now unambiguously means **C11 (`src/`) + Matum (`compiler/`)**.
- `I-08` (Determinism): Preserved — binary SHA-256 fixed point `stage2 == stage3` remains mandatory.
- `I-01`–`I-04`, `I-06`–`I-07`, `I-09`–`I-12`: Unchanged.
