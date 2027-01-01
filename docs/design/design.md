---
title: Matum Data Type Design (Current Implementation and Target Design)
doc_id: DESIGN-LANG
version: 0.7
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Matum Data Type Design (Current Implementation and Target Design)

**Version:** 2.0
**Date:** 2026-10-29
**Source extension:** `.mtm`

> This document merges the original target design and the data-type implementation plan.
> §1 describes what the **current compiler actually supports** (authoritative for implementation and tests); §2 describes the **long-term target design**, whose unimplemented parts are not required in the initial compiler.

---

## Contents

- [1. Current Implementation](#1-current-implementation)
  - [1.1 Type Inventory](#11-type-inventory)
  - [1.2 Literals](#12-literals)
  - [1.3 Integer Semantics](#13-integer-semantics)
  - [1.4 Explicit Conversions](#14-explicit-conversions)
  - [1.4.1 Floating-Point Semantics and Implicit Conversions](#141-floating-point-semantics-and-implicit-conversions)
  - [1.5 Pointers, Arrays, and Aggregate Types](#15-pointers-arrays-and-aggregate-types)
  - [1.6 Strings and Containers](#16-strings-and-containers)
  - [1.7 Current Constraints and Unimplemented Items](#17-current-constraints-and-unimplemented-items)
- [2. Target Design](#2-target-design)
- [3. Final Recommendations](#3-final-recommendations)

---

## 1. Current Implementation

### 1.1 Type Inventory

| Type | Size (x86-64) | Semantics |
|---|---:|---|
| `bool` | 1 | Boolean; represented as `1` / `0`, no `true` / `false` literals |
| `i8` / `i16` / `i32` / `i64` | 1 / 2 / 4 / 8 | Fixed-width signed integers (two's complement) |
| `u8` / `u16` / `u32` / `u64` | 1 / 2 / 4 / 8 | Fixed-width unsigned integers |
| `f32` / `f64` | 4 / 8 | IEEE 754 binary32 / binary64 |
| `byte` | 1 | Alias of `u8` (`TYPE_U8`), representing raw bytes |
| `usize` | 8 | Target pointer-sized unsigned integer (64-bit on x86-64) |
| `isize` | 8 | Signed counterpart to `usize` |
| `char` | 1 | 1-byte signed integer for legacy code; **not a Unicode scalar value** |
| `String` / `string` | — | Built-in string type with string literals |
| `void` | — | Function return type only |

Compatibility aliases share identical type identity: `int` → `i32`, `short` → `i16`, `long` → `i64`, `word` → `u16`, `dword` → `u32`, `qword` → `u64`, `byte` → `u8`.

(`i128` / `u128` have since landed in `TC-0164` / `ADR-0050`; see `low-level-design.md` §4.)

### 1.2 Literals

```matum
42                     // decimal
1_000_000              // optional _ digit separators
0o17                   // octal (0o / 0O)
0xFF                   // hexadecimal (0x / 0X)
0b1010                 // binary (0b / 0B)
0x7FFF_FFFF_FFFF_FFFF  // 64-bit hex max with _ separators
```

- At least one valid digit must follow any base prefix; `1__0`, `1_`, `0b102`, `0o8`, and `0x1G` are compile errors.
- Hex / octal / binary literals **cannot take a leading unary minus** (`-0xFF` is a compile error); write `0 - 0xFF`.
- Integer literals outside signed 32-bit range (`-2147483648` to `2147483647`) are typed as `i64`; max literal range is `i64`.
- String literals use double quotes and support `\n`, `\t`, `\r`, `\"`, `\\`, `\uXXXX`, `\UXXXXXXXX`, and raw UTF-8 text.
- Booleans have no dedicated literals; use `1` / `0` or comparison expressions.

### 1.3 Integer Semantics

- **64-bit wins**: `i64`, `u64`, `usize`, `isize` compute at 64 bits; if either operand is 64-bit, the result promotes to 64-bit.
- **Unsigned wins**: when a 64-bit op involves `u64`/`usize`, division, modulo, comparison, and right shift are unsigned; `u32` stays `u32` in 32-bit ops and wins over `i32`.
- **Narrow promotion**: integers narrower than 32 bits promote to `i32` (zero-extended for unsigned, sign-extended for signed).
- **Shifts**: result type follows LHS; shift count ≥ 32 runs at 64 bits, and 32-bit shifts mask the count by 31.
- **Comparisons**: numeric comparisons produce `i32` (32-bit) or `i64` (64-bit); float comparisons produce `i32`; only pointer comparisons produce `bool`. Conditions treat nonzero as true.
- **Overflow**: two's-complement wrap at result width with no runtime overflow trap; use library helpers such as `usize_add_overflow` / `usize_mul_overflow` when checking is needed.
- **Division by zero**: not guaranteed by language semantics; target-dependent.
- Constant folding follows the same promotion rules.

### 1.4 Explicit Conversions

There are no implicit integer conversions across widths or signedness.

```matum
to_i8(x)   to_i16(x)  to_i32(x)  to_i64(x)
to_u8(x)   to_u16(x)  to_u32(x)  to_u64(x)
to_usize(x)  to_isize(x)  to_int(x)  to_byte(x)  to_char(x)
to_number(x)              // enum → int, equivalent to to_int(x)
```

- `to_i8(300) == 44`, `to_u8(-1) == 255`: truncates to target width.
- Float arguments passed to `to_*` **truncate toward zero** (`to_i64(3.99) == 3`, `to_i32(-2.7) == -2`).
- Explicit `to_f32` / `to_f64` conversion functions are not yet implemented.

**Pointer casts** use `cast`:

```matum
let p: pointer(usize) =
    cast(pointer(usize), realloc(cast(pointer(byte), self.data), bytes));
```

### 1.4.1 Floating-Point Semantics and Implicit Conversions

Unlike integer-to-integer conversions, **float↔int and float↔float convert implicitly** at:

- `let` initializers (target is declared type);
- assignments and array element assignments (target is LHS type);
- `return` expressions (target is function return type);
- function call arguments (target is parameter type);
- mixed-width binary arithmetic/comparisons (operands promote to wider type; `f64` beats `f32`, integers convert to float).

Float-to-integer conversions **truncate toward zero**. Float literals infer `f64` when using an exponent or >7 fractional digits, otherwise `f32`. Float comparisons and logical ops return `i32` (`1`/`0`) following IEEE 754 NaN semantics (`==` is `0`, `!=` is `1`, `< <= > >=` are `0` for NaN).

Known limit: `u64` values above 2⁶³ convert to float as signed without unsigned runtime correction.

### 1.5 Pointers, Arrays, and Aggregate Types

**Pointers**

```matum
let value: i32 = 42;
let p: pointer(i32) = address(value);   // take address
let x: i32 = dereference(p);            // dereference
```

- Syntax `pointer(T)`; null pointer is `null`.
- Supports `p + i` / `p - i` scaled pointer arithmetic; auto-deref for `.field` and `.method()` on `pointer(struct)` / `pointer(class)`.
- Pointers carry no length, validity, non-null, or alignment guarantee.

**References and Read-Only Pointers (ADR-0033)**

```matum
let x: i32 = 10;
let r: ref(i32) = borrow(x);               // read-only ref, cannot write through
let m: mut ref(i32) = borrow_mut(x);       // mutable ref, can write through
let pc: pointer(immut i32) = address(x);   // read-only raw pointer, cannot write through
dereference(m) = 20;                       // OK
// dereference(r) = 20;                    // error: cannot write through read-only reference
// dereference(pc) = 20;                   // error: cannot write through read-only pointer
```

- Four categories: `ref(T)` / `mut ref(T)` / `pointer(T)` / `pointer(immut T)`.
- Runtime representation matches raw pointers (8-byte address); write-through prohibition is a static type check in lowering.
- `const` is orthogonal (binding immutability) to `immut` (pointee immutability).
- Cast discipline: `pointer(T)` → `pointer(immut T)` widens implicitly; reverse requires explicit `cast(pointer(T), p)`.
- Created via safe `borrow(x)` / `borrow_mut(x)` on lvalues (`borrow_mut` requires non-`const`); `dereference(r)` is safe on refs and `unsafe` on raw pointers.

**Arrays**

```matum
let arr: i32 [5];
let raw: i8 [4];
```

- Fixed-length contiguous storage, 0-based indexing, compile-time integer literal length. Parameters use `T[]` paired with an explicit length.

**`struct` / `class` / `enum`**

```matum
struct Point {
    x: i32;
    y: i32;
}

class Counter {
    value: i32;
    function init(start: i32): void { self.value = start; }
    function next(): i32 { self.value = self.value + 1; return self.value; }
}

enum Color {
    RED = 10,
    GREEN,
    BLUE = 65535
}
```

- `struct`: value type, fields only, no methods/inheritance; pass-by-value and return-by-value (`sret`) supported.
- `class`: value type with methods, `init`, and single inheritance; `new ClassName(...)` allocates `pointer(ClassName)` on the heap, freed by `delete`. No destructors.
- `enum`: tagless variants are 4-byte signed ints accessed via `Color.RED`; payload enums (ADR-0037) store an `i32` tag at offset 0 followed by the payload union, destructured exhaustively with `match` (ADR-0038).

### 1.6 Strings and Containers

- `String` / `string` is built-in.
- Prelude types (no explicit `import` needed):

| Type | Kind | Location | Semantics |
|---|---|---|---|
| `Slice` | struct | `src/lib/memory.mtm` | Non-owning byte view `{ data: pointer(byte); length: usize; }` |
| `Str` | struct | `src/lib/memory.mtm` | Non-owning UTF-8 view `{ ptr: pointer(byte); length: usize; }` |
| `CStr` | struct | `src/lib/memory.mtm` | Non-owning NUL-terminated byte string `{ ptr: pointer(byte); }` |
| `ByteBuffer` | class | `src/lib/buffer.mtm` | Owning growable byte buffer |
| `StrBuf` | class | `src/lib/buffer.mtm` | Owning growable UTF-8 buffer (validates UTF-8 on append) |
| `Vec` | class | `src/lib/buffer.mtm` | Dynamic `usize` array (pre-generics bridge) |

- Owned containers pair `init`/`deinit` and must not be copied by value (use `clone()`).
- Memory primitives (`alloc`/`dealloc`/`realloc`, `memory_copy`, etc.) live in [memory.md](memory.md).

### 1.7 Current Constraints and Unimplemented Items

- Historical baseline items tracked here (many now landed — see `low-level-design.md` §4 and `requirements.md` for live status): `f128` remains deferred; no `true`/`false` literals; no explicit int-to-float `to_f32`/`to_f64`; legacy `char` is a 1-byte integer (use `rune` per ADR-0065 for Unicode scalar values); no runtime array bounds checks; no GC.

---

## 2. Target Design

### 2.1 Design Principles

1. **Explicit widths**: integer types specify bit width explicitly.
2. **Predictable layout**: size, alignment, array, and struct layouts follow explicit rules.
3. **No implicit lossy numeric conversions**.
4. **Clear ownership**: pointers, slices, arrays, and dynamic containers carry distinct semantics.
5. **Zero-cost abstractions**: basic types never force heap allocation or runtime overhead.
6. **C interoperability**: target C ABI types and calling conventions.
7. **Safe vs. unsafe separation**: normal code stays safe; raw memory ops live inside explicit `unsafe`.

### 2.2–2.9 Target Type System Summary

- **Scalars**: `bool` (true/false planned), fixed-width `i8`–`i64` / `u8`–`u64` (implemented), `i128`/`u128` (implemented via ADR-0050), `usize`/`isize` (target-sized), `f32`/`f64` (implemented), `f128` (deferred).
- **Memory & aggregates**: `pointer(T)` / `pointer(immut T)` / `ref(T)` / `mut ref(T)` (ADR-0033), fixed arrays `T [N]`, views `Slice`/`Str`/`CStr`, `struct` with layout attributes, `enum` (tagless and payload), `union` (ADR-0068).
- **Function types**: restricted non-capturing `function(T1,...): R` and `extern "<abi>"` (ADR-0026 / ADR-0053).
- **Conversions**: distinguish lossless, lossy explicit (`to_*`), checked, and bit reinterpretation (`unsafe`).
- **Stdlib vs. primitives**: `Vec`/`ByteBuffer`/`StrBuf`/`Slice`/`Str`/`CStr` build atop native primitives and explicit allocators.
- **Bootstrap stages**: `C₀` (C11 host), `C₁` (L1 bootstrap), `C₂` (L2 self-hosting fixed point), followed by stdlib expansion.
- **Cross-platform ABI**: separate language semantics, target ABI, and target instruction lowering.

### 2.10 Definite Initialization and `errdefer` (ADR-0058 / `TC-0260`)

Both frontends run a forward CFG definite-initialization pass (`check_definite_init`, `Uninit`/`Init`) at function entry:

- Scalar locals (including `String`, pointers, refs, function pointers, enums) must be assigned before read or borrow (`use of uninitialized local variable '<name>'`). `if/else` and `match` take branch intersections; `while` loops conservatively avoid promoting outer scalar state.
- `errdefer` is allowed only in `Result`-returning functions, shares the LIFO stack with `defer`, skips at zero cost on `Ok`, and executes LIFO on `?` `Err` early return, explicit `return Err(...)`, and dynamic `Result` returning `Err`.

### 2.11 `linear` Linear Resources and 3-State Consumption (ADR-0059 / `TC-0261`)

Both frontends support `linear` on `struct`, `enum`, and parameterized `type Name[T] = struct`, extending `check_definite_init` to 3 states (`Uninit` / `Init` / `Consumed`) with zero runtime drop flags:

- **Contagion & bans**: structs with linear fields and enums with linear payloads must be declared `linear`; fixed arrays inherit linearity; implicit copy and linear globals are forbidden.
- **Consumption & joins**: passing by value, move assignment, `return`, and `linear_into_raw` advance state to `Consumed`. Forbids use-after-move, overwriting unconsumed values, scope-exit leaks, inconsistent branch states, and consuming outer linear vars inside loops.
- **`defer`/`errdefer` & raw primitives**: `defer` covers both normal and error consumption endpoints; `errdefer` covers only error early returns. `unsafe` provides zero-instruction `linear_into_raw` and `linear_from_raw`.

---

## 3. Final Recommendations

- Fix integer widths and ranges explicitly in the spec; keep `i8`–`i64`, `u8`–`u64`, `f32`, and `f64` stable.
- Tie `usize`/`isize` width strictly to the compilation target, never the host.
- Keep text strings, byte sequences, dynamic buffers, and file paths distinct.
- Never rely on accidental host C compiler behavior to define Matum numeric semantics.
- Preserve dual-frontend semantic consistency throughout bootstrapping before expanding the type system and stdlib.
