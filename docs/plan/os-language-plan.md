---
title: Matum Language & Compiler OS/Shell Support Plan
doc_id: OS_LANG_PLAN
version: 0.12
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Language & Compiler OS/Shell Support Plan

Companion to [plan/os-kernel-plan.md](./os-kernel-plan.md). While that file covers M6 kernel/shell **application** slices, this file tracks the **language & compiler** capabilities needed to support them. Authoritative phases & gates live in [plan/roadmap.md](./roadmap.md).

> Role: `source_of_truth: false` (derived plan). Does not introduce new invariants or facts.

## 1. Scope
- **In scope**: language syntax/types, builtins, ABI contracts, IR/backend, stdlib layering.
- **Out of scope**: kernel/shell application logic (`kernel.mtm`, `isr.asm`, shell commands).

## 2. Baseline (Already Available)
| Capability | Carrier | Status |
| --- | --- | --- |
| `#[naked]` / `#[interrupt]` | TC-0060 | ✅ |
| Inline asm (tatum restricted subset) | ADR-0013 | ✅ |
| `--target=x64-freestanding` + `--no-runtime` + `--entry` | ADR-0022 | ✅ |
| `volatile_read` / `volatile_write` | ADR-0024 | ✅ |
| Atomics / memory barrier (seq_cst minimal set) | ADR-0025 | ✅ |
| Restricted function pointers `function(...): R` | ADR-0026 / TC-0097 | ✅ |

## 3. Gaps (Tiered)

### Layer A: Blocking Next Kernel Milestone
- **A1 Heap hook contract (`T-19d`)**: `malloc`/`realloc`/`free` naming and missing-allocator diagnostics under `x64-freestanding`. **Delivered (`TC-0098`, `ADR-0027`)**; explicit allocators continued via `ADR-0034` (`TC-0116`/`0122`/`0125`).

### Layer B: Essential for OS/Shell Evolution
| # | Gap | Why Needed | Milestone |
| --- | --- | --- | --- |
| B1 | Error model: `Result(T,E)` + `?` + `panic`/`#[panic_handler]` | Recoverable VFS/FS/block errors (`Result`/`match`/`?` delivered in `TC-0126`–`0128`/`0131`; `panic` delivered later in `ADR-0051`) | T-21, T-22 |
| B2 | ABI boundary: `extern "C"/"efiapi"/"sysv64"/"win64"` + `#[export_name]` + `#[section]` | Linker script interop & UEFI `efiapi` | T-22, UEFI |
| B3 | `mmio_read`/`mmio_write` + `Atomic(T)` + `Ordering` | Finer memory orderings for APIC/IOAPIC/PCI | T-21, T-22 |
| B4 | `slice(T)`/`mut_slice(T)` views + nullable `?pointer` | Command parsing, disk/FS buffers | T-22 |
| B5 | `comptime function` | Compile-time GDT/IDT/page/CRC tables | T-20/T-21 |
| B6 | `#[cfg(...)]` | Orthogonal target configuration | All |
| B7 | Monomorphized generics (L3) | Zero-cost containers (**delivered: `ADR-0028`, `TC-0099`/`TC-0101`**) | T-20c②, T-22 |

### Layer C: Compiler Architecture (next-gen, L3)
| # | Gap | Notes |
| --- | --- | --- |
| C1 | Block-Argument SSA IR + regalloc + opt passes | `ADR-0029` Accepted (2026-12-19); `--ssa` slices `TC-0102`–`0105`, `0109`, `0110` landed |
| C2 | Three-layer stdlib `core`/`alloc`/`std` | `ADR-0030` Accepted; naming/layer gate landed (`TC-0132`–`0134`) |
| C3 | UEFI target `x86_64-unknown-uefi` | `ADR-0031` Accepted (`--target=uefi` PE32+ `.efi`) |
| C4 | `unsafe` boundary + local escape analysis | `ADR-0032` Accepted; `TC-0106` & `TC-0181` landed |
| C5 | `ref(T)`/`mut ref(T)`, `pointer(immut T)`, `const` | `ADR-0033` Accepted; `TC-0107`/`TC-0108` landed |

## 4. Phased Dependencies
`P1 → T-20c② / T-21 TCB`; `B1 → T-22 FS / syscalls`; `B2 → UEFI / Ring3 ABI`; `B3 → T-21 APIC / T-22 PCI`; `B4 → T-22 FS`; `B7 → T-20c② / T-21 / T-22`; `P5` decoupled from P1–P4.

## 5. Governance & Acceptance
Preserve `I-05` (dual-frontend + fixed point) and `I-10` (ADR first). Runtime counts live in [development-status.md](../development-status.md).

## 6. Decision Log (2026-12-18)
1. **P1 (A1)**: `ADR-0027` Accepted (`TC-0098`).
2. **B7 (Generics)**: `ADR-0028` Accepted (`TC-0099`).
3. **C1–C4**: `ADR-0029`–`ADR-0032` Accepted (2026-12-19).
4. **C5 (Refs)**: `ADR-0033` Accepted (`TC-0107`/`TC-0108`).
