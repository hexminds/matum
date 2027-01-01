---
title: Matum Type System Evolution & UTF-8 / C-String Plan
doc_id: PLAN-TYPE-UTF8
version: 0.11
status: Draft
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Matum Type System Evolution & UTF-8 / C-String Plan

Covers two tracks:
1. Analysis of Matum's native data types (`src/ast.h`, `docs/low-level-design.md` §4), limitations, and missing types;
2. Zero-heap-first UTF-8 support and strict bidirectional C-string (`CStr`/`CString`) interop for the **Atalanta kernel**.

> Planning document (`Draft`). Language/IR/layout changes require an Accepted L2/L3 ADR first (`I-07` / `I-10`).

---

## 1. Baseline
- **Native types**: `i8`–`i64`, `u8`–`u64`, `usize`/`isize`, aliases (`int`/`char`/`byte`), `bool`, `f32`/`f64`, `void`, `String` (`{ptr, len}`, heap-backed), `T[N]`, `struct`, `class`, `enum`, `pointer(T)`/`pointer(immut T)`, `ref(T)`/`mut ref(T)`, `const T`, `function(T...): R`.
- **Libraries**: `src/lib/core.mtm` (`Result`, `AllocError`, `StringError`), `src/lib/memory.mtm` (`Slice`, `Str`, `CStr` — zero-heap), `src/lib/buffer.mtm` (`utf8_validate`, `ByteBuffer`, `StrBuf`, `Vec`).

## 2. Core Limitations (Original Baseline)
1. 32-bit bitmask `VarType` (256 function-signature cap and side-channel `struct_name`).
2. `String` coupled to heap `realloc`.
3. `char` aliased to `i8` rather than Unicode scalar `rune`.
4. Non-generic `Slice` in `core.memory` vs. raw `T[N]`.
5. Payload `enum` / `match` / `?` originally limited to scalar payloads.
6. Loose narrow-integer promotion rules and limited FFI/extern struct-return coverage.

## 3. Missing Key Data Types
- **P0**: generic `Slice(T)`, zero-heap `str`, unit `()` & tuples, `core::Option(T)`.
- **P1**: `rune`, `never` (`!`), `#[packed]` / `#[align(N)]`, native untagged `union`.
- **P2**: `i128`/`u128`, `Range(T)`, C FFI width aliases (`c_int`/`c_long`).

## 4. UTF-8 & C-String Architecture (Aligned with `ADR-0030`)
- **`core` (zero-heap, freestanding-safe)**: `rune`, `Str` (validated UTF-8 slice), `CStr` (NUL-terminated bytes, UTF-8 not guaranteed), `Slice(T)`, strict RFC 3629 UTF-8 validation/decoding/encoding/slicing primitives.
- **`alloc` (explicit allocator)**: `StrBuf` / `String`, `CString`.
- **`std` (hosted OS)**: platform encoding adapters (e.g., Windows UTF-16 ↔ UTF-8).
- **Invariants**: no implicit `Str ↔ CStr` coercion; reject overlong encodings, UTF-16 surrogates (`U+D800..=U+DFFF`), code points `> U+10FFFF`, truncated sequences, and lone continuation bytes; `core` UTF-8 primitives must never call `malloc`/`realloc`/`free`.

## 5. Staged Roadmap & Execution Status

| Slice | Status | Summary |
| --- | --- | --- |
| **T0** | ① Done (`TC-0153`), ② Done (`TC-0160`), ③ Done (`TC-0161`), ④ Done (`TC-0162`) | Aggregate enum payloads (`ADR-0048`), `core::Option(T)` + generic `Slice(T)`, `#[packed]`/`#[align(N)]` (`ADR-0049`), `extern let` (`ADR-0047`) |
| **T1a** | Done (`TC-0152`) | `utf8_validate` moved to `core.memory`; zero-heap scalar/encode/decode/search primitives; `core_utf8_no_heap` guard |
| **T1b** | Done (`TC-0154`) | Zero-heap `str_slice_checked` in `src/lib/memory.mtm` |
| **T2** | Done (`TC-0155`) | Zero-heap `CStr` (8 primitives in `core.memory`) and owned `CString` in `buffer.mtm` |
| **T3** | Done (`ADR-0057`, `ADR-0065`) | `TypeId`/`TypeTable` replacing 32-bit `VarType` bitmask; native `str` and `rune` |
| **T4** | Core landed (`ADR-0066`–`0069`) | `()`, tuples, `never`, native untagged `union`, `Range(T)`, `i128`/`u128` (`ADR-0050`) |

## 6. Related Documents
- `docs/charter.md` (`I-02`/`I-05`/`I-07`/`I-08`), `docs/low-level-design.md` §4 / §12
- `ADR-0008`, `ADR-0030`, `ADR-0032`, `ADR-0033`, `ADR-0036`–`0039`, `ADR-0044`, `ADR-0047`–`0050`, `ADR-0057`, `ADR-0065`–`0069`
- Sister plans: `docs/plan/os-kernel-plan.md`, `docs/plan/os-language-plan.md`, `docs/plan/semver-lock-improvement-plan.md`
