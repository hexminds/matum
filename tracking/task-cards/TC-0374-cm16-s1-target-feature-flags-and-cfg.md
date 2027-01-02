---
id: TC-0374
title: CM-16 S1 — Fine-grained --target-feature flags, validation, and #[cfg(target_feature = "...")]
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T13:15:00+08:00
adr: ADR-0084
---

# TC-0374: CM-16 S1 — `--target-feature` CLI flags & `#[cfg(target_feature = "...")]`

## Five-Element Design Plan

1. **Changes & files**:
   - `src/platform/platform.h` — add `TargetFeatureBits` enum (9 canonical x86-64 features) and `int target_features;` to `CfgTargetInfo`.
   - `src/parser.c` — default `TARGET_FEAT_SSE2`; support `target_feature = "<name>"` in `cfg_key_value_ok` and `eval_cfg_predicate`.
   - `src/main.c` — parse repeatable `--target-feature=<list>` (`+feat`/`-feat` comma-separated), track `explicit_on`/`explicit_off`, expand implications, reject unknown/malformed/conflicting/baseline-disable flags verbatim per `ADR-0084`, and populate `cfg_info.target_features`.
   - `compiler/src/parser.mtm` — add `g_cfg_target_features` + `set_cfg_target_features(mask: i32)` and `target_feature` predicate matching C11 verbatim.
   - `compiler/src/driver.mtm` — parse `--target-feature=<list>` with identical validation/implication/contradiction rules and pass mask to `parser::set_cfg_target_features`.
   - `tests/cfg/test.py` — add dual-frontend positive and `compile_error` cases for default baseline, `+popcnt,+bmi1,+lzcnt`, `+avx2,+fma` implications, repeatable override (`+popcnt` then `-popcnt`), and all 5 verbatim error diagnostics.
   - `docs/plan/compiler-maturity-plan.md` — mark `CM-16` `In Progress (S1 TC-0374)`.

2. **Technical approach**:
   - Collect all `+feat`/`-feat` tokens across repeated `--target-feature=` flags into `explicit_on` and `explicit_off` bitmasks (later token for the same feature overrides earlier).
   - After CLI parsing completes: reject `-sse2` on x64; expand implications (`sse4.2->sse2`, `bmi2->bmi1`, `avx->sse4.2`, `avx2->avx`, `fma->avx`) from `explicit_on`; reject any dependency edge where `(explicit_on & dep) && (explicit_off & req)`.
   - Zero host CPU sniffing (`native` is rejected as unknown), preserving `I-05` determinism.

3. **Compatibility & impact**:
   - Default invocation (no `--target-feature`) keeps `TARGET_FEAT_SSE2` only — 100% identical to prior behavior.
   - No codegen changes in S1 (hardware/fallback scalar ops are S2; C11 SSA auto-vectorization is S3).

4. **Rejected alternative**:
   - Applying `+feat`/`-feat` directly into a single bitmask during loop iteration without tracking `explicit_on`/`explicit_off`, which would silently permit contradictory states such as `+avx2,-avx`.

5. **Verification & expected value source**:
   - Expected truth table and verbatim error strings come directly from `ADR-0084` Decision 1.
   - Run `python tools/format.py` on modified C files, then `python tools/verify.py --bootstrap` (docs gates + `stage0` + fixed point + self-hosted full suite).

## Acceptance Criteria

- [x] Default flags evaluate `target_feature = "sse2"` as true and the other 8 features as false on both frontends.
- [x] `--target-feature=+popcnt,+bmi1,+lzcnt` enables only those three (plus `sse2`).
- [x] `--target-feature=+avx2,+fma` implicitly enables `avx`, `sse4.2`, and `sse2`.
- [x] `--target-feature=+popcnt --target-feature=-popcnt` overrides to disabled.
- [x] All 5 negative diagnostics match verbatim on both frontends (`native`, missing prefix, `+avx2,-avx`, `-sse2`, invalid `#[cfg]` value).
- [x] `python tools/verify.py --bootstrap` exits `0`.

## Verification Output

- `python tools/verify.py --bootstrap`: **`VERIFY OK`** (`181.51s`):
  - 10/10 gates PASS (`check_docs`, `doc_version` 140 locked docs, `clang_format` 3 files).
  - `bootstrap (stage1→2→3)` PASS: `28 modules`, SHA256 `F6FC38BEFDEE4C539769126B8E61D7327A1AE9A0F42AC50C65FC00EA031D0215` (`62.72s`).
  - `test (stage0)`: `65 suites | 1249/1249 passed | 0 failed` (`cfg 55/55`).
  - `test (self-hosted)`: `65 suites | 979/979 passed | 0 failed` (`cfg 55/55`).
