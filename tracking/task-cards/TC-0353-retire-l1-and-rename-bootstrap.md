---
card_id: TC-0353
title: Retire legacy L1 single-file bootstrap (matumc*.mtm) and rename L2 bootstrap artifacts to stage{1,2,3}
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T19:03:00+08:00
adr: ADR-0080
requirements: [NFR-01]
---

# TC-0353 — Retire L1 Single-File Bootstrap & Rename Multi-Module Bootstrap

## 1. Goal

Implement [ADR-0080](../../docs/adr/0080-retire-l1-single-file-bootstrap.md) (once `Accepted`):
1. Delete legacy single-file L1 bootstrap sources `matumc.mtm` and `matumc_linux.mtm` (preserved in git history).
2. Remove L1 bootstrap branches (`--mode l1`, `--mode all`, `_run_l1_windows`, POSIX/macOS L1 blocks) from `tools/bootstrap.py`.
3. Rename multi-module bootstrap artifacts from `bootstrap/l2_stage{1,2,3}[.exe]` to `bootstrap/stage{1,2,3}[.exe]` across Windows, Linux, and macOS paths.
4. Update `tools/verify.py`, `tools/test.py`, `tests/bootstrap/test.py`, `tests/compiler_pkg/test.py`, `.github/workflows/ci.yml`, and reference docs to drop the L1 `stage1.exe` warning and use `bootstrap/stage3[.exe]`.

## 2. Five-Element Design Plan

### 2.1 Changes and Whitelist Files

- **Delete**: `matumc.mtm`, `matumc_linux.mtm`
- **Tools**: `tools/bootstrap.py`, `tools/verify.py`, `tools/test.py`
- **Tests**: `tests/bootstrap/test.py`, `tests/compiler_pkg/test.py` (and any L1-only fixture assertions referencing `matumc.mtm` / `l2_stage*`)
- **CI**: `.github/workflows/ci.yml`
- **Docs**: `docs/adr/0080-retire-l1-single-file-bootstrap.md` (set `Accepted`), `docs/adr/README.md`, `docs/operations.md`, `AGENTS.md` §8.2 (bump versions `+0.1`)

### 2.2 Technical Approach

- Pure cleanup and rename; no compiler codegen or language semantics change (`src/` and `compiler/src/` remain untouched).
- `tools/bootstrap.py` defaults straight to the 28-module `compiler/matum.toml` fixed-point check (`stage1` → `stage2` → `stage3`, asserting `SHA256(stage2) == SHA256(stage3)`).
- `tools/test.py` removes the stale `[WARN] bootstrap/stage1.exe not found` check.
- `tests/bootstrap/test.py` removes legacy L1-only `stage1` asm/capacity checks that targeted `matumc.mtm` (while preserving all C11/modern bootstrap tests!).

### 2.3 Compatibility and Impact

- Pre-1.0 project: no backwards-compatibility guarantee for `--mode l1` or `l2_stage*.exe` filenames (`AGENTS.md` §3).
- Any local stale `bootstrap/l2_stage*.exe` files can be removed manually; fresh runs generate `bootstrap/stage{1,2,3}[.exe]`.
- `I-05` dual-frontend parity now cleanly refers to C11 (`src/`) + Matum (`compiler/`).

### 2.4 Rejected Alternatives and Rationale

- **Freeze L1 in place and hide warning**: keeps ~10k lines of unmaintained legacy compiler code at repo root and risks confusing contributors/AI sessions.

### 2.5 Verification Method and Expected Value Source

- `python tools/verify.py --bootstrap` exits `0` with `stage2 == stage3` binary SHA-256 fixed point and 0 failed suites on both C11 and `bootstrap/stage3.exe`.
- `grep` / `Select-String` confirms zero active references to `matumc.mtm`, `matumc_linux.mtm`, or `l2_stage` in `tools/`, `tests/`, and `.github/workflows/ci.yml`.
- Zero `[WARN] bootstrap/stage1.exe not found` messages during `python tools/test.py`.

## 3. Acceptance Criteria

- [x] `ADR-0080` marked `Accepted` and registered in `docs/adr/README.md`.
- [x] `matumc.mtm` and `matumc_linux.mtm` deleted.
- [x] `tools/bootstrap.py` produces `bootstrap/stage{1,2,3}[.exe]` and passes binary SHA-256 fixed point.
- [x] `tools/verify.py --bootstrap` exits `0` with 0 failures and no stale `stage1.exe not found` warning.

## 4. Verification Evidence (2027-01-01)

`python tools/verify.py --bootstrap` → `VERIFY OK` (163.99s):
- Gates: `check_docs`, `doc_version` (138 locked docs), `check_copyright` (144 files), `check_drift`, `gen_ai_index`, `check_context_budget`, `docs_site_selftest`, `docs_site` — all `PASS`.
- `bootstrap`: 28 modules, `stage2.exe == stage3.exe`, SHA-256 `95F55CC496AEC873C3A4FC0BB1513EC7FDBBF9EE2B69D3C17A71A02B8A0DA498` (55.22s).
- `test (release)`: 62 suites, `1186/1186 passed`, 0 failed (wall 42.9s).
- `test (L2)` (`bootstrap/stage3.exe`): 62 suites, `917/917 passed`, 0 failed (wall 53.2s).
- `git grep` confirms 0 remaining refs to `matumc.mtm`, `matumc_linux.mtm`, `l2_stage`, `--mode`, `mode l1`, or `mode all` in `tools/`, `tests/`, or `.github/`.
