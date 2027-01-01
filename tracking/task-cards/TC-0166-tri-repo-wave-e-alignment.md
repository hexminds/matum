---
card_id: TC-0166
title: Tri-repo governance Wave E alignment in matum
level: L1
status: Done
owner: funnyddq
created: 2026-12-26
related_fr: [NFR-04]
related_adr: [ADR-0010]
related_task: []
---

# TC-0166 Tri-repo governance Wave E alignment in matum

## Objective
Align `matum` with the tri-repo Wave E governance baseline (`docs/plan/tri-repo-governance-baseline.md` v0.3): unified `commit-msg` hook, product SemVer (`0.1.0`) + `CHANGELOG.md`, `status.md` / `development-log.md` split with `--boot` context budget gate, root/inbox cleanup, upstream probe documentation, and open-source governance root files.

## Design Proposal (5 Elements)
1. **Change points and files**:
   - `tools/check_commit_msg.py` & `.githooks/commit-msg`: add pure-Python commit message validator (`<type>(<scope>): <ANCHOR> <subject>`) with `--selftest`.
   - `CMakeLists.txt` & `src/main.c`: set `project(matumc VERSION 0.1.0 LANGUAGES C)`, pass `MATUM_VERSION`, and handle `--version` / `-V`.
   - `CHANGELOG.md`: add SemVer changelog baseline (`0.1.0`).
   - `docs/plan/status.md` & `docs/plan/development-log.md` & `docs/00-index.md`: move historical test logs out of `status.md` into append-only `development-log.md`, keeping `status.md` ≤ 24 KB.
   - `tools/check_context_budget.py` & `.githooks/pre-commit`: tighten `status.md` cap from 192 KB to 24 KB and enable `check_context_budget.py --boot`.
   - `docs/process/document-versioning.md`, `docs/process/environment-reproducibility.md`, `AGENTS.md`: document doc-lock vs product SemVer distinction, upstream probe discipline, inbox naming (`YYYYMMDD-<from>-<topic>.md`), and English commit message format.
   - `.gitignore`, `.ai/inbox/.gitkeep`: remove read receipts and stale `.matum_masm_*`/`.build_tmp` temp dirs.
   - `README.zh-Hans.md`, `SECURITY.md`, `CODE_OF_CONDUCT.md`, `SUPPORT.md`: align root governance files with `tatum` / `atalanta`.
2. **Approach**: pure Python 3 stdlib scripts; zero runtime dependencies; preserve all existing historical IDs by moving them intact to `docs/plan/development-log.md`.
3. **Compatibility and impact**: `--version` is additive CLI functionality (no breaking change to existing flags); `commit-msg` hook allows `Merge`/`Revert` auto-messages; existing tests remain untouched.
4. **Rejected alternatives**: keeping historical logs inside `status.md` was rejected because 174 KB breaks AI boot context budget and blocks enabling `--boot` gate.
5. **Verification method**: `python tools/check_commit_msg.py --selftest`, `build/debug/matumc.exe --version`, `python tools/check_context_budget.py --boot`, and full `python tools/verify.py` (exit 0).

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0166-tri-repo-wave-e-alignment.md`
- `.ai/sessions/SESSION-20261226-37.md`
- `.ai/sessions/INDEX.md`
- `.ai/task-cards/INDEX.md`
- `.ai/inbox/*`
- `.githooks/commit-msg`
- `.githooks/pre-commit`
- `.gitignore`
- `AGENTS.md`
- `CHANGELOG.md`
- `CMakeLists.txt`
- `CODE_OF_CONDUCT.md`
- `README.zh-Hans.md`
- `SECURITY.md`
- `SUPPORT.md`
- `src/main.c`
- `tools/check_commit_msg.py`
- `tools/check_context_budget.py`
- `docs/00-index.md`
- `docs/plan/status.md`
- `docs/plan/development-log.md`
- `docs/process/document-versioning.md`
- `docs/process/environment-reproducibility.md`

## Acceptance
- [x] `python tools/check_commit_msg.py --selftest` passes (exit 0)
- [x] `matumc --version` outputs `matumc 0.1.0`
- [x] `docs/plan/status.md` ≤ 24 KB and `python tools/check_context_budget.py --boot` passes (exit 0)
- [x] `python tools/verify.py` passes (exit 0, `VERIFY OK`)
- [x] `.githooks/pre-commit` and `.githooks/commit-msg` pass on commit
