---
title: Contextual Integer Literal Typing and Built-in cstr with c"..." Literals (CM-21)
adr_id: ADR-0079
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0079 Contextual Integer Literal Typing and Nominal `CStr` with `c"..."` Literals (`CM-21`)

## Status

`Accepted` (2027-01-01 user approved: **Q1** = contextual typing only, no new integer literal suffixes, strict ambiguity rejection on overloads; **Q2** = built-in nominal `cstr` type with `c"..."` literals, single 8-byte pointer ABI; revised in `0.2` to use lowercase `cstr` instead of `CStr` to match Matum's built-in primitive convention `str`/`rune`/`never` and avoid colliding with existing `core::memory::CStr` in `src/lib/memory.mtm`).

This ADR addresses `CM-21` in `docs/plan/compiler-maturity-plan.md` §2.5 (T1 priority for `atalanta` kernel development).

## Background and Problem

Two ergonomic and interoperability pain points emerged directly from `atalanta` kernel and userland development:

1. **Verbose explicit casts on unsuffixed integer literals**:
   - In C11 (`src/ir/irgen.c:1676-1687`), unsuffixed `AST_NUMBER` literals default unconditionally to `TYPE_I32` (or `TYPE_I64` if outside the 32-bit signed range).
   - Because Matum forbids implicit narrowing/widening conversions between distinct integer types, kernel modules such as `atalanta/kernel/heap.mtm` must repeat casts on nearly every expression:
     ```matum
     g_heap_base = cast(u64, 0x20000000);
     g_heap_cap = g_heap_base + cast(u64, 0x200000);
     if ((dereference(cast(pointer(u64), block)) & cast(u64, 1)) == cast(u64, 0)) { return 1; }
     if (dereference(cast(pointer(u32), block + cast(u64, 8))) == cast(u32, 0x48454150)) { return 1; }
     ```

2. **Explicit C/ABI NUL-terminated string contract (`atalanta/BUG-011`)**:
   - `atalanta/.ai/bug-log.md` (`BUG-011`, recorded 2026-12-25) documented that passing a string literal directly to `extern function(path: pointer(u8), ...)` expanded into two ABI slots (`String {ptr, len}`), shifting subsequent arguments into the wrong registers.
   - Audit finding (2027-01-01): C11 `src/ir/irgen.c:3201-3210` fixed that slot shift under `BUG-158`, and L2 `compiler/src/codegen_x64.mtm:8251` passes a single `rax` pointer to NUL-terminated bytes.
   - However, Matum still lacked a **type-level distinction** between general byte slices/strings (which may contain embedded `\0` and carry `{ptr, len}`) and guaranteed NUL-terminated C strings passed across FFI boundaries.

## Constraints

- **I-01 / I-02 (Pipeline direction & platform-independent IR)**: Contextual literal typing, range checks, `CStr` typing, and embedded-`\0` checks for `c"..."` happen in the frontend/IR generation phase (`src/lexer.c`, `src/parser.c`, `src/ir/`, and L2 `compiler/src/`). No backend dialect or register details enter `src/ir/`.
- **I-03 (Single semantic resolution)**: Expected-type propagation, overload ambiguity detection, integer range validation, and `c"..."` NUL validation execute once in frontend/IR-gen.
- **I-05 (Dual-frontend parity)**: Both C11 and L2 must share the exact same contextual literal rules, overload ambiguity diagnostics, range diagnostics, `CStr` layout (8-byte single pointer), and `c"..."` literal behavior.
- **I-06 / P-06 (Zero heap, freestanding-compatible)**: Zero runtime cost; literals are emitted directly at target width, and `c"..."` points directly to NUL-terminated read-only data with zero heap allocation.
- **I-08 (Determinism)**: All typing and constant checks are purely local and deterministic.
- **Non-interference with `BUG-163`**: Embedded `\u0000` length truncation in ordinary `str.len` remains tracked separately under `BUG-163`.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Accepted)**: Bidirectional contextual typing for unsuffixed integer literals (no new suffixes), strict overload ambiguity rejection, plus nominal `CStr` type with `c"..."` literals | Eliminates `cast(u64, 8)` noise without hidden defaults or unintuitive suffixes; enforces explicit `let x: T = ...;` and explicit overload disambiguation; gives FFI a clear compile-time NUL-free, single-pointer `CStr` type | Requires expected-type plumbing and `c"..."` lexer/type support across both frontends | **Accepted** |
| **Option B (Rejected)**: Integer literal type suffixes (`8u64`, `0x1F7u16`, `1usize`) | Explicit at every site | Unintuitive syntax per project decision; unnecessary when `cast(T, lit)` handles the rare ambiguous sites | Rejected |
| **Option C (Rejected)**: Implicit numeric conversions between typed *variables* | Fewer casts everywhere | Breaks Matum's explicit-cast safety discipline; silently introduces truncation and sign-extension bugs | Rejected |
| **Option D (Rejected)**: Rely solely on `pointer(u8)` without a nominal `CStr` type | Zero new types | Cannot statically reject embedded `\0` in C string literals or distinguish NUL-terminated C strings from arbitrary byte pointers | Rejected |
| **Option E (Rejected)**: Unconditional `CStr::from(str)` constructor for literals | No lexer change | Blurs compile-time vs runtime cost; arbitrary `str` values may contain embedded `\0` or lack trailing `\0` | Rejected |

## Decision and Rationale

### 1. Contextual Typing for Unsuffixed Integer Literals (No New Suffixes)

An **unsuffixed integer literal** (`AST_NUMBER` without existing `i128`/`u128` suffix) adopts an expected integer type `T ∈ {i8, i16, i32, i64, u8, u16, u32, u64, isize, usize, i128, u128}` in these **type-directed contexts**:

1. **Variable / global / constant initializer**: `let x: u64 = 8;`, `const MASK: u32 = 0x48454150;`
2. **Assignment and dereference store RHS**: `g_heap_base = 0x20000000;`, `dereference(p) = 0x1F7;`
3. **Function return expression**: `return 0;` when the enclosing function returns integer type `T`.
4. **Function / method call argument**: `port_out16(0x1F7, 0);` when the callee parameter type is uniquely `T`.
5. **Struct field / array element initializer**: `PageEntry { raw: 0 }`, `let a: u64[4] = [0, 1, 2, 3];`.
6. **Binary operators (`+`, `-`, `*`, `/`, `%`, `&`, `|`, `^`, `==`, `!=`, `<`, `<=`, `>`, `>=`)**: when one operand is an unsuffixed integer literal (optionally wrapped in unary `-` or `~`) and the other operand has concrete integer type `T`, the literal adopts `T`.
   - For shifts (`<<`, `>>`), the LHS provides context to the shift result when expected, while the RHS (shift count) does not force the LHS type.
7. **Unary `-` and `~`**: propagate the contextual integer type `T` into an unsuffixed integer literal operand.

**Strict explicitness — zero hidden defaults**:
- Ordinary `let` declarations **must** carry an explicit `: Type` annotation (already enforced in C11 `src/parser.c:2537-2545`; only `let _ = expr;` discard and `let (a, b) = expr;` tuple destructuring omit it). L2 `compiler/src/parser.mtm:1727-1736` currently misses the `"_"` check (tracked as **`BUG-164`**).
- When an unsuffixed integer literal is passed to an overloaded function with **multiple matching integer overloads** (e.g., both `foo(i32)` and `foo(u64)` exist and the literal fits both), the compiler **rejects the call as ambiguous** instead of silently defaulting to `i32`:
  ```
  ambiguous call to overloaded function 'foo' for integer literal; specify explicit type with cast(...)
  ```
- Variables and non-literal expressions **never** implicitly convert between distinct integer types (`let b: u64 = a;` still requires `cast(u64, a)`).

### 2. Compile-Time Range Checking

Whenever an unsuffixed integer literal (including unary `-`) is contextually typed to `T`, both frontends validate that its value lies in `[min(T), max(T)]`:
- Unsigned: `[0, 2^width - 1]` (`let x: u8 = -1;` and `let x: u8 = 256;` fail).
- Signed: `[-2^(width-1), 2^(width-1) - 1]` (`let x: i8 = 128;` and `let x: i8 = -129;` fail).
- Diagnostic format:
  ```
  integer literal out of range for '<T>'
  ```

### 3. Built-in Nominal `cstr` Type and `c"..."` Literals

1. **Type**: Introduce built-in nominal primitive type **`cstr`** (lowercase to match `str`, `rune`, and `never`, and to avoid colliding with the existing borrowed struct `core::memory::CStr` in `src/lib/memory.mtm` and owning `alloc::buffer::CString` in `src/lib/buffer.mtm`) with an **8-byte single-pointer layout** (`size_of(cstr) == 8`, `align_of(cstr) == 8` on x64), passed in a single ABI argument/return slot (never expanded to `{ptr, len}`).
2. **Literal**: Introduce **`c"..."`** C-string literals (same escape syntax as `"..."`):
   - Type of `c"..."` is **`cstr`**.
   - Emitted in `.rodata`/`.rdata`/`.const` with a guaranteed trailing NUL byte (`0x00`), zero heap allocation, valid under `--target=x64-freestanding`.
   - **Compile-time embedded-NUL check**: any `\0` / `\u0000` inside `c"..."` is a compile-time error:
     ```
     c-string literal cannot contain embedded NUL byte
     ```
3. **Interop & existing `BUG-158` rule**:
   - Passing `c"..."` to `extern function(path: cstr, flags: i32, mode: i32)` passes the single 8-byte pointer with zero slot shift.
   - `cstr` supports explicit `cast(pointer(u8), c)` (and `unsafe` construction via `cstr::from_ptr(p: pointer(u8)): cstr` or `cast(cstr, ptr)` where the caller guarantees NUL termination).
   - Existing `BUG-158` single-slot handling for `"..."` / `str` / `String` passed to `pointer(T)` remains preserved for backwards compatibility until callers migrate to `cstr` / `c"..."`.
   - Existing `core::memory::CStr` helper functions remain intact in the standard library (zero breaking change).

### 4. Phased Implementation Plan

- **S1 (`TC-0350`)**: Contextual integer literal typing, range checks, and strict overload ambiguity rejection (dual-frontend: `src/ir/irgen.c`, `compiler/src/codegen_x64.mtm`).
- **S2 (`TC-0351`)**: Nominal `CStr` type, `c"..."` literals with embedded-NUL compile-time check, single-slot ABI passing, and dual-frontend regression tests (plus LLD doc sync).
- **`BUG-164`**: Fix L2 `compiler/src/parser.mtm:1727` missing `"_"` check in a separate `fix(parser): BUG-164 ...` commit.

## Complete Positive / Negative Code Examples

### Positive Example (valid after ADR-0079)

```matum
extern function sys_open(path: CStr, flags: i32, mode: i32): i64;

function init_heap(block: u64): i32 {
    let base: u64 = 0x20000000;
    let cap: u64 = base + 0x200000;
    let flags: u64 = 0;
    if ((flags & 1) == 0 && base < cap) {
        let path: CStr = c"/HELLO.TXT";
        let fd: i64 = sys_open(path, 2, 0);
        if (fd >= 0) {
            return 0;
        }
    }
    return 1;
}
```

### Negative Example (must fail to compile)

```matum
function foo(x: i32): i32 { return x; }
function foo(x: u64): i32 { return 1; }

function bad_examples(): i32 {
    let x = 0x20000000;           // error: expected ':' (BUG-164 aligns L2 with C11)
    let a: u8 = 256;              // error: integer literal out of range for 'u8'
    let b: u8 = -1;               // error: integer literal out of range for 'u8'
    let c: i8 = 128;              // error: integer literal out of range for 'i8'
    let d: CStr = c"a\u0000b";    // error: c-string literal cannot contain embedded NUL byte
    let r: i32 = foo(8);          // error: ambiguous call to overloaded function 'foo' for integer literal
    let n: i32 = 1;
    let w: u64 = n;               // error: still requires explicit cast(u64, n)
    return r;
}
```

## Negative Consequences and Trade-offs

- Without integer suffixes, ambiguous overload calls like `foo(8)` require `cast(u64, 8)` (deliberate trade-off to keep literal syntax simple and explicit).
- Adding nominal `CStr` and `c"..."` touches lexers, parsers, type tables, and codegen in both C11 and L2 (I-05).

## Review Triggers

Revisit this ADR if any of the following concrete signals appear:

1. Kernel or stdlib code hits frequent `cast(T, lit)` noise on overloaded integer functions.
2. Runtime slice-to-`CStr` conversion becomes widespread enough to warrant a standard `CStr::from_bytes_with_nul(Slice(u8)): Result(CStr, Error)` helper in `core`.
3. Float literal contextual typing (`let f: f32 = 1.5;`) becomes a recurring boilerplate pain point.

## Invariant Compliance Check

- `I-01` / `I-02`: Pass — purely frontend/IR-gen; no backend dialect in `src/ir/`.
- `I-03`: Pass — resolved once in frontend/IR-gen.
- `I-05`: Pass — dual-frontend parity required and tested on both C11 and L2.
- `I-06` / `I-08`: Pass — zero heap, deterministic.
- `I-09`–`I-12`: Pass — no breaking invariant change, no external repo edits.
