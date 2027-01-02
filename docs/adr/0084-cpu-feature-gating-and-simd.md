---
title: CPU Feature Gating (--target-feature), Scalar Ops, and SSA Auto-Vectorization
adr_id: ADR-0084
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# ADR-0084 CPU Feature Gating (`--target-feature`), Scalar Ops, and SSA Auto-Vectorization

## Status

`Accepted` (2027-01-02; user-approved **1B + 2A (compile-time only, zero runtime overhead) + 3C + 4A**). Implements roadmap item `CM-16` (`docs/plan/compiler-maturity-plan.md`).

## Background and Problem

`matum` currently targets baseline `x86-64` (SSE2 for scalar `f32`/`f64`) with no CPU feature gating flag, no bit-manipulation intrinsics (`popcnt`, `tzcnt`, `lzcnt`), and no vector/SIMD codegen. Three concrete pressures motivate `CM-16`:

1. **Performance ceiling on scalar FP loops (`benchmarks/pi`).** After `CM-19` (`TC-0317`), `l2_stage3 -O1` keeps all 7 FP locals in `xmm6`–`xmm12` with zero stack spills inside the hot loop (`959.98ms` vs C `/O2` `88.40ms` and Rust `-O3` `89.77ms`). Further closing the gap requires packed SIMD / FMA instructions (`vaddpd`, `vdivpd`, `vfmadd*`) and loop unrolling/vectorization.
2. **Kernel bit-manipulation ergonomics (`atalanta`).** Page allocators (PMM bitmaps), scheduler runqueues, and capability masks routinely need `popcnt`, `tzcnt`, and `lzcnt`. Without compiler support, users either write branchy software loops or drop to inline `asm { ... }`.
3. **Assembler readiness verified.** Inspecting sibling `tatum` (read-only) confirms `src/lang_cpu_tables.c` already defines `popcnt`, `bmi1`, `bmi2`, `fma`, and `avx2`, and `src/lang_insn_tables.c` already contains encoding entries for `popcnt`, `lzcnt`, `tzcnt` (r16/r32/r64), `vmovupd`, `vaddpd`, and `vfmadd132pd`/`vfmadd213pd` (AVX/AVX2 and AVX-512). No upstream assembler blocker is known for `CM-16` (exact VEX encodings will be verified by smoke tests during S3).

However, enabling AVX2/FMA or BMI/POPCNT unconditionally would break:
- Older x86-64 CPUs and minimal VM/emulator configurations lacking `CPUID` bits.
- Early-boot `--target=x64-freestanding` kernels before `CR4.OSXSAVE` and `XCR0[AVX]` are enabled (`#UD` trap on any `v*` instruction).
- Determinism (`I-05` / `NFR-01`) if host-sniffing `native` were allowed.

## Constraints

- `I-01` unidirectional pipeline; `I-02` `src/ir/` must remain free of x86 register names (`xmm`/`ymm`) and assembly mnemonics.
- `I-04` assembly continues through external `tatum` / NASM tooling.
- `I-05` / `NFR-01` determinism: identical inputs and flags must produce byte-identical output regardless of the host CPU executing `matumc`.
- `I-06` dual-frontend parity: identical CLI flags, `#[cfg]` predicates, intrinsic names, verbatim diagnostics, and paired positive/`compile_error` tests. (For S3 auto-vectorization, semantic/output parity holds across both frontends; L2 retains scalar codegen per `ADR-0073` Option A unless Option B is later triggered.)
- `I-07` unimplemented slices must not be documented as live until their task cards complete.
- `I-10` this ADR is `Accepted` prior to any compiler implementation edits.
- `I-12` platform/target isolation: x86-64 feature gates belong in target configuration and `src/backend/`, never scattered as `#ifdef _WIN32`.

## Alternatives Considered

### Decision 1 — CLI & Feature-Gating Surface (`1B` Accepted)

#### Canonical Feature Set & Implication Rules (v1)

Allowed feature tokens in `--target-feature=<list>` (comma-separated `+feat` / `-feat`, applied left to right; repeatable flag merges left to right):

| Feature | Implies | Notes |
| --- | --- | --- |
| `sse2` | — | Always enabled on `x86-64` baseline; disabling `-sse2` on x64 is an error |
| `sse4.2` | `sse2` | SSE4.2 |
| `popcnt` | — | `POPCNT` instruction (`CPUID.01H:ECX.POPCNT`) |
| `bmi1` | — | `TZCNT`, `ANDN`, `BLSI`, `BLSR`, `BLSMSK` |
| `bmi2` | `bmi1` | `PDEP`, `PEXT`, `SHLX`/`SARX`/`SHRX` |
| `lzcnt` | — | `LZCNT` instruction (`ABM`) |
| `avx` | `sse4.2` | 256-bit VEX baseline (requires OS `CR4.OSXSAVE` + `XCR0[AVX]`) |
| `avx2` | `avx` | 256-bit integer/float AVX2 |
| `fma` | `avx` | FMA3 (`vfmadd*`) |

Validation rules (verbatim diagnostics, both frontends):
- Unknown feature name: `unknown target feature '<name>'`
- Missing `+` or `-` prefix / empty token: `invalid target feature specifier '<tok>' (expected +<feature> or -<feature>)`
- Explicit contradiction (e.g., `+avx2,-avx` or `-sse2` on x64): `conflicting target feature flags: '<feat>' is required by '<dependent>'` (and `cannot disable baseline target feature 'sse2' on x86-64`)
- No host sniffing (`native` is rejected as an unknown target feature, preserving `I-05`).

```sh
# Default: baseline x86-64 (sse2 only)
matumc app.mtm -o app.exe

# Fine-grained opt-in
matumc --target-feature=+popcnt,+bmi1,+lzcnt app.mtm -o app.exe
matumc --target-feature=+avx2,+fma app.mtm -o app.exe

# Compile-time gating via #[cfg]
#[cfg(target_feature = "avx2")]
function dot4(a: pointer(f64), b: pointer(f64)): f64 { ... }
```

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: Standard psABI presets (`-march=x86-64\|x86-64-v2\|x86-64-v3`) | Small state space (3 presets); easy to audit | Cannot toggle a single feature like `+popcnt` without pulling in `sse4.2` | Rejected |
| B: **Fine-grained `--target-feature=+feat,-feat`** (with explicit implication & contradiction checks, no `native`) + `#[cfg(target_feature = "...")]` | Maximum control for kernels and benchmarks; allows enabling only `+popcnt` or `+avx2,+fma` cleanly | Larger validation matrix across both frontends (mitigated by a closed table of 9 features) | **Accepted (`1B`)** |
| C: Default to `x86-64-v3` or allow `-march=native` | Fast out of the box on modern dev machines | Breaks older CPUs, early-boot freestanding kernels (`#UD`), and `I-05` determinism | Rejected |

### Decision 2 — Modern Scalar Operations (`2A` Accepted, Compile-Time Only)

- **Strict zero-runtime-overhead rule**: dispatch between hardware instruction and deterministic software fallback is **100% compile-time**. The compiler **must never** emit runtime `cpuid` probes, global feature flags, or indirect dispatch stubs.
- `popcnt` / `tzcnt` / `lzcnt` emit the single hardware instruction when the corresponding feature (`popcnt`, `bmi1`, `lzcnt`) is enabled in `--target-feature`, and emit a deterministic branchless/constant-cost SWAR software fallback when disabled (preserving `tzcnt(0) == 64` and `lzcnt(0) == 64` across all feature sets).
- `cmov*` is baseline `x86-64` and may be emitted opportunistically at `-O1` for simple branchless selects without any feature flag.

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: **Explicit built-in intrinsics (`popcnt`/`tzcnt`/`lzcnt`) with compile-time-only hardware vs deterministic fallback** + opportunistic `-O1` `cmov*` | Zero runtime overhead; portable across all `--target-feature` combinations; avoids pre-BMI1 `rep bsf`/`rep bsr` zero-input UB | Software fallback is slower when the feature flag is omitted; fallback codegen must be tested alongside hardware encoding | **Accepted (`2A`)** |
| B: Hard compile error when calling `popcnt`/`tzcnt`/`lzcnt` without the feature flag | Zero fallback codegen to maintain | Forces callers to wrap every call site in `#[cfg(target_feature = "...")]` | Rejected |

### Decision 3 — SIMD / Vectorization Strategy (`3C` Accepted)

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: Explicit fixed-width vector types/intrinsics (`f64x4`/`f32x8`) | Predictable codegen, bounded scope | Users must rewrite loops explicitly | Rejected |
| B: Library-only inline `asm { ... }` wrappers | Zero compiler changes | Fragile across ABIs; invisible to optimizer | Rejected |
| C: **SSA automatic loop vectorization** (C11 `src/ir/ssa.c` + backend lowering behind `+avx2`, optional `+fma`) | Accelerates existing scalar loops (e.g., `benchmarks/pi` and numeric kernels) without requiring source rewrites | High complexity (trip-count analysis, reductions, alias safety, tail loop); L2 lacks SSA (`ADR-0073`) so L2 emits equivalent scalar code until/unless `ADR-0073` Option B is triggered | **Accepted (`3C`)** |

### Decision 4 — Dual-Frontend Scope & Phasing (`4A` Accepted)

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: **Three incremental slices with dual-frontend parity (`I-06`)**: **S1** (`--target-feature` CLI + validation + `#[cfg(target_feature = "...")]`), **S2** (`popcnt`/`tzcnt`/`lzcnt` compile-time hardware/fallback + `-O1` `cmov*`), **S3** (C11 SSA loop auto-vectorization behind `+avx2` / `+fma`; L2 keeps semantically identical scalar output per `ADR-0073` Option A) | Independently testable, reviewable, and reversible slices; keeps C11 and `matumc` in lockstep for all user-facing flags, predicates, and semantics | More total effort than C11-only; S3 auto-vectorization performance benefit applies to C11 SSA backend first | **Accepted (`4A`)** |
| B: C11-only permanently | Faster initial prototype | Violates `I-06` dual-frontend parity | Rejected |

## Positive / Negative Examples

### Positive: fine-grained `--target-feature` and `#[cfg]`

```sh
# Enable only POPCNT and BMI1 without requiring AVX2
matumc --target-feature=+popcnt,+bmi1 kernel.mtm -o kernel.obj

# Enable AVX2 + FMA (implicitly enables avx -> sse4.2 -> sse2)
matumc --target-feature=+avx2,+fma bench.mtm -o bench.exe
```

```matum
#[cfg(target_feature = "popcnt")]
function has_hw_popcnt(): i32 {
    return 1;
}

#[cfg(not(target_feature = "popcnt"))]
function has_hw_popcnt(): i32 {
    return 0;
}
```

### Positive: compile-time-only `popcnt` / `tzcnt` / `lzcnt`

```matum
function first_set_bit(mask: u64): u64 {
    // Compiled with --target-feature=+bmi1: emits single `tzcnt` instruction.
    // Compiled with default flags: emits deterministic SWAR fallback (returns 64 for mask == 0).
    // ZERO runtime CPUID check or dispatch branch in either case.
    return tzcnt(mask);
}
```

### Negative: rejected feature specs (verbatim diagnostics, both frontends)

```sh
# Host sniffing is forbidden (I-05 determinism)
matumc --target-feature=+native app.mtm
# error: unknown target feature 'native'

# Missing +/- prefix
matumc --target-feature=avx2 app.mtm
# error: invalid target feature specifier 'avx2' (expected +<feature> or -<feature>)

# Conflicting implication
matumc --target-feature=+avx2,-avx app.mtm
# error: conflicting target feature flags: 'avx' is required by 'avx2'

# Disabling baseline x86-64 feature
matumc --target-feature=-sse2 app.mtm
# error: cannot disable baseline target feature 'sse2' on x86-64
```

## Negative Consequences

- Closed table of 9 feature flags with implication/contradiction checks must stay synchronized between C11 and `matumc`.
- Compile-time-only dispatch (`2A`) means a binary compiled with `+avx2` will trap with `#UD` if executed on a CPU lacking AVX2 (or before `CR4.OSXSAVE`/`XCR0[AVX]` is enabled in freestanding kernels).
- SSA automatic loop vectorization (`3C`) is a substantial compiler pass requiring conservative alias checks (`noalias` / non-overlapping proof), reduction handling, and scalar tail loops; bugs in auto-vectorization must never silently miscompile scalar loops.
- Per `ADR-0073`, L2 (`matumc`) has no SSA IR, so S3 delivers identical semantics on both frontends but auto-vectorized machine code on C11 (`-O1 --target-feature=+avx2`) only, unless L2 later adopts Option B.

## Invariant Compliance Check

- `I-01`: compliant — flag parsing in driver, `#[cfg]` and intrinsic checking in frontend/sema, auto-vectorization in `src/ir/ssa.c`, machine encoding in `src/backend/`.
- `I-02`: compliant — `src/ir/` carries platform-independent opcodes (`IR_POPCNT`, `IR_TZCNT`, `IR_LZCNT`, and abstract vector ops in S3), never `ymm0`/`vaddpd`.
- `I-03`: compliant — feature validation and `#[cfg]` pruning complete before backend emission.
- `I-04`: compliant — emitted assembly routes through `tatum` / NASM.
- `I-05`: compliant — `native` is rejected; output is byte-identical for a given `--target-feature` list.
- `I-06`: compliant — S1/S2 require full dual-frontend codegen & test parity; S3 maintains semantic/output parity with L2 scalar fallback documented under `ADR-0073`.
- `I-07`: compliant — this ADR records the accepted target contract; `docs/low-level-design.md` and `docs/plan/compiler-maturity-plan.md` only mark slices live as each task card completes.
- `I-08`: compliant — initial version `0.1`.
- `I-09`: compliant — Markdown source of truth.
- `I-10`: satisfied — `Accepted` before any implementation edits.
- `I-11`: compliant — implementation cards will update `docs/traceability.md`.
- `I-12`: compliant — feature flags stay cleanly separated from host OS checks.

## Review Triggers

- `tatum` rejects any required VEX/AVX2/FMA encoding during S3 smoke tests → log a cross-repo handoff in `../tatum/.ai/inbox/`.
- A real workload requires L2 (`matumc`) itself to emit auto-vectorized AVX2 code → trigger `ADR-0073` Option B review.
- A non-x86 target (`arm64` / `NEON`) becomes active → generalize the feature table and auto-vectorizer target hooks.
