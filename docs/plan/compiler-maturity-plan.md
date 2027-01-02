---
title: Matum Compiler Maturity Hardening Plan (P0–P3)
doc_id: COMPILER_MATURITY_PLAN
version: 0.71
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: false
---

# Matum Compiler Maturity Hardening Plan (P0–P3)

This document supports cross-session continuity as `matum` evolves from a "semantically complete, self-hosted lowering compiler" into a "high-quality, debuggable, maintainable, three-platform-consistent systems compiler."

> Role: `source_of_truth: false` (derived execution plan). Authoritative phases & gates live in [plan/roadmap.md](./roadmap.md), latest measured baselines in [development-status.md](../development-status.md), and defects in [tracking/bug-log.md](../../tracking/bug-log.md).

---

## 1. Progress Board (Cross-Session Continuity)

| Phase | Slice ID | Topic | Precondition | Status | Task Card / ADR |
| --- | --- | --- | --- | --- | --- |
| P0 | **CM-01** | Re-verify Windows full baseline + sync `development-status.md` | — | **Done** (2026-12-31) | [development-status.md](../development-status.md) |
| P0 | **CM-02** | Consume `tatum` `TC-503` receipt; re-verify Ubuntu `tcc 0.9.28rc` 109/109 zero warnings | `tatum` commits `TC-503` | **Done** (2027-01-01; Ubuntu `tcc 0.9.28rc` on `tatum` `f8b47ca2`: `109/109`, 0 errors, 0 warnings; receipt handled and deleted) | [SESSION-20270101-10](../../.ai/sessions/SESSION-20270101-10.md) |
| P0 | **CM-03** | `NP-13` full Linux language suite (close `RISK-02`) | — | **Done** (2027-01-02 `TC-0367`: ubuntu `VERIFY OK` 79.36s, stage0 1193/1193 & self-hosted 941/941, Windows `VERIFY OK` 213.21s 1234/1234 & 965/965, `BUG-179` fixed; earlier progression: matumc Linux host wiring `TC-0362`: stage0 failures 28→7 — `BUG-171` 20 fixed, `BUG-172` fixture assertions 3 fixed, compiler_pkg 43/43 + os_primitives_l2 both hosts; `TC-0364` self-hosted matumc Linux suite 870/902→888/902 — Linux host dialect for explicit targets + POSIX dynamic-vtable emission + fixture gaps; `TC-0365`/`BUG-175` shim port + native SysV default ABI: `compiler_pkg` 43/43, `dynamic_trait` 11/11, `cfg` 46/46; ubuntu self-hosted `872/880` with only external tatum 7 (`abi` dotted-section 4 + `uefi` `LK009` 3) + `extern_let` 1 environment limit; stage0 `1122/1132` with the same 8 plus `freestanding/atalanta_kex_image` 1 and `tmp_isolation/kex_no_asm_left` 1) | [TC-0360](../../tracking/task-cards/TC-0360-cm03-s1-linux-fixture-and-extern-entry.md), [TC-0362](../../tracking/task-cards/TC-0362-matumc-linux-host-default-target.md), [TC-0364](../../tracking/task-cards/TC-0364-matumc-linux-selfhost-suite-bringup.md), [TC-0365](../../tracking/task-cards/TC-0365-cm12-s2-linux-native-sysv-default-abi-and-shim-port.md), [TC-0367](../../tracking/task-cards/TC-0367-cm03-s3-linux-uefi-coff-object-format.md) |
| P0 | **CM-04** | Sync stale controlled docs (`charter.md` §3.2, `next-phase-plan.md`) | — | **Done** (2026-12-31, `ADR-0074` Accepted; invariants `I-01`–`I-12` unchanged) | [ADR-0074](../adr/0074-charter-sync-implemented-capabilities.md) |
| P1 | **CM-05** | P1-a batch 1: clear ptr/fn `lea` `incomplete = 1` in `irgen.c` (`L2365`/`L3422`/`L3446`) | CM-01 | **Done** (2026-12-31) | [TC-0290](../../tracking/task-cards/TC-0290-cm05-ssa-ptr-sub-diff-fnptr.md) |
| P1 | **CM-06** | P1-a batch 2: clear remaining unary/binary/index/field/struct-assign `incomplete = 1` | CM-05 | **Done** (2026-12-31; `TYPE_STR .len` kept as fallback) | [TC-0291](../../tracking/task-cards/TC-0291-cm06-ssa-tuple-range.md) |
| P1 | **CM-07** | P1-a batch 3: clear remaining enum/`match`/`?`/method/bounds/`sret`/`return` `incomplete = 1` | CM-06 | **Done** (2026-12-31; audited 19 sites, dual-emitted all expressible paths) | [TC-0292](../../tracking/task-cards/TC-0292-cm07-ssa-arr-unchecked.md), [TC-0293](../../tracking/task-cards/TC-0293-cm07-ssa-panic.md), [TC-0329](../../tracking/task-cards/TC-0329-cm07-ssa-enum-construct.md)–[TC-0332](../../tracking/task-cards/TC-0332-cm07-ssa-match.md) |
| P1 | **CM-08** | P1-b: wire `ssa_regalloc` (`src/ir/ssa.c`) into `src/backend/x64_ir.c` | CM-05 | **Done** (2026-12-31; `--ssa-regalloc-codegen`, int + `f32`/`f64` XMM) | [TC-0294](../../tracking/task-cards/TC-0294-cm08-ssa-regalloc-backend.md), [TC-0295](../../tracking/task-cards/TC-0295-cm08-ssa-regalloc-float.md) |
| P1 | **CM-08b** | P1-b boost: `x64_ssa.c` parallel-copy elimination & register coalescing | CM-08 | **Done** (2026-12-31; `flt_neg_and_cmp` 568→169) | [TC-0296](../../tracking/task-cards/TC-0296-cm08b-parallel-copy.md) |
| P1 | **CM-09** | P1-c: stabilize & default to `-O1` (const fold/DCE/inline/`noalias`/bounds elim) | CM-07, CM-08b | **Done** (2026-12-31; C11 defaults to `-O1`, explicit `-O0` kept; `BUG-158` fixed) | [TC-0298](../../tracking/task-cards/TC-0298-cm09-opt-level-o0-o1.md)–[TC-0300](../../tracking/task-cards/TC-0300-cm09-s3-manifest-opt-level.md), [TC-0333](../../tracking/task-cards/TC-0333-cm09-fix-ssa-struct-copy-size-and-enum-bind.md), [TC-0334](../../tracking/task-cards/TC-0334-cm09-default-opt-o1.md); [ADR-0029](../adr/0029-block-argument-ssa-ir.md), [ADR-0064](../adr/0064-ssa-noalias-and-bounds-check-elim.md) |
| P1 | **CM-09b** | P1-d: backend peephole, strength reduction, and wide copy | CM-09 | **Done** (2026-12-31; C11 `x64_peephole_optimize` + `x64_ssa.c` + unrolled/offset copies) | [TC-0335](../../tracking/task-cards/TC-0335-cm09b-backend-peephole-sr-wide-copy.md) |
| P2 | **CM-10** | P2-a: minimal DWARF `.debug_line` with `tatum` | ADR approved | **Done** (2027-01-02 `TC-0363`; `ADR-0071` Accepted; S1 `TC-0336` + S2 `TC-0337` C11 `-O0`/`-O1 -g`; S3 `BUG-174` fixed upstream `04f381bf`, `BUG-173` Linux `-g` link forwarding, `BUG-180` fixed via tatum `e0585079` / `TC-533` + matum `%line 1 "<source>"` before hosted `_start`; `ir_ssa/test_cm10_s3_linux_debug_sections` 75/75 with unchanged non-`-g` SHA `995bb1f0…`; ubuntu GDB `break app.mtm:3` stops at `main () at app.mtm:3` with source listing and `bt`/`info line`, `-O1 -g` `break app_o1.mtm:3` hits `calc`; dual-platform `VERIFY OK`; Windows `write_tatum_batch_many` `-g` forwarding closed after `tatum` `dd0763fc` (ADR 0315/`TC-538`), guarded by `ir_ssa/test_cm10_windows_pe_debug_sections` (75/75)) | [ADR-0071](../adr/0071-minimal-dwarf-debug-line.md), [TC-0336](../../tracking/task-cards/TC-0336-cm10-s1-debug-info-line-markers.md), [TC-0337](../../tracking/task-cards/TC-0337-cm10-s2-ssa-debug-line.md), [TC-0363](../../tracking/task-cards/TC-0363-cm10-s3-linux-gdb-source-line.md) |
| P2 | **CM-11** | P2-b: split L2 `compiler/src/codegen_x64.mtm` | — | **Done** (2026-12-31; S1–S12 extracted 14 acyclic submodules, 28 modules total, 18,356→10,815 lines) | [TC-0311](../../tracking/task-cards/TC-0311-cm11-extract-asm-buf-and-target.md), [TC-0318](../../tracking/task-cards/TC-0318-cm11-extract-codegen-abi-and-types.md)–[TC-0328](../../tracking/task-cards/TC-0328-cm11-extract-codegen-atomic.md) |
| P2 | **CM-12** | P2-c: remove L2 `convert_masm_to_linux` / `convert_masm_to_darwin` shims & decide `NP-15` boundary | ADR approved | **Done** (`ADR-0072` Accepted; S1 `TC-0338`, S1b `TC-0339`, S1c `TC-0340` Done; S2 `TC-0365` Done on `linux-x64`; S2b `TC-0371` Done on `darwin-x64`; S3a `TC-0369` Done; S3b `TC-0370` Done; **S3c `TC-0372` Done** — deleted `convert_masm_to_darwin()`, `emit_line_strip_ptr()`, `is_linux_shim_sym()`, `is_darwin_shim_sym()`, fixed POSIX inline-asm `ptr`/`lea [rel ...]` & `dynamic_trait` vtable `lea`, Windows `VERIFY OK`, `silverfox` fixed point + targeted suites green) | [ADR-0072](../adr/0072-l2-driver-boundary-and-sysv-path.md), [TC-0338](../../tracking/task-cards/TC-0338-cm12-s1-dialect-emitter-hooks.md)–[TC-0340](../../tracking/task-cards/TC-0340-cm12-s1c-lea-dialect-emitters.md), [TC-0369](../../tracking/task-cards/TC-0369-cm12-s3-remove-convert-masm-to-linux.md), [TC-0370](../../tracking/task-cards/TC-0370-cm12-s3b-replace-ptr-strip-and-delete-normalize.md), [TC-0371](../../tracking/task-cards/TC-0371-cm12-s2b-darwin-sysv-default-abi.md), [TC-0372](../../tracking/task-cards/TC-0372-cm12-s3c-remove-convert-masm-to-darwin.md) |
| P2 | **CM-17** | L2-opt-a: add `-O0`/`-O1` CLI flags & benchmark guard (`benchmarks/pi`) | CM-09 | **Done** (2026-12-31) | [TC-0308](../../tracking/task-cards/TC-0308-cm17-l2-opt-level-o0-o1.md) |
| P2 | **CM-18** | L2-opt-b: L2 local peephole, strength reduction, wide copy | CM-17, CM-11 | **Done** (2026-12-31; `asm_peephole.mtm` + pow2 shifts + `BUG-153` fix + wide copy) | [TC-0314](../../tracking/task-cards/TC-0314-cm18-l2-asm-peephole.md), [TC-0315](../../tracking/task-cards/TC-0315-cm18-s2-strength-reduction-wide-copy.md) |
| P2 | **CM-19** | L2-opt-c: L2 scalar register caching & hot-loop opt | CM-18 | **Done** (2026-12-31; `benchmarks/pi` `l2_stage3 -O1` 959.98ms vs `-O0` 1384.42ms) | [TC-0316](../../tracking/task-cards/TC-0316-cm19-s1-l2-fp-stack-and-loop-opt.md), [TC-0317](../../tracking/task-cards/TC-0317-cm19-s2-callee-saved-xmm-leaf-regs.md) |
| P2 | **CM-20** | L2-opt-d: evaluate L2 IR / SSA strategy | CM-11, CM-12, ADR approved | **Done** (2026-12-31; `ADR-0073` Accepted: keep Option A AST direct + `asm_peephole.mtm`, defer Option B) | [ADR-0073](../adr/0073-l2-ir-and-ssa-strategy.md) |
| P3 | **CM-13** | Restricted `comptime` and enhanced `static_assert` | ADR approved | **Done** (`ADR-0075` Accepted; S1 `TC-0341`, S2 `TC-0343`, S3 `TC-0344` Done) | [ADR-0075](../adr/0075-restricted-comptime-and-static-assert.md), [TC-0341](../../tracking/task-cards/TC-0341-cm13-s1-const-eval-and-static-assert.md), [TC-0343](../../tracking/task-cards/TC-0343-cm13-s2-scalar-comptime.md), [TC-0344](../../tracking/task-cards/TC-0344-cm13-s3-comptime-array-tables.md) |
| P3 | **CM-14** | Hardware packed bitfields (`packed struct` bitfields) | ADR approved | **Done** (`ADR-0076` Accepted; S1 `TC-0345`, S2 `TC-0346` Done; `BUG-161`/`BUG-162` fixed) | [ADR-0076](../adr/0076-packed-struct-bitfields.md), [TC-0345](../../tracking/task-cards/TC-0345-cm14-s1-packed-bitfield-parse-validate.md), [TC-0346](../../tracking/task-cards/TC-0346-cm14-s2-packed-bitfield-rw.md) |
| P3 | **CM-15** | Zero-heap `dyn Trait` (`{ data_ptr, vtable_ptr }`) | Review ADR-0028/0034 | **Done** (`ADR-0077` Accepted; S1 `TC-0347`, S2 `TC-0349` Done) | [ADR-0077](../adr/0077-zero-heap-dyn-trait.md), [TC-0347](../../tracking/task-cards/TC-0347-cm15-s1-dynamic-trait-parse-validate.md), [TC-0349](../../tracking/task-cards/TC-0349-cm15-s2-dynamic-trait-vtable-dispatch.md) |
| P3 | **CM-16** | CPU feature gating (`--target-feature`), modern scalar ops (`cmov*`/`popcnt`/`tzcnt`/`lzcnt`), SSA auto-vectorization | CM-09b, ADR approved | **Done** (**S1 `TC-0374` Done**, **S2 `TC-0375` Done**, **S3 `TC-0376` Done**; `ADR-0084` Accepted: `1B + 2A + 3C + 4A`; C11 SSA 4-wide AVX2/FMA auto-vectorization for pure counted `f64` reduction loops, `benchmarks/pi` `1196.4ms -> 81.2ms` AVX2 / `101.5ms` AVX2+FMA) | [ADR-0084](../adr/0084-cpu-feature-gating-and-simd.md), [TC-0374](../../tracking/task-cards/TC-0374-cm16-s1-target-feature-flags-and-cfg.md), [TC-0375](../../tracking/task-cards/TC-0375-cm16-s2-bit-intrinsics-and-cmov.md), [TC-0376](../../tracking/task-cards/TC-0376-cm16-s3-ssa-auto-vectorization.md) |
| P3 | **CM-21** | Contextual literal typing + built-in `cstr`/`c"..."` literals | ADR approved | **Done** (**S1 `TC-0352` Done**; **S2 `TC-0355` Done**; [ADR-0079](../adr/0079-contextual-literal-typing-and-extern-str-interop.md) `Accepted` 0.2) | [ADR-0079](../adr/0079-contextual-literal-typing-and-extern-str-interop.md), [TC-0352](../../tracking/task-cards/TC-0352-cm21-s1-contextual-literal-typing.md), [TC-0355](../../tracking/task-cards/TC-0355-cm21-s2-cstr-literals.md) |
| P3 | **CM-22** | Kernel naked/interrupt attributes (`#[naked]`/`#[interrupt]`) & SMP constraints + L2 `dereference(pointer(u8))` write-width audit | ADR approved | **Done** (`ADR-0083` Accepted 1A+2A; write-width audit via `TC-0342` / `BUG-159`; `#[interrupt]` GP save/restore via `TC-0359` / `BUG-168`; S1–S3 via `TC-0373`: dual-frontend 0-arg/`void|()|never` check, `cld` prologue, LLD §13 SMP contract) | [ADR-0083](../adr/0083-naked-interrupt-and-smp-constraints.md), [TC-0342](../../tracking/task-cards/TC-0342-fix-bug159-l2-u8-ptr-store-width.md), [TC-0359](../../tracking/task-cards/TC-0359-interrupt-save-gp-regs.md), [TC-0373](../../tracking/task-cards/TC-0373-cm22-s1-s2-interrupt-contract-and-cld.md) |

---

## 2. Phase Details & Decidable Acceptance Criteria

### P0: Stabilize Baselines & Eliminate Drift
- **CM-01 (Done)**: Windows `python tools/verify.py --bootstrap` exited `0`; numbers and L2 fixed-point SHA256 recorded in [development-status.md](../development-status.md).
- **CM-02**: After `tatum` commits `TC-503`, build `tatum` and `tatum-link` on Linux with `tcc 0.9.28rc` + `-DTATUM_STATIC_LINK=OFF`. Accept: 109/109 zero errors, zero warnings; delete receipt.
- **CM-03 (`NP-13`, Done 2027-01-02)**: All 65 suites pass on Linux host on both frontends after tatum `6144c789` (BUG-093 / TC-454 / TC-499) and L2 `BUG-179` fix (`TC-0367`); `RISK-02` mitigated and `development-status.md` updated. Accept met: `python3 tools/verify.py --bootstrap --force` exits `0` on Linux (and Windows `verify.py --bootstrap` remains green). Dual-frontend call-argument parity reinforced by `TC-0368` (`BUG-178`: C11 implicit struct→pointer decay, `tests/refs/test_struct_arg_decay.mtm` + `compiler_pkg/bug178_stage1_str_param`).
- **CM-04 (Done)**: Align `charter.md` §3.2 and `next-phase-plan.md` with landed capabilities (`NP-07`, `ADR-0067`–`0070`).

### P1: Default SSA Backend & Register Allocation
Original baseline `f1d0392` had **39** `cx->ssa_func->incomplete = 1` fallbacks in `src/ir/irgen.c`, classified into **CM-05** (3 sites: `L2365`/`L3422`/`L3446`), **CM-06** (17 sites), and **CM-07** (19 sites), all completed with `x64_ssa.c` register allocation (`CM-08`), parallel-copy scheduling (`CM-08b`), default `-O1` (`CM-09`), and backend peephole/strength reduction (`CM-09b`).

### P2: Minimal Debug Info & L2 Slimming
- **CM-10**: Minimal DWARF `.debug_line` contract (`ADR-0071`); accept: GDB breaks on source lines and inspects stack frames on ELF64.
- **CM-11 (Done)**: Extracted 14 acyclic submodules from `compiler/src/codegen_x64.mtm` (18,356→10,815 lines).
- **CM-12**: `ADR-0072` defines `NP-15` boundary and native SysV path to remove `convert_masm_to_linux` shim; S2 scope includes the `BUG-175` shim port (user decision 2027-01-02).

### P2-L2: L2 Self-Hosted Compiler Codegen Optimizations
- **CM-17 (Done)**: Added `-O0`/`-O1` CLI flags in `compiler/src/driver.mtm` and benchmark row in `benchmarks/pi/run.py`.
- **CM-18 (Done)**: Local peephole (`asm_peephole.mtm`), power-of-two strength reduction, and wide copies.
- **CM-19 (Done)**: Basic-block FP stack elimination and leaf callee-saved/XMM register caching.
- **CM-20 (Done)**: `ADR-0073` retains Option A (AST direct lowering + `asm_peephole.mtm`), deferring Option B (lightweight TAC/SSA).

### P3: Low-Level Expressiveness Primitives
- **CM-13 (Done)**: Restricted `comptime` and enhanced `static_assert`.
- **CM-14 (Done)**: Hardware packed bitfields (`packed struct` bitfields).
- **CM-15 (Done)**: Zero-heap `dyn Trait` (`{ data_ptr, vtable_ptr }`).
- **CM-16 (Done)**: CPU feature gating (`--target-feature`), modern scalar instructions (`popcnt`/`tzcnt`/`lzcnt`/`cmovne` — L2 `-O1` `cmovne` parity closed in `TC-0377`), and C11 SSA AVX2/FMA auto-vectorization (`ADR-0084`, `TC-0374`–`TC-0377`).

---

## 2.5 Atalanta Kernel Readiness Re-Prioritization (2027-01-01)

With `tatum` (`TC-513` / `f25bf03d`) delivering ELF64, `.a` archives, VMA/LMA separation, linker scripts, and CFI/`-g` DWARF passthrough, the primary bottleneck for `atalanta` (`TC-064` / `P31`) has moved up to `matum`'s low-level expressiveness, dual-frontend parity, and debuggability.

| Priority | Slices / Items | Leverage for `atalanta` |
| --- | --- | --- |
| **T0 (Immediate)** | 1. Audit L2 `dereference(pointer(u8))` write width<br>2. Finish **`CM-13` S2/S3** (Done)<br>3. Finish **`CM-14`** bitfields (Done) | Removes silent memory-width hazards and manual bit-masking/offset math |
| **T1 (Short-term)** | 4. Finish **`CM-15`** zero-heap `dyn Trait` (Done)<br>5. Start **`CM-21`** contextual literal typing + `CStr`/`c"..."` (`ADR-0079`)<br>6. Close **`CM-10`** GDB source-line testing | Unlocks splitting `atalanta`'s 7,228-line `kernel.mtm`, driver abstractions, and faster debugging |
| **T2 (Mid-term)** | 7. **`CM-02` / `CM-03` (`NP-13`)**: Ubuntu `tcc` re-verify + Linux full suite<br>8. **`CM-12` S2→S3**: remove L2 `convert_masm_to_linux` shim<br>9. Start **`CM-22`**: evaluate `#[naked]`/`#[interrupt]` and SMP constraints | Three-platform stability and SMP/driver foundation |
| **T3 (Long-term)** | 10. **`CM-16`**: `-march`, modern scalar ops, explicit SIMD<br>11. **`CM-20` Option B** (trigger-based L2 TAC/SSA) | Performance follow-ups once kernel features mature |

---

## 3. Cross-Session Handoff SOP

1. Check §1 progress board for the first `Next` or `Pending` slice whose preconditions are met.
2. Create `tracking/task-cards/TC-XXXX-*.md` with the five-element design plan and file whitelist before editing code.
3. Verify at closeout: `python tools/verify.py` (C11-only) or `python tools/verify.py --bootstrap` (if `compiler/src/` or dual-frontend changed).
4. Update §1 status, `docs/development-status.md` (if a new full baseline was measured), and `.ai/sessions/SESSION-*.md`, bumping modified controlled docs via `python tools/doc_version.py --bump`.
