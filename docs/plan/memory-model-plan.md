---
title: Matum Memory Management, Access & Allocation Evolution Plan
doc_id: PLAN-MEMORY-MODEL
version: 0.7
status: Draft
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Memory Management, Access & Allocation Evolution Plan

This document records the architecture plan and feasibility assessment (2026-12-30) for Matum's memory model targeting **OS kernels (Atalanta), BIOS (8086 real-mode ROM), and UEFI**:

1. Design philosophy ("dancing in shackles") and existing baseline;
2. Decisions across four pillars: destruction, access/borrowing, global state & hardware contracts, and allocation;
3. Four-dimensional feasibility review against both frontends (`src/ir/irgen.c`, `compiler/src/codegen_x64.mtm`) and three engineering risks;
4. Staged ADR & slice roadmap (M1–M4 + long-term M5+).

> **Status note (P-04 / I-07 / I-10)**: This is a planning document (`Draft`). Actual landed status is tracked in the individual Accepted ADRs (`ADR-0058`–`ADR-0064`) and `development-status.md`.

---

## 1. Philosophy & Existing Baseline

### 1.1 "Dancing in Shackles"
Matum requires programmers to organize code through a small, explicit, statically verifiable set of safe mechanisms rather than unbounded language freedom:
- **Zero/near-zero runtime overhead**: no GC, no implicit `Drop`, no drop flags, no stack unwinding;
- **Strong compile-time checking**: catch UAF, double-free, leaks, uninitialized reads, IRQ allocator deadlocks, and data races before runtime;
- **Optimizer-friendly**: exclusive mutable borrows and hardware volatility isolation provide sound `noalias` facts for Block-Argument SSA (`ADR-0029`);
- **Dual-frontend maintainability (`I-05`)**: implementable isomorphically in C11 (`src/`) and L2 (`compiler/src/`) with matching fixed points.

### 1.2 Foundation
- `unsafe` boundary (`ADR-0032`), dual-track refs/pointers + local escape analysis (`ADR-0033`, `TC-0181`), explicit `Allocator` trait (`ADR-0034`/`0035`), `Result(T,E)` + `match` + `?` + `defer` LIFO (`ADR-0036`–`0039`, `ADR-0048`), interned `TypeId`/`TypeTable` (`ADR-0057`), and Block-Argument SSA IR (`ADR-0029`).

---

## 2. Decisions Across the Four Pillars

### 2.1 Destruction & Ownership: C1 (POD + `linear` + `defer`/`errdefer`)
- Plain data (POD) drops naturally at scope exit; resources requiring explicit cleanup (heap buffers, lock guards, handles, DMA maps) are marked **`linear`** and must be consumed **exactly once** (zero drop flags, no implicit `Drop`).
- `defer` and `errdefer` serve as valid linear consumption endpoints.
- Rejected implicit `Drop` / C2 hybrid because implicit `drop(self)` cannot accept explicit `Allocator` arguments, cannot return `Result` errors, and would require drop flags or unwinding.

### 2.2 Access, Borrowing & Views: XOR Mutability + B1 + V1 + R1
1. **Aliasing XOR Mutability**: while a `mut ref(T)` is live in safe code, no other `ref(T)` or `mut ref(T)` may alias the same object. Disjoint struct fields may be split-borrowed.
2. **Non-escaping second-class refs (B1, no `'a` syntax)**: `ref(T)` / `mut ref(T)` are restricted to parameters, locals, and borrow blocks — forbidden in custom `struct`/`class` fields and globals.
3. **Built-in non-escaping views (V1)**: `Slice(T)` / `mut Slice(T)` / `Str` gain the same exclusivity and non-escape guarantees.
4. **Implicit return-borrow binding (R1)**: returned references/views implicitly bind to compatible input reference parameters without lifetime annotations.

#### Why M3b Chose Function-Local Polonius-lite
Compared four options: ① lexical block scope, ② NLL-lite (last-use release), ③ **function-local Polonius-lite (CFG / loan dataflow)**, ④ explicit `'a` lifetimes (rejected). Option ③ passes all three motivating patterns — sequential reuse, check-then-mutate, and **conditional return-borrow vs. mutate** (`get_or_insert`) — without introducing `'a` syntax, tracking `loan_issued_at`, `subset`, and `loan_live_at` to a fixed point inside `irgen` and `sema_mem.mtm`.

#### G2 Mutable Global Isolation
`const` globals are readable in safe code at zero cost (G1). Bare mutable globals require `unsafe` for any read, write, or borrow (G2). Safe shared mutable state must wrap in `Atomic*`, `SpinLock(T)`, `IrqCell(T)`, or `OnceInit(T)` (G3).

### 2.3 Hardware & Cross-Boundary Contracts
- `unsafe { linear_into_raw(res) }` and `unsafe { linear_from_raw(raw) }` (zero-instruction compile-time transfers).
- Definite initialization + `MaybeUninit(T)`.
- MMIO/DMA must use `pointer(T)` + `volatile_read`/`volatile_write` (`ADR-0024`) inside `unsafe`.
- Five atomic orderings: `Relaxed` / `Acquire` / `Release` / `AcqRel` / `SeqCst`.
- Default bounds checking on safe array/slice indexing + `unsafe { s.get_unchecked(i) }` escape hatch.

### 2.4 Allocation: A1 + 4-Tier Pyramid + Arena-1/2 + N1
- Explicit allocators only (A1), retiring legacy `new`/`delete` (**D-A**: immediate compile error in dual frontends).
- Four tiers: **L0** zero-alloc (stack/`FixedVec`/`MaybeUninit`), **L1** `Arena` (Arena-1 slices via read-only borrow cursor; Arena-2 POD index handles), **L2** `Pool`/`Slab`, **L3** general page/heap backing.
- **N1 `NonBlockingAllocator : Allocator`** via **N-B**: `trait Sub: Super` inheritance + explicit zero-cost `impl Trait for Type;` marker declarations (rejected N-A dummy marker methods).

---

## 3. Four-Dimensional Feasibility Review & Engineering Risks

- **Goals clear / Logically consistent / Design sound / Staged feasibility**: verified against `src/ir/irgen.c` and `compiler/src/codegen_x64.mtm`.
- **Three engineering risks addressed**:
  1. L2 monolithic `codegen_x64.mtm` (16k+ lines) → split out `compiler/src/sema_mem.mtm` before M3 (`TC-0263`).
  2. V1 migration impact on legacy `Slice`/`Str` in structs → introduced `RawSlice`/`RawStr` escape hatch for `unsafe` persistent storage.
  3. Safety vs. SSA optimization timing gap → ship semantic checks in M1–M3 first, consume `noalias` and bounds-check elimination in M4d alongside `ADR-0029`.

---

## 4. Staged ADR & Implementation Roadmap (M1–M4 + M5+)

| Slice | Scope | ADR | Dependencies | Acceptance |
| --- | --- | --- | --- | --- |
| **M1** | Definite init + `errdefer` | [ADR-0058](../adr/0058-definite-init-and-errdefer.md) | ADR-0039, ADR-0048, TC-0181 | Identical dual-frontend diagnostics; 0 instructions on `Ok` path |
| **M2** | C1 `linear`, use-after-move, branch consistency, `linear_into_raw`/`from_raw` | [ADR-0059](../adr/0059-linear-resources.md) | M1, ADR-0057 | Zero drop flags; leak/double-use/branch mismatch rejected |
| **M3** | XOR (Polonius-lite), disjoint field split, B1, V1, R1, G1–G3 | [ADR-0060](../adr/0060-borrow-exclusivity-and-global-isolation.md) | M2, `sema_mem.mtm` (`TC-0263`) | Realloc/slice UAF rejected; `get_or_insert` & split borrows pass |
| **M4a** | `core::MaybeUninit(T)`, Policy A `address(uninit)` ban | [ADR-0061](../adr/0061-maybe-uninit-and-init-tightening.md) | M3 | Dual-frontend green & fixed point holds (`TC-0268`) |
| **M4b** | N-B `trait Sub: Super` + `impl Trait for Type;`, `NonBlockingAllocator`, `Arena-1/2`, D-A retire `new`/`delete` | [ADR-0062](../adr/0062-nonblocking-allocator-arena-and-new-delete.md) | M4a | Blocking allocator rejected on IRQ path; `new`/`delete` compile error |
| **M4c** | 5-tier `Ordering::*`, default bounds check + `get_unchecked` | [ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md) | M4b | Dual-frontend green (`TC-0274`/`TC-0275`) |
| **M4d** | SSA `noalias`, barrier protection, `IR_BOUNDS_CHECK` + conservative elimination, `--ssa-stats` | [ADR-0064](../adr/0064-ssa-noalias-and-bounds-check-elim.md) | M4c, ADR-0029 | Eliminations observable via `--ssa-stats` |
| **M5+** | `tatum+matum` structured inline asm, lightweight `requires`/`ensures`, ABI/ISR frame self-check | Future ADRs | M4, ADR-0013, ADR-0029 | Triggered after M4 matures |

---

## 5. Related Documents

- [docs/technology-selection.md](../technology-selection.md) §2, §7
- [ADR-0058](../adr/0058-definite-init-and-errdefer.md)–[ADR-0064](../adr/0064-ssa-noalias-and-bounds-check-elim.md)
- Session record: `.ai/sessions/SESSION-20261230-01.md`
