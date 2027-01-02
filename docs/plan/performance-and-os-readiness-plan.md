---
title: Matum Performance & OS/BIOS/UEFI Readiness Plan
doc_id: PERF_OS_PLAN
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: false
---

# Matum Performance & OS/BIOS/UEFI Readiness Plan

This derived execution plan provides cross-session continuity for Matum's next stage under the explicit priority order **Performance > Safety > Control > Simplicity** ([plan/roadmap.md](./roadmap.md) §3).

> Role: `source_of_truth: false` (derived execution plan). Authoritative phases & gates live in [plan/roadmap.md](./roadmap.md), latest measured baselines in [development-status.md](../development-status.md), and defects in [tracking/bug-log.md](../../tracking/bug-log.md).
> Supersedes the completed `CM-01`–`CM-22` board in [compiler-maturity-plan.md](./compiler-maturity-plan.md) for new work.

---

## 1. Starting Context (2027-01-02)

- **Design goal**: Low-level systems programming language targeting **OS kernels (`atalanta`), BIOS (8086 real-mode ROM), and UEFI**, with **performance as priority #1** (not a minimalist teaching toy).
- **SSA baseline (`TC-0384`)**: Runtime `incomplete = 1` hits across all 28 modules of `compiler/matum.toml` reached **0** (`tracking/ssa-fallback-audit.md` §13), while `src/ir/irgen.c` still holds 62 static `incomplete = 1` lines:
  - **11 unconditional feature gaps** (user/kernel/UEFI constructs not exercised by `compiler/matum.toml`): Batch A (`TC-0385`, 6 sites) and Batch B (`PO-02`, 5 sites).
  - **~46 defensive cascading branches** (`else if (cx->ssa_on && cx->ssa_func)` when a sub-operand is already invalid).
  - **5 intentional cold-path / architectural boundaries** (`L2754` `i128`↔float, `L9342` inline `asm`, `L5411` bounds panic, `L2817` non-scalar `lea`, `L11886` non-SSA param guard).
- **L2 monolith**: `compiler/src/codegen_x64.mtm` grew back to **13,184 lines** (up from 10,815 after `CM-11`).
- **Dual-frontend delta**: Latest full baseline shows `stage0` **1273/1273** vs `matumc` **993/993** (280 tests difference), with `stage0` running Block-Argument SSA + linear-scan regalloc + AVX2/FMA auto-vectorization while `matumc` runs AST direct lowering + `asm_peephole.mtm` ([ADR-0073](../adr/0073-l2-ir-and-ssa-strategy.md)).

---

## 2. Progress Board (Cross-Session Continuity)

| Phase | Slice ID | Topic | Precondition | Status | Task Card / ADR |
| --- | --- | --- | --- | --- | --- |
| P1 | **PO-01** | Close unconditional SSA fallbacks **Batch A** (6 sites: `L7026` `cstr`, `L6009` `str.len`, `L6057`/`L8508` packed bitfields R/W, `L8254`/`L8629` `dyn Trait` 16B copies) | `TC-0384` | **Done** (`TC-0385`; `cstr` & packed bitfield R/W confirmed complete in SSA, `str.len` & `dyn Trait` copies dual-emitted, full `str` param/`dyn` call covered in `PO-02`) | [TC-0385](../../tracking/task-cards/TC-0385-ssa-batch-a-cstr-strlen-bitfield-dyn.md) |
| P1 | **PO-02** | Close unconditional SSA fallbacks **Batch B** (5 sites: `L5222`/`L5796` `dyn Trait` cast & call, `L7710`/`L8004` tuple `match` & payload offset, `L9087` dynamic `Result` `errdefer` return) | `PO-01` | Pending | — |
| P1 | **PO-03** | Multi-dimensional OS/low-level benchmark suite (`benchmarks/`: memcpy/memset, integer bitops/hash, pointer/array traversal with bounds-check elim, indirect/`dyn Trait` dispatch) comparing `stage0 -O1`, `matumc -O1`, and MSVC/GCC `-O2` | — | Pending | — |
| P1 | **PO-04** | Re-evaluate [ADR-0073](../adr/0073-l2-ir-and-ssa-strategy.md) triggers using `PO-03` numbers; split `compiler/src/codegen_x64.mtm` (13,184 lines) further | `PO-03` | Pending | Revisit `ADR-0073` |
| P2 | **PO-05** | SSA optimizer upgrades (LICM, GVN/CSE, `#[inline(always)]`/`#[inline(never)]`, `Result`/`?` cold-branch layout) | `PO-01`, `PO-03` | Pending | Needs ADR |
| P2 | **PO-06** | Explicit low-level performance primitives (`#[cold]`/`#[hot]`, explicit SIMD intrinsics with `--target-feature`, unaligned R/W & `prefetch`) | `CM-16` | Pending | Needs ADR |
| P2 | **PO-07** | Zero-runtime-cost SPARK-style static kernel checks (static ISR/kernel stack-frame budget check, non-blocking allocator & XMM-dirty enforcement, structured inline-asm clobber validation) | `CM-22` | Pending | Needs ADR |
| P3 | **PO-08** | Upgrade DWARF from line-only (`.debug_line`) to minimal variable/parameter/stack-frame `.debug_info`/`.debug_abbrev` (with `tatum`) | `CM-10` | Pending | Needs ADR |
| P3 | **PO-09** | Cross-platform & doc alignment: confirm `build-macos` CI & macOS `dynamic_trait` emission, finish `std.sys` legacy shim removal (`RISK-31`), sync `charter.md` §2/§3.2 and `high-level-design.md` §3 (`28 modules`, generics, `dyn Trait`), audit `1273 vs 993` test delta | — | Pending | `T-12` audit |

---

## 3. Cross-Session Handoff SOP

1. Check §2 progress board for the first `In Progress` or `Pending` slice whose preconditions are met.
2. Create `tracking/task-cards/TC-XXXX-*.md` with the five-element design plan and file whitelist before editing code.
3. For any contract/IR/CLI/keyword change (`PO-05`–`PO-08`), draft and obtain an `Accepted` ADR first (`I-10`).
4. Verify at closeout: `python tools/verify.py` (C11-only) or `python tools/verify.py --bootstrap` (if `compiler/src/` or dual-frontend changed); after docs-only edits, run `python tools/verify.py --gates-only`.
5. Update §2 status, `docs/development-status.md` (when new baselines are measured), and `.ai/sessions/SESSION-*.md`, bumping modified controlled docs via `python tools/doc_version.py --bump`.
