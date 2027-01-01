---
title: Matum Special Syntax Reference
doc_id: DESIGN-SPECIAL-SYNTAX
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Special Syntax Reference

This document summarizes **all special syntax** in Matum: attributes, special punctuation, literal quirks, generic bracket differences, reference/pointer type constructors, built-in pseudo-functions, contextual keywords, `extern` forms, and statement-level special syntax.

> **Prerequisite**: this is a **quick reference**, not the source of truth. The sole truth for syntax is [src/lexer.c](../../src/lexer.c) and [src/parser.c](../../src/parser.c); semantics are backed by [keywords.md](./keywords.md), [design.md](./design.md), and the corresponding ADRs under [docs/adr/](../../docs/adr/). If anything here conflicts with source, **source wins**.

## §0 Status Legend

| Marker | Meaning |
| --- | --- |
| ✅ Implemented | Landed in current C11 host frontend and tests |
| 🚧 Partial | Partial slice or single frontend |
| 📋 Planned | Contract frozen in ADR, not yet implemented |

---

## §1 `#[...]` Attributes

Attributes begin with `#[` and end with `]`, attaching to the following declaration (case-sensitive; wrong targets error).

| Attribute | Target | Argument | Purpose |
| --- | --- | --- | --- |
| `#[layout(mode)]` | `struct` / `class` | `auto` / `C` / `packed` | Memory layout mode |
| `#[packed]` | `struct` / `class` | none | Shorthand for `#[layout(packed)]` |
| `#[align(N)]` | `struct` / `class` | `N ∈ {1,2,4,8,16}` | Explicit alignment floor |
| `#[must_use]` / `#[must_use("…")]` | `function` / `extern` / `struct` / `class` | optional string | Return value/type must be used |
| `#[naked]` | `function` | none | No prologue/epilogue (`void` return) |
| `#[interrupt]` | `function` | none | Interrupt handler (`void` return, `iretq`) |
| `#[panic_handler]` | `unsafe function` | none | Panic handler `(msg: String): void` (at most one per program) |
| `#[linker_symbol]` | `extern let` | none | Address-only external linker symbol (unmangled) |
| `#[section("name")]` | fn def / global def | string | Custom object section (`tests/abi/`) |
| `#[export_name("name")]` | fn def / global def | string | Override exported symbol name (`tests/abi/`) |

Key tests:
- Layout/packed/align: [layout_modes.mtm](../../tests/layout/layout_modes.mtm), [packed_align.mtm](../../tests/layout/packed_align.mtm), [err_align_bad_n.mtm](../../tests/layout/err_align_bad_n.mtm)
- `#[must_use]`: [must_use_ok.mtm](../../tests/must_use/must_use_ok.mtm), [err_discard_func.mtm](../../tests/must_use/err_discard_func.mtm)
- `#[naked]` / `#[interrupt]`: [naked_x64.mtm](../../tests/functions/naked_x64.mtm), [err_interrupt_non_void.mtm](../../tests/functions/err_interrupt_non_void.mtm)
- `#[panic_handler]`: [custom_handler.mtm](../../tests/panic/custom_handler.mtm), [panic_default.mtm](../../tests/panic/panic_default.mtm), [err_duplicate.mtm](../../tests/panic/err_duplicate.mtm)
- `#[linker_symbol]`: [s2_immut_and_linker_symbol.mtm](../../tests/extern_let/s2_immut_and_linker_symbol.mtm)
- `#[section]` / `#[export_name]`: [test.py](../../tests/abi/test.py)

---

## §2 Special Punctuation

| Token | Status | Usage | Tests |
| --- | --- | --- | --- |
| `::` | ✅ | Namespace/module/enum qualified path separator (ADR-0017) | [tests/modules](../../tests/modules), [test_scope_enum.mtm](../../tests/datatypes/test_scope_enum.mtm) |
| `.` | ✅ | Struct/class field and method access (legacy cross-module `.` errors) | [test_struct.mtm](../../tests/datatypes/test_struct.mtm) |
| `=>` | ✅ | `match` arm separator | [test_payload_enum.mtm](../../tests/datatypes/test_payload_enum.mtm) |
| `?` | ✅ | Postfix `Result` error propagation (ADR-0039) | [test_qmark_aggregate_payload.mtm](../../tests/generics/test_qmark_aggregate_payload.mtm) |
| `!` | ✅ | Only inside `!=` (standalone `!expr` errors) | — |

---

## §3 Literal Special Forms

- **String escapes (only 7)**: `\n`, `\t`, `\r`, `\\`, `\"`, `\uXXXX`, `\UXXXXXXXX` (no `\0`/`\xNN`). Tests: [test_string.mtm](../../tests/strings/test_string.mtm), [test_unicode.mtm](../../tests/strings/test_unicode.mtm).
- **No legacy char literals**: `char` is a 1-byte integer alias; single-quoted `rune` literals follow ADR-0065.
- **Integers**: `0x`/`0o`/`0b`, `_` separators between digits only, `i128`/`u128` suffixes ([test_i128_s3_arith.mtm](../../tests/datatypes/integer/test_i128_s3_arith.mtm)), no leading `-` on prefixed literals (`0 - 0x10`).
- **Floats**: support `_` separators, decimal and exponent forms.
- **`null`**: null pointer literal.

---

## §4 Generic Bracket Differences (ADR-0028)

| Context | Brackets | Example |
| --- | --- | --- |
| Generic function type params | Square `[T]` | `function id[T](x: T): T` |
| Type alias / struct type args | Parentheses `(T)` | `type Vec(T)`, `Vec(i32)` |
| Turbofish (`::<T>`) | Does not exist | — |

Tests: [tests/generics](../../tests/generics), [test_imported_struct_type_arg.mtm](../../tests/generics/test_imported_struct_type_arg.mtm).

---

## §5 Reference and Pointer Type Constructors (ADR-0033)

- Types: `ref(T)`, `mut ref(T)`, `pointer(T)`, `pointer(immut T)` (`immut` only inside `pointer(...)`), `const T`.
- Unary ops: `address(x)`, `dereference(p)` (`unsafe` for raw pointers), `borrow(x)`, `borrow_mut(x)`.
- Restrictions: no `ref(function...)` or `pointer(function...)` (use `function(...)` per ADR-0026).
- Tests: [test_ref_basics.mtm](../../tests/refs/test_ref_basics.mtm), [test_ref_borrow.mtm](../../tests/refs/test_ref_borrow.mtm), [err_deref_ptr_unsafe.mtm](../../tests/refs/err_deref_ptr_unsafe.mtm).

---

## §6 Built-in Pseudo-Functions and Type Ops

- **`size_of(T)` / `align_of(T)` / `offset_of(Struct, field)`** (with underscores). Test: [packed_align.mtm](../../tests/layout/packed_align.mtm).
- **Casts**: `cast(T, expr)`, `T(expr)`, and `expr.to_i32()`. Targets: `to_i8`..`to_u64`, `to_usize`, `to_isize`, `to_int`, `to_number`, `to_byte`, `to_char`. Tests: [test_fp_overload_cast.mtm](../../tests/functions/test_fp_overload_cast.mtm), [test_enum_to_number.mtm](../../tests/datatypes/test_enum_to_number.mtm).
- **Heap**: `new Type(...)` / `new Type` and `delete expr;`. Tests: [test_class_new.mtm](../../tests/class/test_class_new.mtm), [test_class_err_delete_nonptr.mtm](../../tests/class/test_class_err_delete_nonptr.mtm).
- **Intrinsics**: `volatile_read`/`volatile_write` (`unsafe`), `atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier` (`unsafe`), `panic("msg")`, `__write_cp`/`__read_byte`/`__write_byte`/`__str_len`/`__str_slice`/`__file_*`/`read_file_arg`. Tests: `tests/unsafe/`, `tests/panic/`.

---

## §7 Contextual Keywords and Type Aliases

- `as`: alias keyword inside `import`/`use` only.
- `use`: namespace import (`use path [as alias];`).
- Visibility/declarations: `module`, `namespace`, `export` (= `public`), `public`, `package`, `private`, `let`, `function`, `extern`, `import`.
- Integer aliases: `int`, `char`, `String`/`string`, `long` (`i64`), `short` (`i16`), `word` (`u16`), `dword` (`u32`), `qword` (`u64`), `byte` (`u8`).

---

## §8 `extern` Forms

1. **`extern function`** — bare external function declaration (`;`).
2. **`extern let`** — external data symbol (ADR-0047), optional `immut` and `#[linker_symbol]`.
3. **`extern "<abi>" function`** — explicit case-sensitive ABI tag (ADR-0053): `"C"`, `"win64"`, `"sysv64"`, `"efiapi"`. Always public; cannot be `private`/`package`; non-default ABI functions cannot be taken as function pointers. Test: [test.py](../../tests/abi/test.py).

---

## §9 Statement-Level Special Syntax

- **`asm { ... }`** (`unsafe`, raw brace-delimited inline asm). Tests: [inline_asm.mtm](../../tests/asm/inline_asm.mtm), [err_asm_not_unsafe.mtm](../../tests/unsafe/err_asm_not_unsafe.mtm).
- **`defer stmt` / `defer { ... }`** (LIFO scope cleanup; no `return` inside). Tests: [lifo_and_return.mtm](../../tests/defer/lifo_and_return.mtm), [err_return_in_defer.mtm](../../tests/defer/err_return_in_defer.mtm).
- **`errdefer stmt` / `errdefer { ... }`** (`Result`-returning functions only; shares LIFO stack with `defer`, ADR-0058). Tests: [errdefer_lifo.mtm](../../tests/errdefer/errdefer_lifo.mtm), [err_non_result.mtm](../../tests/errdefer/err_non_result.mtm).
- **`linear`** (`linear struct`/`enum`/`type` + `unsafe` zero-instruction `linear_into_raw`/`linear_from_raw`, ADR-0059). Tests: [linear_basic.mtm](../../tests/linear/linear_basic.mtm), [err_use_after_move.mtm](../../tests/linear/err_use_after_move.mtm).
- **`static_assert(cond);`** (compile-time assertion). Tests: [static_assert_ok.mtm](../../tests/layout/static_assert_ok.mtm), [err_static_assert.mtm](../../tests/layout/err_static_assert.mtm).
- **`unsafe { ... }` / `unsafe function`** (ADR-0032). Tests: [unsafe_block_deref.mtm](../../tests/unsafe/unsafe_block_deref.mtm), [err_deref_not_unsafe.mtm](../../tests/unsafe/err_deref_not_unsafe.mtm).
- **`match scrutinee { pat => expr, ... }`** (exhaustive enum matching, ADR-0038). Tests: [test_payload_enum.mtm](../../tests/datatypes/test_payload_enum.mtm), [err_match_nonexhaustive.mtm](../../tests/generics/err_match_nonexhaustive.mtm).

---

## Appendix: One-Page Quick Reference

| Feature | Syntax | Status |
| --- | --- | --- |
| Attributes | `#[layout]`/`#[packed]`/`#[align]`/`#[must_use]`/`#[naked]`/`#[interrupt]`/`#[panic_handler]`/`#[linker_symbol]`/`#[section]`/`#[export_name]` | ✅ |
| Punctuation | `::`, `.`, `=>`, `?`, `!=` | ✅ |
| Literals | 7 escapes, `0x`/`0o`/`0b`, `_`, `i128`/`u128`, `null` | ✅ |
| Generics | `[T]` for fn params, `(T)` for type args/aliases | ✅ |
| Refs & ptrs | `ref(T)`, `mut ref(T)`, `pointer(T)`, `pointer(immut T)`, `const T`, `address`/`dereference`/`borrow`/`borrow_mut` | ✅ |
| Type ops & casts | `size_of`/`align_of`/`offset_of`, `cast(T, x)`/`T(x)`/`x.to_i32()` | ✅ |
| Heap & intrinsics | `new`/`delete`, `volatile_*`, `atomic_*`, `memory_barrier`, `panic` | ✅ |
| Declarations | `as`, `use`, `extern function`, `extern let`, `extern "<abi>"` | ✅ |
| Statements | `asm {}`, `defer`, `errdefer`, `linear`, `static_assert`, `unsafe`, `match` | ✅ |
