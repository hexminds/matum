---
title: Synchronize Charter Scope and Non-Goals with Implemented Capabilities (CM-04)
adr_id: ADR-0074
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# ADR-0074 Synchronize Charter Scope and Non-Goals with Implemented Capabilities (`CM-04`)

## Status

`Accepted` (2026-12-31 user approved; `docs/01-charter.md` §1/§3.1/§3.2/§3.3/§8 and `docs/plan/next-phase-plan.md` synchronized, `CM-04` marked Done).

## Background and Problem

`docs/01-charter.md` (v0.11, `last_reviewed: 2026-12-30`) still contains several factual statements that have drifted behind the repository's accepted ADRs and implemented codebase:

1. **Self-hosted compiler identity (§1)**: Mentions only single-file `matumc.mtm` (L1), omitting the 28-module L2 self-hosted compiler (`compiler/src/`), which is now the primary bootstrap target (`python tools/verify.py --bootstrap`).
2. **Optimization stance (§1 & §3.2)**: Still states "does not pursue optimization" and lists optimization passes (constant propagation, register allocation) as a non-goal. In reality:
   - C11 defaults to `-O1` (`CM-09` / `TC-0334`) with Block-Argument SSA constant folding, DCE, leaf inlining, `noalias`, conservative bounds-check elimination, linear-scan register allocation, parallel-copy elimination (`ADR-0029`, `ADR-0064`), and backend peephole/strength-reduction (`CM-09b` / `TC-0335`).
   - L2 supports `-O1` basic-block peephole, strength reduction, wide copies, and leaf register caching (`CM-17`～`CM-19`, `ADR-0073`).
3. **Memory management wording (§3.2)**: Still mentions `new`/`delete` manual management, which were **removed** by `ADR-0062` / `TC-0272` and replaced by explicit `Allocator` / `NonBlockingAllocator` / `Arena` / `linear` / `errdefer`.
4. **Target platforms (§3.1, §3.2, §8)**:
   - Still describes `macOS x86_64` hosted target as "under implementation, not yet usable", although `MAC-01`～`MAC-14` (`ADR-0054`) have landed and passed on macOS host.
   - Omits `--target=uefi` (`ADR-0031` / `TC-0284`).
5. **Already-implemented features listed as pending (§3.2 & §3.3)**:
   - Package management & dependency resolution (`T-16`: `matum.toml`/`matum.lock`, SemVer solver, `--resolve`/`--fetch`/`--verify-lock`, `core`/`alloc`/`std`) is implemented, and the legacy `module` keyword was retired (`TC-0254` / `TC-0338`).
   - `Allocator` trait v1 full signature family, `VecCore`, and `Arena` reference implementations (`TC-0122`, `TC-0125`, `TC-0269`, `TC-0270`) are implemented (only `dyn Trait`, closures, and macros remain unimplemented).
   - Monomorphized generics (`TC-0101`) and restricted function pointers (`TC-0097`) are implemented.

**None of the architectural invariants `I-01`～`I-12` are modified by this ADR.**

## Constraints

- **I-07 (Docs match implementation)**: Documentation must neither claim unimplemented features as done nor falsely declare implemented features as absent.
- **I-10 (ADR first)**: Editing `docs/01-charter.md` is an L3 change requiring an `Accepted` ADR and explicit user approval.
- **P-04 (Docs as fact)**: Keep unimplemented items (e.g., `dyn Trait`, closures, macros, ARM64/RISC-V, LLVM-class loop auto-vectorization) explicitly listed as out of scope or future work.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **A. Update charter scope/non-goals to match current implementation (keep `I-01`～`I-12` untouched)** | Eliminates factual drift across §1/§3.1/§3.2/§3.3/§8; keeps AI and human contributors aligned with real constraints | Requires an L3 ADR and one-time charter review | **Accepted** |
| **B. Leave `docs/01-charter.md` frozen as historical text** | Zero charter edit effort | Directly violates `I-07` and `P-04`; misleads contributors into treating `-O1`, `Allocator`, `T-16`, generics, and `fn` pointers as forbidden | Rejected |
| **C. Rewrite the charter and also alter invariants (`I-01`～`I-12`)** | Broad cleanup | Unnecessary risk; invariants remain valid and unchanged | Rejected |

## Decision

Adopt **Option A**: update only factual scope and non-goal descriptions in `docs/01-charter.md` (§1, §3.1, §3.2, §3.3, §8) and mark `docs/plan/next-phase-plan.md` as historical/superseded by `docs/plan/compiler-maturity-plan.md` for ongoing execution, while preserving `I-01`～`I-12` verbatim.

### Exact Code / Usage Reflection (Do vs. Do Not)

Recommended current Matum idioms reflected by the updated charter (explicit allocator + `-O1` SSA default + no `new`/`delete`):

```matum
import "alloc::heap";

fn sum_slice(xs: Slice(i32)) -> i32 {
    let mut acc: i32 = 0;
    for (let mut i: usize = 0; i < xs.len(); i = i + 1) {
        acc = acc + xs[i];
    }
    return acc;
}
```

Removed legacy pattern that must no longer be described as current in the charter (`ADR-0062` / `TC-0272`):

```matum
// Rejected by both C11 and L2 frontends after ADR-0062:
let p: pointer(i32) = new i32;
delete p;
```

## Negative Consequences

- Updating `docs/01-charter.md` increments its version (`0.11` → `0.12`) and updates a high-authority document.
- Narrowing the optimization non-goal requires clearly stating that heavy LLVM-style loop optimizations and automatic vectorization remain outside current scope so contributors do not expand scope unchecked.

## Review Triggers

1. When a new P3 feature (`CM-13` `comptime`, `CM-14` bitfields, `CM-15` `dyn Trait`, or `CM-16` SIMD/AVX2) transitions from `Proposed` to `Accepted` and lands in both frontends.
2. When a new target architecture (e.g., ARM64 or RISC-V) is formally approved via ADR.
3. When any invariant `I-01`～`I-12` itself requires modification (must open a separate L3 ADR).

## Invariant Compliance Check

- **I-01**～**I-12**: All preserved verbatim; this ADR specifically restores compliance with **I-07** and **I-10**.

## Traceability

- Related plan item: `CM-04` (`docs/plan/compiler-maturity-plan.md`).
- Related ADRs: `ADR-0026`, `ADR-0028`, `ADR-0029`, `ADR-0031`, `ADR-0034`, `ADR-0054`, `ADR-0058`～`ADR-0064`, `ADR-0073`.
