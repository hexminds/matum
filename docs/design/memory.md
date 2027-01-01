---
title: Matum Memory Management Design (Core Types and Functions)
doc_id: DESIGN-MEMORY
version: 0.11
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Memory Management Design (Core Types and Functions)

**Version:** 1.1
**Date:** 2026-10-29
**Scope:** Bring core memory-management data types and helper functions into the language prelude, and document `struct` vs. `class` design decisions.

---

## 1. Goals and Scope

**Goals**
- Move foundational memory types and functions into the language kernel so every program can use them directly.
- Clarify whether each type is a `struct` or `class`, and record the implementation order.

**Non-goals (for this phase)**
- Garbage collection (GC).
- Automatic destructors (explicit `deinit` only, see §7.1).
- Pluggable / polymorphic runtime allocators (language lacks function-pointer vtable dispatch in this baseline).

**What counts as "kernel"**
1. **Compiler intrinsics**: operations only the compiler/platform can implement (syscalls, formatted printing, file handles), registered in `is_intrinsic` (`src/codegen.c`).
2. **Prelude**: `.mtm` files loaded automatically for every program by `read_stdio_pair` (`src/main.c`) — `stdio.mtm`, `byte_buffer.mtm`, `memory.mtm`, `alloc_heap.mtm`, `buffer.mtm`, `fileio_intrinsics.mtm`, and platform stdio — each declaring its own `module`, aligned with L2 `maybe_add_prelude`.

Rule: anything expressible in `.mtm` belongs in the prelude, not in codegen.

## 2. Current State

- `src/lib/memory.mtm` (`module core.memory;`): `extern` `memcpy`/`memmove`/`memset`/`memcmp`, `usize` overflow helpers, borrow views `Slice`/`Str`/`CStr`, `StringError`, and null-safe wrappers `memory_copy`/`memory_move`/`memory_set`/`memory_compare`. Heap-free per FR-33 / ADR-0030; since `TC-0152`, also hosts zero-heap UTF-8 primitives (`utf8_validate`, scalar checks/length, encode/decode, char boundaries, counts, byte/substring search), with `Str.ptr` readers marked `unsafe` (ADR-0032).
- `src/lib/alloc_heap.mtm` (`module alloc.heap;`): L1 heap primitives (`malloc`/`realloc`/`free`, `alloc`/`dealloc`, split out in `TC-0133`).
- `src/lib/bytebuffer.mtm`: 4 non-owning fixed-buffer free functions (`byte_buffer_read/write/append/append_bytes`).
- `src/lib/buffer.mtm` (`module alloc.buffer;`): owning classes `ByteBuffer`, `StrBuf` (validates UTF-8 via `core.memory`), and `Vec`.
- `new`/`delete` call `malloc`+zero (plus optional `init`) and `free`; no destructors.
- Reference prototype: `docs/reference/string_design/sys_string.h` / `sys_string.c`.

## 3. Design Principles

1. **Data → `struct`; objects → `class`.** POD, views, result records, and FFI structs use `struct`; resource owners with invariants and methods use `class`.
2. **Invariants travel with data.** Keep `length ≤ capacity`, ownership, and overflow checks inside class methods.
3. **Minimal prelude.** Keep prelude small; import higher-level abstractions on demand.
4. **Platform-neutral naming.** Expose `alloc`/`realloc`/`dealloc`.

## 4. Layering

| Layer | Contents | Kind | Location |
|---|---|---|---|
| L0 Platform primitives | syscalls, print, file handles | intrinsic | codegen (`is_intrinsic`) |
| L1 Alloc primitives | `alloc` / `realloc` / `dealloc` | function | `src/lib/alloc_heap.mtm` (`TC-0133`) |
| L2 Byte ops | `memcpy` / `memmove` / `memset` / `memcmp` | function | `src/lib/memory.mtm` |
| L3 Borrow views | `Slice` / `Str` / `CStr` | struct | `src/lib/memory.mtm` |
| L4 Error model | error constants + `*Result` | struct | `src/lib/memory.mtm` |
| L5 Owning containers | `ByteBuffer` / `Vec`, `StrBuf` | class | `src/lib/buffer.mtm` |

## 5. Types and Functions

### 5.1 Allocation Primitives (L1)

```matum
extern function malloc(size: usize): pointer(byte);
extern function realloc(p: pointer(byte), new_size: usize): pointer(byte);
extern function free(p: pointer(byte)): void;

function alloc(size: usize): pointer(byte);        // malloc wrapper, returns null on failure
function dealloc(p: pointer(byte)): void;          // null-safe free wrapper
```

`realloc` exposes the 2-arg C signature directly (`realloc(null, n) ≡ alloc(n)`).

### 5.2 Byte Operations (L2)

Existing length-safe wrappers `memory_copy`, `memory_move`, `memory_set`, `memory_compare`.

### 5.3 Borrow Views (L3, `struct`)

```matum
struct Slice { data: pointer(byte); length: usize; }          // core.memory: raw bytes
type Slice(T) = struct { data: pointer(T); length: usize; };  // core: generic slice (TC-0160)
struct Str   { ptr: pointer(byte);  length: usize; }          // borrowed UTF-8 text
struct CStr  { ptr: pointer(byte); }                          // borrowed NUL-terminated bytes
```

### 5.4 Owning Containers (L5, `class`)

`ByteBuffer`, `StrBuf`, and `Vec` provide `init`/`deinit`, `is_empty`, `reserve`, `append_*`, `as_slice`/`as_str` (via pointer out-param to avoid copying whole structs), and `clone()` for explicit deep copies.

### 5.5 Error Model (L4)

Error constants `STRING_OK()` (0) through `STRING_ERR_OVERFLOW()` (6) and `struct StringResult { error: int; offset: usize; }`.

### 5.6 Why No `Allocator` Type Here

Because this baseline design lacks function pointers / virtual dispatch, a polymorphic `Allocator` class cannot swap implementations at runtime. Module-level functions serve as the baseline allocator; the static monomorphized `Allocator` trait is introduced separately in ADR-0034/0035.

## 6. `struct` vs. `class` Decision Table

| Type | Kind | Rationale |
|---|---|---|
| `Slice` / `Str` / `CStr` | `struct` | Borrow views, POD, no behavior |
| `StringResult` etc. | `struct` | Pure data |
| `ByteBuffer` / `Vec` / `StrBuf` | `class` | Owns heap memory, enforces invariants |
| `alloc` / `realloc` / `dealloc`, `memory_*` | function | Platform / byte primitives |

## 7. Required Semantics

1. **Destruction & ownership**: no destructors; callers must explicitly pair `init`/`deinit`.
2. **Copy semantics**: value copy shares heap pointers (double-free risk). Adopted policy: explicit `.clone()` + documented ban on value-copying owning containers.
3. **Failure policy**: `alloc` returns `null`; containers return `false` / error codes without panicking and preserve prior state on failure.
4. **Naming**: `StrBuf` (owned UTF-8) and `Str` (borrowed view) avoid colliding with built-in `String`.

## 8. Implementation Order (Completed Record)

1. L1 `alloc`/`realloc`/`dealloc` + overflow helpers.
2. L3 borrow view structs (`Slice`, `Str`, `CStr`).
3. L5 `src/lib/buffer.mtm` (`ByteBuffer`, `Vec`, `StrBuf`).
4. L4 error constants + `*Result`.
5. Document and test ownership/copy semantics.
6. Wire prelude files into `read_stdio_pair`.

## 9. Open Questions

- Automatic destructors on `delete` or scope exit?
- Language-level enforcement forbidding value copies of owning containers?
- `Span(T)` sugar or lifetime params beyond `Slice(T)`?
- Additional containers (e.g., `Map`)?
- On-demand `import` instead of prelude loading?

## 10. Implementation Notes

> See companion implementation doc [`docs/implementation/memory-implementation.md`](../implementation/memory-implementation.md).
