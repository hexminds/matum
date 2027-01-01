---
title: Matum Language Keywords Reference
doc_id: DESIGN-KEYWORDS
version: 0.14
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Matum Language Keywords Reference

**Version:** 1.1
**Date:** 2026-10-29
**Source extension:** `.mtm`

---

## Contents

- [1. Type Keywords](#1-type-keywords)
- [2. Control-Flow Keywords](#2-control-flow-keywords)
- [3. Declaration Keywords](#3-declaration-keywords)
- [4. Memory Management Keywords](#4-memory-management-keywords)
- [5. Operators](#5-operators)
- [6. Delimiters](#6-delimiters)
- [7. Literals](#7-literals)
- [8. Comments](#8-comments)
- [9. Syntax Overview](#9-syntax-overview)
- [Appendix: Keyword Quick Reference](#appendix-keyword-quick-reference)

---

## 1. Type Keywords

### 1.1 Primitive Integer Types

| Keyword | Meaning | Size (bytes) | Range | x86-64 MASM Type |
|---|---|---:|---|---|
| `i8` | 8-bit signed integer | 1 | -128 ~ 127 | BYTE |
| `i16` | 16-bit signed integer | 2 | -32,768 ~ 32,767 | WORD |
| `i32` | 32-bit signed integer | 4 | -2,147,483,648 ~ 2,147,483,647 | DWORD |
| `i64` | 64-bit signed integer | 8 | -2⁶³ ~ 2⁶³-1 | QWORD |
| `u8` | 8-bit unsigned integer | 1 | 0 ~ 255 | BYTE |
| `u16` | 16-bit unsigned integer | 2 | 0 ~ 65,535 | WORD |
| `u32` | 32-bit unsigned integer | 4 | 0 ~ 4,294,967,295 | DWORD |
| `u64` | 64-bit unsigned integer | 8 | 0 ~ 2⁶⁴-1 | QWORD |

```matum
function main(): int {
    let a: i8 = 127;
    let b: i16 = 32000;
    let c: i32 = -100000;
    let d: i64 = 99999999999;
    let e: u8 = 255;
    let f: u16 = 65535;
    let g: u32 = 2147483647;
    let h: u64 = 9223372036854775807;
    return 0;
}
```

### 1.2 Floating-Point Types

| Keyword | Meaning | Size (bytes) | Precision | x86-64 MASM Type |
|---|---|---:|---|---|
| `f32` | IEEE 754 binary32 | 4 | ~7 significant digits | DWORD |
| `f64` | IEEE 754 binary64 | 8 | ~15 significant digits | QWORD |

```matum
function circle_area(radius: f64): f64 {
    return 3.141592653589793 * radius * radius;
}
```

Implicit conversions apply between float↔int and `f32`↔`f64` in `let` initializers, assignments, array element assignments, `return`, and call arguments; mixed-width binary ops promote to the wider side (`f64` wins). Float comparisons and logical ops return `i32` (`1`/`0`). Float literals with an exponent or >7 fractional digits infer `f64`, otherwise `f32` where exact.

### 1.3 Other Primitive Types

| Keyword | Meaning | Size (x86-64) | Notes |
|---|---|---:|---|
| `bool` | Boolean | 1 | `0` (false) or `1` (true); no `true`/`false` literals |
| `byte` | Byte | 1 | Alias of `u8` for raw byte data |
| `usize` | Pointer-sized unsigned int | 8 | 64-bit on x86-64 |
| `isize` | Pointer-sized signed int | 8 | 64-bit on x86-64 |
| `void` | Empty type | — | Function return type only |

### 1.4 Compatibility Aliases

| Alias | Equivalent | Notes |
|---|---|---|
| `int` | `i32` | 32-bit signed integer |
| `char` | `i8` | 8-bit signed integer (legacy; use `rune` for Unicode scalar) |
| `byte` | `u8` | 8-bit unsigned integer |
| `word` | `u16` | 16-bit unsigned integer |
| `dword` | `u32` | 32-bit unsigned integer |
| `qword` | `u64` | 64-bit unsigned integer |
| `short` | `i16` | 16-bit signed integer |
| `long` | `i64` | 64-bit signed integer |
| `String` / `string` | — | Built-in string type |

### 1.5 Reference and Read-Only Pointer Types

| Keyword | Meaning | Size (x86-64) | Notes |
|---|---|---:|---|
| `ref(T)` | Read-only reference | 8 | Cannot write through; runtime is 8-byte address (Rust `&T`) |
| `mut ref(T)` | Mutable reference | 8 | Write-through allowed (Rust `&mut T`) |
| `pointer(immut T)` | Read-only raw pointer | 8 | Nullable, arithmetic allowed, no write-through (Rust `*const T` / C `const T*`) |
| `const T` | Binding const qualifier | — | Cannot reassign/rebind; orthogonal to `immut` |

```matum
function read_count(c: pointer(immut i32)): i32 {
    return dereference(c);
}

let x: i32 = 10;
let r: ref(i32) = borrow(x);          // read-only ref
let m: mut ref(i32) = borrow_mut(x);  // mutable ref
dereference(m) = 20;                  // OK
// dereference(r) = 20;               // error: cannot write through read-only reference

const answer: i32 = 42;               // immutable binding
// answer = 43;                       // error: cannot assign to const variable
```

Constraints: `immut` only inside `pointer(...)` (`immut i32`, `mut ref(immut T)`, `pointer(immut immut T)` error); `const const T` errors; `pointer(T)` → `pointer(immut T)` widens implicitly (reverse needs `cast`); `borrow(x)`/`borrow_mut(x)` are safe lvalue ops; `dereference(r)` is safe on refs and `unsafe` on raw pointers.

---

## 2. Control-Flow Keywords

| Keyword | Syntax | Notes |
|---|---|---|
| `if` | `if (cond) { ... }` | Conditional branch |
| `else` | `if (...) { ... } else { ... }` | Else branch |
| `while` | `while (cond) { ... }` | Loop while nonzero |
| `match` | `match enum_var { Variant(b...) => expr, _ => expr }` | Exhaustive enum pattern matching (ADR-0038) |
| `return` | `return expr;` | Return from function |
| `errdefer` | `errdefer stmt` / `errdefer { ... }` | Error-path cleanup in `Result`-returning fns; shares LIFO stack with `defer` (ADR-0058) |
| `break` | `break;` | Exit enclosing `while` loop |
| `continue` | `continue;` | Skip to next iteration |
| `asm` | `asm { ... }` | Inline assembly block captured verbatim by brace depth |

### 2.1 Inline Assembly `asm`

`asm { ... }` captures text between balanced braces for the target renderer (`src/backend/inline_asm.c`). Missing `{` reports `expected '{' after asm`; EOF before `}` reports `unterminated asm block`. Trailing `;` is optional. See `low-level-design.md` §1.1 for the Tatum syntax subset contract.

---

## 3. Declaration Keywords

| Keyword | Syntax | Notes |
|---|---|---|
| `module` | `module name;` | Declares file module name (dot-separated segments of `[A-Za-z0-9_-]`); at most once at top |
| `function` | `function name(param: Type, ...): Ret { ... }` | Defines a function |
| `extern` | `extern function name(...): Ret;` | Declares an external function |
| `extern` (data) | `[#[linker_symbol]] extern let [immut] name: Type;` | Unmangled top-level external data symbol; `unsafe` to access; rejected on `8086-rom` (ADR-0047) |
| `let` | `let name: Type [= expr];` | Declares a local or global variable |
| `struct` | `struct Name { field: Type; ... }` | Value-type struct (no methods/inheritance) |
| `linear` | `linear struct` / `linear enum` / `linear type Name[T] = struct` | Linear resource marker with 3-state consumption checking (ADR-0059) |
| `class` | `class Name [: Base] { field: Type; function ... }` | Class with methods, `init`, and single inheritance |
| `enum` | `enum Name { A, B = 3 }` | Enum (`i32` tag; optional payload variants per ADR-0037) |
| `import` | `import "path.mtm" [as alias];` / `import "name" [as alias];` | Imports module; qualify with `alias::symbol` (ADR-0017; legacy `alias.symbol` errors) |
| `export` | `export function ...` / `export let ...` | Exports top-level symbol (default is private) |

### 3.1 Declaration Attributes (`#[...]`)

| Attribute | Target | Notes |
|---|---|---|
| `#[layout(C)]` / `#[layout(auto)]` / `#[layout(packed)]` | `struct` / `class` | Memory layout mode |
| `#[packed]` | `struct` / `class` | Shorthand for `#[layout(packed)]` (ADR-0049) |
| `#[align(N)]` | `struct` / `class` | Alignment floor `N ∈ {1,2,4,8,16}` (ADR-0049) |
| `#[must_use]` / `#[must_use("reason")]` | `function` / `extern` / `struct` / `class` | Unused-value diagnostic |
| `#[naked]` | `function` / `unsafe` | Omit prologue/epilogue (ADR-0023) |
| `#[interrupt]` | `function` / `unsafe` | Interrupt handler returning `void` (ADR-0023) |

Unknown attribute names report `unknown attribute '<name>'`.

---

## 4. Memory Management Keywords

Class instances are stack value types by default. `new` allocates on the heap and returns `pointer(ClassName)`; `delete` frees it.

### 4.1 `new`

| Form | Meaning |
|---|---|
| `new ClassName(args)` | Allocates `sizeof(ClassName)` zeroed bytes, calls `init(args)` with `self` |
| `new ClassName` | Allocates and zeroes without calling `init` |

### 4.2 `delete`

`delete p;` frees heap memory via `free`. Requires a pointer type (`delete requires a pointer`). No destructors and no GC.

---

## 5. Operators

- **Arithmetic**: `+`, `-`, `*`, `/`, `%`, unary `-`
- **Comparison**: `==`, `!=`, `<`, `<=`, `>`, `>=` (numeric → `i32`/`i64`, pointer → `bool`)
- **Bitwise**: `&`, `|`, `^`, unary `~`, `<<`, `>>`
- **Logical**: `&&`, `||` (short-circuit)
- **Assignment**: `=`
- **Explicit conversions**: `to_i8`..`to_i64`, `to_u8`..`to_u64`, `to_usize`, `to_isize`, `to_int`, `to_byte`, `to_char`, `to_number` (enum → `int`), `cast(T, x)` (pointers)

---

## 6. Delimiters

| Symbol | Name | Purpose |
|---|---|---|
| `;` | Semicolon | Statement terminator |
| `,` | Comma | Argument/parameter separator |
| `(` `)` | Parentheses | Grouping, calls |
| `{` `}` | Braces | Blocks, bodies |
| `[` `]` | Brackets | Arrays, generic function type params |
| `::` | Double colon | Static qualified names (ADR-0017) |
| `=>` | Fat arrow | `match` arm separator (ADR-0038) |
| `?` | Postfix `?` | `Result` error propagation (ADR-0039) |

---

## 7. Literals

- **Integers**: decimal, `0x`/`0X`, `0o`/`0O`, `0b`/`0B`, `_` separators between digits only; no leading `-` on prefixed literals (use `0 - 0xFF`).
- **Strings**: double-quoted with 7 escapes: `\n`, `\t`, `\r`, `\"`, `\\`, `\uXXXX`, `\UXXXXXXXX`, plus raw UTF-8.
- **Booleans**: no `true`/`false` keywords; use `1`/`0`.

---

## 8. Comments

Only `//` single-line comments are supported in `.mtm` source (outside `asm { ... }`).

---

## 9. Syntax Overview

```matum
function is_prime(n: i32): bool {
    if (n < 2) { return 0; }
    let i: i32 = 2;
    while (i * i <= n) {
        if (n % i == 0) { return 0; }
        i = i + 1;
    }
    return 1;
}

function main(): int {
    let count: i32 = 0;
    let n: i32 = 2;
    while (n < 100) {
        if (is_prime(n)) {
            print(n);
            count = count + 1;
        }
        n = n + 1;
    }
    print(count);
    return 0;
}
```

---

## Appendix: Keyword Quick Reference

| Keyword | Category | Size |
|---|---|:---:|
| `bool`, `byte`, `i8`, `u8`, `char` (alias) | Type | 1B |
| `i16`, `u16` | Type | 2B |
| `i32`, `u32`, `f32`, `int` (alias) | Type | 4B |
| `i64`, `u64`, `f64`, `usize`, `isize` | Type | 8B |
| `String` / `string`, `void` | Type | — |
| `function`, `extern`, `let`, `struct`, `class`, `enum`, `linear` | Declaration | — |
| `module`, `import`, `export` | Module | — |
| `new`, `delete` | Memory | — |
| `address`, `dereference`, `borrow`, `borrow_mut`, `cast`, `to_*` | Built-in | — |
| `if`, `else`, `while`, `match`, `return`, `errdefer`, `break`, `continue`, `asm` | Control flow | — |
