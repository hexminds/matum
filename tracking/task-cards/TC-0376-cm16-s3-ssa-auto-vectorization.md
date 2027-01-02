---
id: TC-0376
title: CM-16 S3 — C11 SSA automatic loop vectorization behind +avx2 / +fma
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T14:08:00+08:00
adr: ADR-0084
---

# TC-0376: CM-16 S3 — C11 SSA Auto-Vectorization (`+avx2`, optional `+fma`)

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/ssa.h` & `src/ir/ssa.c` — add platform-independent `SsaVecOpKind`, `SsaVecOp`, `SsaVecLoop` types and `ssa_analyze_f64_vec_loop(const SsaFunc *sf, int enable_fma, SsaVecLoop *out)`. No x86 register names or assembly mnemonics in `src/ir/` (`I-02`).
   - `src/backend/x64_ssa.h` & `src/backend/x64_ssa.c` — add `x64_ssa_set_target_features(int mask)`; when `TARGET_FEAT_AVX2` is set and `ssa_analyze_f64_vec_loop` succeeds, emit a 4-wide AVX2 vector pre-loop at the preheader-to-header edge using 256-bit packed `f64` operations (`vaddpd`/`vsubpd`/`vmulpd`/`vdivpd`, optional `vfmadd213pd` when `TARGET_FEAT_FMA` is set), horizontal reduction, `vzeroupper`, and clean fallthrough into the existing scalar tail loop.
   - `src/backend/x64_ir.c` — forward `g_target_features` into `x64_ssa_set_target_features(mask)` inside `x64_emit_set_target_features`.
   - `tests/avx2_vec/` (`meta.json`, `test.py`) — new test suite verifying assembly output (`vaddpd`/`vmulpd`/`vdivpd` with `+avx2`, `vfmadd213pd` only with `+avx2,+fma`, zero `v*pd`/`vfmadd*` under default flags) and runtime correctness on edge trip counts (`0`, `1`, `3`, `4`, `5`, `7`, `8`, `100`) and `compute_pi` when the host CPU supports AVX2/FMA.
   - `docs/plan/compiler-maturity-plan.md` — bump version and mark `CM-16` S3 Done on closeout.

2. **Technical approach**:
   - Recognize single-block counted `i64` loops (`i = init; while (i < n) { ...; i = i + 1; }`) with a single `f64` additive reduction (`sum = sum + expr`) whose body DAG consists solely of pure `f64` arithmetic (`+`, `-`, `*`, `/`, unary `-`), `i64 -> f64` cast of the induction variable, loop-invariant `f64` block params, and float literals. No memory accesses, calls, or branches inside the loop body -> zero aliasing hazard by construction.
   - Platform-independent FMA fusion: when `enable_fma != 0`, fold an `SSAVEC_ADD` whose operand is produced by a single-use `SSAVEC_MUL` into `SSAVEC_FMA(a, b, c)` representing `a * b + c`.
   - Backend preserves all live scalar values across the vector loop by snapshotting invariant `f64` values, `iv`, `bound`, `sum`, and `xmm0`–`xmm15` (if needed) on entry, using a 32-byte-aligned stack scratch area for vector spills and `[0.0, 1.0, 2.0, 3.0]` / `[4.0, 4.0, 4.0, 4.0]` initialization (position-independent, no extra `.rodata` dependencies across COFF/ELF64/Mach-O).
   - After horizontal reduction and `vzeroupper`, write updated `iv` and `sum` back and restore saved invariant scalar values before falling through to the untouched scalar loop header to execute the remaining `0..3` iterations.

3. **Compatibility & impact**:
   - Default flags (baseline `sse2`) emit zero AVX/FMA instructions; existing output is unchanged.
   - `+avx2` without `+fma` emits AVX2 packed instructions and zero `vfmadd*`.
   - `+avx2,+fma` emits AVX2 packed instructions plus `vfmadd213pd`.
   - Per `ADR-0084` (`3C` / `4A`) and `ADR-0073`, L2 (`matumc`) retains semantically identical scalar codegen.

4. **Rejected alternative**:
   - General memory-access loop auto-vectorization with runtime overlap checks in the same slice — adds substantial alias-analysis and prologue-branching complexity; pure counted `f64` reduction loops cover `benchmarks/pi` and numeric kernels safely as a self-contained slice.
   - Emitting hardcoded `compute_pi` pattern matching — rejected in favor of a general pure-DAG vector loop analyzer up to 32 ops.

5. **Verification & expected value source**:
   - Expected numeric results computed from exact mathematical sums / reference scalar runs (`n = 0, 1, 3, 4, 5, 7, 8, 100`, plus `compute_pi` midpoint Riemann sum).
   - Assembly assertions verify `vaddpd`/`vmulpd`/`vdivpd` presence under `+avx2`, `vfmadd213pd` presence under `+avx2,+fma` and absence under `+avx2` alone, and zero AVX instructions under default flags.
   - Run `python tools/format.py` on modified C files, then `python tools/verify.py --bootstrap`.

## Acceptance Criteria

- [x] `src/ir/` stays free of x86 register names and assembly mnemonics (`I-02`).
- [x] Under default flags, zero AVX2/FMA instructions are emitted.
- [x] Under `-O1 --target-feature=+avx2`, eligible counted `f64` reduction loops emit AVX2 packed `v*pd` instructions and zero `vfmadd*`.
- [x] Under `-O1 --target-feature=+avx2,+fma`, FMA-eligible expressions emit `vfmadd213pd`.
- [x] Runtime results match scalar execution for `n = 0, 1, 3, 4, 5, 7, 8, 9, 100`, negative start `-3..5`, and `compute_pi`.
- [x] Dual-frontend `avx2_vec` suite passes on both `stage0` (`12/12`) and `bootstrap/matumc.exe` (`2/2`); pre-existing L2 Win64 mixed-GP/XMM `f64` caller bug logged as `BUG-184`.
