---
title: L2 Compiler IR and SSA Strategy (CM-20)
adr_id: ADR-0073
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# ADR-0073 L2 Compiler IR and SSA Strategy (`CM-20`)

## Status

`Accepted` (2026-12-31 user approved; `docs/05-high-level-design.md` §3 synchronized and `CM-20` marked Done).

## Background and Problem

The C11 host compiler (`src/`) and the self-hosted L2 compiler (`compiler/src/`) currently diverge in their lowering pipelines:

1. **C11 host frontend (`src/`)**: Uses a three-layer AST → IR/Block-Argument SSA → x86-64 pipeline (`src/ir/ir.c` 557 lines, `src/ir/irgen.c` 10,433 lines, `src/ir/ssa.c` 2,995 lines, `src/backend/x64_ir.c` 3,941 lines, `src/backend/x64_ssa.c` 1,396 lines). Default `-O1` (`CM-09`, `TC-0334`) runs SSA constant folding, DCE, leaf inlining, linear-scan register allocation, parallel-copy elimination, `noalias`, and conservative bounds-check elimination (`ADR-0029`, `ADR-0064`).
2. **L2 self-hosted compiler (`compiler/src/`)**: Lowers AST directly to x86-64 assembly (`codegen_x64.mtm` 10,861 lines after `CM-11` extracted 14 acyclic helper modules, totaling 27 `.mtm` files). Optimization under `-O1` (`CM-17`～`CM-19`) is implemented as a target-level basic-block peephole and leaf-register cache pass in `asm_peephole.mtm` (1,697 lines).
3. **Measured baseline (`benchmarks/pi`, `SESSION-20261231-27`)**:
   - `C (MSVC /O2)`: `88.40ms`
   - `Rust (rustc -C opt-level=3)`: `89.77ms`
   - `Matum (release matumc, -O1)`: `1144.13ms`
   - `Matum (bootstrap l2_stage3, -O0)`: `1384.42ms`
   - `Matum (bootstrap l2_stage3, -O1)`: `959.98ms`
   - In `compute_pi`, L2 `-O1` already achieves zero `[rbp - N]` memory traffic inside the hot loop (locals cached in `xmm6..xmm12`, `xmm5`, `r8`/`r9`). The remaining gap vs. C/Rust is dominated by the serial `divsd` → `addsd` latency chain rather than missing scalar register allocation.
4. **Remaining architectural debt**:
   - `CM-12` (`ADR-0072` Accepted) has completed S1/S1b/S1c dialect emitter hooks, while **S2** (flipping `g_default_abi` to SysV AMD64 on Linux/macOS) and **S3** (deleting `convert_masm_to_linux`) are still pending Linux host verification.
   - Because `codegen_x64.mtm` still contains ~10.8k lines of mutually recursive AST lowering (`emit_expr` / `emit_stmt` / `emit_match` / `expr_type_tag`), introducing a full SSA pass now would overlap with the ongoing ABI/dialect transition.

## Constraints

- **I-02 (Platform-independent IR)**: If an IR is introduced in L2, it must not leak x86-64 register names or assembler dialects.
- **I-05 (Determinism & bootstrap fixed-point)**: Every change in `compiler/src/` must produce byte-identical output and pass `python tools/verify.py --bootstrap`.
- **I-06 / P-06 (Zero extra dependencies)**: No external IR libraries or code generators.
- **ADR-0070 (Full-source trusted bootstrap)**: Keep the audited L2 bootstrap TCB as small and verifiable as practical.
- **ADR-0072 (`CM-12`)**: Complete SysV default ABI migration without compounding two high-risk compiler rewrites at the same time.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Recommended)**: Keep AST-direct lowering in L2 + maintain `asm_peephole.mtm` for now; defer L2 IR/SSA until explicit triggers are met | Smallest bootstrap TCB (`ADR-0070`); zero regression overlap with `CM-12` S2/S3; L2 `-O1` already outperforms C11 `-O1` on `benchmarks/pi` (`959.98ms` vs `1144.13ms`); low fixed-point verification cost | Cannot reuse C11 SSA passes (`noalias`, bounds-check elimination, cross-block DCE/GVN, leaf inlining); `codegen_x64.mtm` remains ~10.8k lines of mutually recursive emitters | **Recommended** |
| **Option B (Rejected for now)**: Immediately introduce a lightweight TAC/SSA IR layer in `compiler/src/` (porting C11 `ir.c`/`ssa.c`/`x64_ssa.c`) | Unifies C11 and L2 optimization architecture; unlocks cross-block DCE, constant folding, inlining, `noalias`, and bounds-check elimination in L2 | ~4.4k–10k+ lines of new L2 code (C11 `ssa.c` + `x64_ssa.c` alone are 4,391 lines); enlarges bootstrap TCB; high risk of colliding with `CM-12` S2/S3 ABI/dialect changes; poor short-term ROI on current hot-loop benchmark | Rejected (defer to post-`CM-12`) |
| **Option C (Rejected)**: Have L2 link or shell out to C11's `src/ir/ssa.c` optimizer | Reuses existing C11 code without rewriting it | Violates self-hosting independence (`I-05` / `ADR-0004`) by making L2 depend on the C11 host compiler at runtime | Rejected |

## Decision and Rationale

Adopt **Option A (AST-direct + peephole/leaf-cache) as the current L2 architecture**, and **explicitly defer Option B (lightweight L2 IR/SSA)** behind measurable review triggers:

1. **No new L2 IR/SSA layer during `CM-12` S2/S3**: Keep `compiler/src/` compiling AST directly to target-aware assembly via `codegen_target.mtm` hooks (`ADR-0072`) and optimizing `-O1` output via `asm_peephole.mtm`.
2. **Scoped improvements allowed under Option A**: Small, deterministic local rules in `asm_peephole.mtm` (e.g., redundant move/copy folding, strength reduction, leaf register caching) are acceptable while they remain local basic-block transforms with low verification cost.
3. **Clear design boundary for future Option B**: If a review trigger fires, do **not** bolt a second ad-hoc optimizer onto `asm_peephole.mtm`; instead, open a new ADR and implement a minimal, platform-independent TAC/SSA layer in `compiler/src/ir*.mtm` feeding `codegen_target.mtm` emitter hooks directly (as anticipated by `ADR-0072`).

**Why this is falsifiable**: On the current codebase, `benchmarks/pi` shows L2 `-O1` (`959.98ms`) is already faster than C11 `-O1` (`1144.13ms`) despite lacking SSA. Therefore, the claim that "L2 urgently needs SSA to match C11 `-O1` scalar performance" is not supported by measurement. Meanwhile, coupling an IR rewrite with the pending `CM-12` S2/S3 SysV ABI flip would double the blast radius without solving the current bottleneck (serial FP latency / lack of SIMD or loop unrolling, tracked separately under `CM-16`).

## Positive and Negative Examples

### Positive: Keep optimizations local and decoupled from ABI migration (Option A)

```matum
// Good: target-agnostic local peephole rule in compiler/src/asm_peephole.mtm
// Preserves fixed-point determinism and stays independent of SysV ABI flip (CM-12).
// Example: collapse redundant store-reload pair inside the same basic block:
//   mov [rbp - 8], rax
//   mov rax, [rbp - 8]
// becomes:
//   mov [rbp - 8], rax
```

### Negative: Embedding cross-block SSA/ABI assumptions inside text rewriting or coupling rewrites

```matum
// Bad: introducing full Block-Argument SSA rewriting inside codegen_x64.mtm
// while convert_masm_to_linux() still rewrites MASM text post-hoc.
// This mixes IR lowering, register allocation, and syntax translation in one layer,
// violating I-02 and making fixed-point failures impossible to bisect.
```

## Consequences

- **Positive**:
  - Keeps L2 bootstrap TCB smaller and easier to audit (`ADR-0070`).
  - Avoids destabilizing `CM-12` S2/S3 (Linux/macOS SysV ABI migration and deletion of `convert_masm_to_linux`).
  - Focuses compiler-optimization effort on higher-ROI work (e.g., C11 `-O1` maturity, `CM-16` SIMD/unrolling, `CM-10` debug info).
- **Negative**:
  - L2 `-O1` will temporarily lag C11 `-O1` on cross-block optimizations (`noalias`, bounds-check elimination, leaf inlining, cross-block DCE/GVN).
  - `compiler/src/codegen_x64.mtm` remains ~10.8k lines of mutually recursive AST lowering until Option B is revisited.
  - `docs/05-high-level-design.md` §3 must continue marking L2 IR/SSA as absent/deferred (honesty per `P-04`).
- **Neutral / Follow-up**:
  - `docs/05-high-level-design.md` §3 (dual-frontend capability matrix) synchronized and `CM-20` marked `Done` in `docs/plan/compiler-maturity-plan.md`.

## Invariant Compliance

| Invariant | Affected? | Notes |
| --- | --- | --- |
| I-01 | No | No new pipeline stage or reverse dependency introduced. |
| I-02 | No | Avoids mixing IR design with incomplete MASM→Tatum text rewriting (`CM-12`). |
| I-03 | No | No change to language semantics. |
| I-04 | No | External `tatum` / `tatum-link` toolchain unchanged. |
| I-05 | No | Deterministic output and bootstrap fixed-point preserved. |
| I-06～I-12 | No | Zero new dependencies; existing module/platform boundaries intact. |

## Review Triggers

Revisit this ADR and re-evaluate Option B (lightweight L2 TAC/SSA IR) when **any** of the following observable conditions occur:

1. `CM-12` S3 completes (Linux, macOS, and Windows all pass `python tools/verify.py --bootstrap` with `convert_masm_to_linux` deleted).
2. A concrete L2-compiled workload (e.g., kernel hot path, self-hosted compile-time regression, or benchmark suite) measures >25% slower than C11 `-O1` due to missing cross-block optimization, inlining, or bounds-check elimination that `asm_peephole.mtm` cannot express in a local basic-block pass.
3. A security or correctness requirement requires L2 itself (not only C11) to emit `ADR-0064` `noalias` / bounds-check elimination optimizations.
4. `codegen_x64.mtm` incurs 3 or more distinct `BUG-xxx` regressions attributable to mutually recursive AST-direct lowering within a single milestone.

## Related References

- `docs/plan/compiler-maturity-plan.md` (`CM-11`, `CM-12`, `CM-16`～`CM-20`)
- `docs/05-high-level-design.md` §3 (dual-frontend capability matrix)
- `docs/adr/0029-block-argument-ssa-ir.md` (C11 SSA IR contract)
- `docs/adr/0064-ssa-noalias-and-bounds-check-elim.md` (C11 `noalias` and bounds-check elimination)
- `docs/adr/0070-full-source-bootstrap-strategy.md` (full-source trusted bootstrap TCB)
- `docs/adr/0072-l2-driver-boundary-and-sysv-path.md` (`CM-12` S1→S3 emitter hooks)
- `.ai/sessions/SESSION-20261231-27.md` (`benchmarks/pi` measured baseline)
