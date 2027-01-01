---
title: Matum Pointer and Reference Types Design Specification
doc_id: DESIGN-PTRREF
version: 0.1
status: Draft
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Pointer and Reference Types Design Specification

> **Chinese mirror**: [`docs/zh-Hans/design/pointer-and-reference-design.md`](../zh-Hans/design/pointer-and-reference-design.md). This English document is the single source of truth.
>
> **Status**: `Draft` — **Not the current implemented specification.** For the accepted and implemented subset (`ref(T)`, `mut ref(T)`, `pointer(immut T)`, and `const`), see [`docs/adr/0033-reference-types.md`](../adr/0033-reference-types.md).

**Target domains**: OS kernel development, UEFI firmware, and systems applications.
**Design goals**: zero-cost abstraction, explicit safety boundaries, and direct C/UEFI ABI interoperability.

---

## 1. Design Philosophy

Matum explores a **dual-track pointer model** (safe references alongside raw pointers) plus **fat-pointer slices** for buffer traversal:

1. **Left-to-right declarations**: `x: Type`, making low-level modifiers (`mut`, `volatile`, `align(N)`) readable from left to right.
2. **Read-only by default**: references, pointers, and slices default to read-only; explicit `mut` opts into mutation.
3. **Keyword-based type syntax**: short keywords (`ref`, `ptr`) avoid visual ambiguity with bitwise `&`, `^`, and multiplication `*`.
4. **Explicit `unsafe` boundary**: safe references and slices do not require `unsafe`; raw pointer dereference, arithmetic, and casts are confined to `unsafe { ... }` blocks.

---

## 2. Proposed Core Type Matrix (Draft)

Modifiers appear after `ptr`/`ref` and before the pointee type:

| Category | Draft Syntax | Nullability | Arithmetic | `unsafe` Required | Typical Use |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Safe reference | `ref T` / `ref mut T` | Non-null | Forbidden | No | Function parameters, struct borrows |
| Nullable reference | `Option<ref T>` | Explicit (NPO, 8 bytes) | Forbidden | No | Fallible lookups and returns |
| Fat-pointer slice | `[]T` / `[]mut T` | Non-null (`len == 0` allowed) | Indexed `s[i]` only | No | UEFI memory maps, ELF segments, logs |
| Raw pointer | `ptr T` / `ptr mut T` | Nullable (`null`) | Allowed | Deref & arith | Page tables, intrusive lists, C ABI |
| Opaque pointer | `ptr void` / `ptr mut void` | Nullable | `byte_add` only | Cast | `EFI_HANDLE`, generic allocators |
| MMIO volatile pointer | `ptr volatile mut u32` | Nullable | Allowed | Yes | APIC, PCIe BAR, serial registers |
| Aligned pointer | `ptr align(4096) mut PageTable` | Nullable | Allowed (keep align) | Yes | x64 PML4/PDPT tables, DMA buffers |

---

## 3. Operators and Memory Safety Rules (Draft)

- **Address-of & postfix dereference**: draft proposes `ref x` / `ref mut x` / `ptr x` / `ptr mut x` and postfix `p.*` (with auto-deref on member access `r.field` for safe references).
- **Pointer arithmetic (`unsafe` only)**:
  - Element stepping: `p + n`, `p - n`, `p1 - p2` (`isize`).
  - Byte stepping: `p.byte_add(off)`, `p.byte_sub(off)`.
  - Opaque `ptr void`: forbids element stepping; allows `byte_add` and explicit casts.
- **Hardware qualifiers**: `volatile` prevents coalescing/elimination/reordering; `align(N)` enforces static alignment checks.
- **Escape analysis**: local CFG escape analysis rejects returning references to stack locals or storing them in globals, without requiring Rust-style lifetime annotations (`'a`).
- **`unsafe` boundary**: covers raw dereference (`p.*`), raw pointer arithmetic, integer/pointer and cross-alignment casts, and external C/UEFI ABI calls or inline assembly.

---

## 4. Relationship to Accepted `ADR-0033` (Subset Contract)

[`ADR-0033`](../adr/0033-reference-types.md) (`Accepted`, implemented in `TC-0107`) adopts only the **reference and read-only pointer subset** of this draft while preserving Matum's existing parenthesized syntax:

| Item | Current Implemented (`ADR-0033`) | Deferred / Rejected in `ADR-0033` (this Draft) |
| :--- | :--- | :--- |
| Reference types | `ref(T)`, `mut ref(T)` | Keyword form `ref T` / `ref mut T` |
| Read-only raw pointer | `pointer(immut T)` | `ptr T` renaming |
| Binding immutability | `const T` | — |
| Fat-pointer slices | Not part of `ADR-0033` | `[]T` / `[]mut T` |
| Postfix dereference | Keeps `dereference(p)` | `p.*` |
| Nullable reference | Not part of `ADR-0033` | `Option<ref T>` |
| Byte stepping & aligned ptr | Not part of `ADR-0033` | `byte_add` / `byte_sub` / `ptr align(N)` |

Any future adoption of deferred items requires a dedicated `Accepted` ADR and updates to both C11 and L2 frontends (`I-05`).
