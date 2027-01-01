---
title: Matum Memory Management Implementation Notes
doc_id: IMPL-MEMORY
version: 0.11
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Memory Management Implementation Notes

> Companion to [memory.md](../design/memory.md) recording the actual implementation sites, public APIs, and usage rules for the memory management kernel.
> Initial date: 2026-10-28 (synced 2026-10-29).

## 1. Overview

Implemented layers L1 / L3 / L4 / L5 per the design doc:

| Layer | Contents | Location |
|---|---|---|
| L1 | Allocation primitives `alloc` / `dealloc` / `extern realloc` (`alloc` layer) | `src/lib/alloc_heap.mtm` |
| — | `usize` overflow helpers (`core` layer, heap-free) | `src/lib/memory.mtm` |
| L2 | Byte ops `memory_copy` / `memory_move` / `memory_set` / `memory_compare` | `src/lib/memory.mtm` |
| L3 | Borrow views `Slice` / `Str` / `CStr` (`struct`) | `src/lib/memory.mtm` |
| L4 | Error model `StringError` + `Result(T,E)` (`core`) + zero-heap UTF-8 primitives (`TC-0152`) | `src/lib/core.mtm`, `src/lib/memory.mtm` |
| Core generics | Zero-heap `Option(T)` (`Some(T)`/`None`) and `Slice(T)` (`TC-0160`) | `src/lib/core.mtm` |
| L5 | Owning containers `ByteBuffer` / `StrBuf` / `Vec` (`class`) | `src/lib/buffer.mtm` |

All prelude files are loaded automatically by `read_stdio_pair` (`src/main.c`) without source concatenation (`TC-0132`), matching L2 `maybe_add_prelude`.

## 2. L1: Allocation Primitives and Overflow Helpers

Heap primitives live in `src/lib/alloc_heap.mtm` (`module alloc.heap;`), explicitly imported by `src/lib/buffer.mtm`. `core.memory` contains zero heap symbols (`malloc`/`realloc`/`free`/`alloc`/`dealloc`, `TC-0133`).

```matum
function alloc(size: usize): pointer(byte)
function dealloc(p: pointer(byte)): void
extern function realloc(p: pointer(byte), new_size: usize): pointer(byte)
function usize_add_overflow(a: usize, b: usize): bool
function usize_mul_overflow(a: usize, b: usize): bool
```

## 3. L3: Borrow Views

```matum
struct Slice { data: pointer(byte); length: usize; }
struct Str   { ptr: pointer(byte);  length: usize; }
struct CStr  { ptr: pointer(byte); }
```

`core` also provides generic `type Slice(T) = struct { data: pointer(T); length: usize; };`. Bare `Slice` resolves to the non-generic byte struct; `Slice(T)` resolves to a distinct nominal generic instance. Views do not own memory and pass via pointer out-params (`as_slice` / `as_str`) to avoid copying whole structs.

## 4. L4: Error Model

Legacy constants `STRING_OK()` (0) .. `STRING_ERR_OVERFLOW()` (6) and `struct StringResult { error: int; offset: usize; }` remain stable for `buffer.mtm`; new APIs use `core.Result(T, StringError)`.

## 5. L5: Owning Containers and Core Primitives

In `src/lib/buffer.mtm`: `ByteBuffer` (initial cap 8, doubles), `StrBuf` (validates UTF-8 via `core.memory` before append), and `Vec` (8-byte `usize` elements, initial cap 4).

In `src/lib/core.mtm` / `src/lib/memory.mtm` (zero-heap, `TC-0152`/`TC-0154`/`TC-0155`):
- Strict UTF-8: `utf8_validate`, `is_valid_scalar`, `utf8_char_len`, `utf8_encode_rune`, `is_char_boundary`, `utf8_decode_next`, `utf8_decode_lossy_next`, `str_len_chars`, `str_eq`, `str_starts_with`, `str_ends_with`, `str_find_byte`, `str_find_str`, `str_slice_checked`.
- `CStr` / `CString`: `cstr_from_ptr`, `cstr_len`, `cstr_to_bytes`, `cstr_from_bytes_with_nul`, `cstr_to_str`, `cstr_to_str_lossy`, `cstr_to_str_unchecked`, `str_to_cstr_buf`; `CString` (`cstring_from_str`, `cstring_free`, `cstring_as_cstr`) lives in `alloc.buffer`.

## 6. Ownership and Usage Rules

1. **Explicit teardown**: pair every `init` with `deinit`.
2. **No value copies**: shallow copy causes double free; use `.clone()` (caller owns result).
3. **Failure atomicity**: failed `reserve`/`append_*`/`push` return `0`/`false` leaving object state unchanged.
4. **No panic on OOM**: `alloc` returns `null` and propagates errors upward.

## 7. Compiler Notes & API Shape

- Struct pass/return by value works (`sret`), while views keep pointer out-params.
- `reserve` enforces a `2^31` safety cap (`needed >= 2147483647`).
- Booleans use `1`/`0` (no `true`/`false` literals).

## 8. Tests

`tests/memory/` covers `test_alloc`, `test_bytebuffer`, `test_strbuf`, `test_vec`, `test_views`, `test_utf8_primitives`, `test_utf8_views`, `test_str_slice_checked`, `test_cstr`, and `test_cstring`. `tests/freestanding/` `core_utf8_no_heap` verifies zero `malloc`/`realloc`/`free` references under `x64-freestanding`.

```sh
python tools/test.py -c memory
python tools/test.py
```

## 9. Open Directions

See [memory.md](../design/memory.md) §9: auto-destructors, language-enforced move/no-copy, generic views/containers, and on-demand prelude imports.
