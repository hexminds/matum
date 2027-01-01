---
card_id: TC-0354
title: Unify compiler stage naming to matumc-stage{0,1,2,3} and emit final bootstrap/matumc
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T19:22:00+08:00
adr: ADR-0081
requirements: [NFR-01]
---

# TC-0354 — Unified Compiler Stage Naming (`matumc-stage{0,1,2,3}` → `matumc`)

## 1. Goal

Implement [ADR-0081](../../docs/adr/0081-unified-compiler-stage-naming.md) (once `Accepted`):
1. Rename C11 host/seed compiler binary from `matumc[.exe]` to `matumc-stage0[.exe]`.
2. Rename bootstrap stage binaries from `bootstrap/stage{1,2,3}[.exe]` to `bootstrap/matumc-stage{1,2,3}[.exe]` (POSIX: `bootstrap/matumc-stage1`, `bootstrap/s2/matumc-stage2`, `bootstrap/s3/matumc-stage3`).
3. After binary fixed-point check (`matumc-stage2 == matumc-stage3`), copy the verified binary to `bootstrap/matumc[.exe]`.
4. Update `tools/verify.py` step labels to `build (stage0)`, `test (stage0)`, `bootstrap (stage1→2→3)`, and `test (self-hosted)` (removing legacy `test (L2)`).
5. Update `tools/build.py`, `tools/env_config.py`, `tools/test.py`, `tests/**`, and controlled docs (`docs/operations.md`, `AGENTS.md`, `docs/adr/README.md`).

## 2. Five-Element Design Plan

### 2.1 Changes and Whitelist Files

- **Build**: `CMakeLists.txt` (target output name `matumc-stage0`)
- **Tools**: `tools/build.py`, `tools/env_config.py`, `tools/bootstrap.py`, `tools/verify.py`, `tools/test.py`, `tools/doctor.py` (if referencing `matumc.exe`)
- **Tests**: `tests/**` files containing `SkipCompiler: 'stage3'`, `is_l2`, or `stage3.exe` path constants
- **Docs**: `docs/adr/0081-unified-compiler-stage-naming.md` (`Accepted`), `docs/adr/README.md`, `docs/operations.md`, `AGENTS.md` (bump versions `+0.1`)

### 2.2 Technical Approach

- In `CMakeLists.txt`, keep `project(matumc ...)` or target name minimal and set `OUTPUT_NAME matumc-stage0` (cleanest diff, avoids touching all `target_*` calls).
- In `tools/bootstrap.py`, emit `matumc-stage{1,2,3}[.exe]`, verify `SHA256(stage2) == SHA256(stage3)`, then `shutil.copy2` stage3 to `bootstrap/matumc[.exe]`.
- In `tools/env_config.py`, prefer `build/{debug,release}/matumc-stage0[.exe]` and fall back to legacy `matumc[.exe]` only if needed? Pre-1.0 rule: no historical compatibility required — cleanly switch to `matumc-stage0[.exe]` (and `bootstrap/matumc[.exe]` when explicitly targeted).
- In `tests/`, use an unambiguous predicate for self-hosted compiler (e.g. `Path(comp).stem in {"matumc", "matumc-stage1", "matumc-stage2", "matumc-stage3"}` or matching `not "matumc-stage0" in name`) so `matumc-stage0` is never mistaken for self-hosted `matumc`.

### 2.3 Compatibility and Impact

- Pre-1.0 project: no backwards-compatibility guarantee for old binary names (`AGENTS.md` §3).
- External toolchain (`tatum`, `tatum-link`) is untouched; hyphen style aligns with `tatum-link`.
- Zero compiler semantic or codegen changes (`src/` and `compiler/src/` untouched).

### 2.4 Rejected Alternatives and Rationale

- **`matumc0` + unprefixed `stage{1,2,3}`**: creates mental drift (`matumc0` ↔ `stage0`) and inconsistent prefixing across artifacts.
- **Keeping C11 as `matumc.exe` and self-hosted as `stage3.exe`**: misleads users about which compiler is the deliverable.

### 2.5 Verification Method and Expected Value Source

- `python tools/verify.py --bootstrap` exits `0` with:
  - `build (stage0)` producing `build/release/matumc-stage0.exe`
  - `bootstrap (stage1→2→3)` passing `matumc-stage2.exe == matumc-stage3.exe` and emitting `bootstrap/matumc.exe` with identical SHA-256
  - `test (stage0)` passing 100% of C11 suites
  - `test (self-hosted)` running `bootstrap/matumc.exe` and passing 100% of self-hosted suites
- Zero stale `test (L2)` labels in `tools/verify.py`.

## 3. Acceptance Criteria

- [x] `ADR-0081` marked `Accepted` and registered in `docs/adr/README.md`.
- [x] `build/release/matumc-stage0[.exe]` built by `tools/build.py`.
- [x] `bootstrap/matumc-stage{1,2,3}[.exe]` and verified `bootstrap/matumc[.exe]` emitted by `tools/bootstrap.py`.
- [x] `tools/verify.py --bootstrap` prints `stage0` / `bootstrap (stage1→2→3)` / `self-hosted` and exits `0` with 0 failures.

## 4. Verification Evidence (2027-01-01)

`python tools/verify.py --bootstrap` → `VERIFY OK` (216.75s):
- Gates: `check_docs`, `doc_version` (138 locked docs), `check_copyright` (144 files), `check_drift`, `gen_ai_index`, `check_context_budget`, `docs_site_selftest`, `docs_site` — all `PASS`.
- `build (stage0)`: linked `build/release/matumc-stage0.exe`.
- `bootstrap (stage1→2→3)`: 28 modules, `matumc-stage2.exe == matumc-stage3.exe -> matumc.exe`, SHA-256 `95F55CC496AEC873C3A4FC0BB1513EC7FDBBF9EE2B69D3C17A71A02B8A0DA498` (82.61s).
- `test (stage0)` (`build/release/matumc-stage0.exe`): 62 suites, `1186/1186 passed`, 0 failed.
- `test (self-hosted)` (`bootstrap/matumc.exe`): 62 suites, `917/917 passed`, 0 failed.
