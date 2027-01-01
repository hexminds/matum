---
card_id: TC-0355
title: CM-21 S2: Built-in cstr type and c"..." literals (dual frontend)
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T19:38:00+08:00
adr: ADR-0079
requirements: [FR-33]
---

# TC-0355 — CM-21 S2: Nominal `CStr` Type and `c"..."` Literals (Dual Frontend)

## 1. Goal

Per accepted [ADR-0079](../../docs/adr/0079-contextual-literal-typing-and-extern-str-interop.md) §3 and §4, implement **S2** in both the **C11 host frontend** and the **L2 self-hosted frontend**:

1. Built-in nominal type **`CStr`** with an **8-byte single-pointer layout** (`size_of(CStr) == 8`, `align_of(CStr) == 8` on x64), passed in a single ABI argument/return slot (never expanded to `{ptr, len}`).
2. **`c"..."` C-string literals** (same escape syntax as `"..."`):
   - Type of `c"..."` is **`CStr`**.
   - Emitted in `.rodata`/`.rdata`/`.const` with a guaranteed trailing NUL byte (`0x00`), zero heap allocation, valid under `--target=x64-freestanding`.
   - **Compile-time embedded-NUL check**: any `\0` / `\u0000` / `\U00000000` inside `c"..."` fails with:
     `c-string literal cannot contain embedded NUL byte`
3. **Interop**:
   - Passing `c"..."` to `extern function(path: CStr, flags: i32, mode: i32)` passes the single 8-byte pointer with zero slot shift.
   - Explicit `cast(pointer(u8), c)` and `cast(CStr, ptr)` work as zero-cost 8-byte pointer reinterpretation.
   - `CStr::from_ptr(p: pointer(u8)): CStr` works as an `unsafe` constructor (requiring an `unsafe` context).
   - Implicit conversions between `CStr` and `str` / `String` are rejected.
   - Existing `BUG-158` single-slot handling for `"..."` / `str` / `String` passed to `pointer(T)` remains preserved.

## 2. Five-Element Design Plan

### 2.1 Changes and Whitelist Files

- **C11 frontend**:
  - `src/tokens.h`, `src/tokens.c`: add `TOK_CSTRING` token.
  - `src/lexer.c`: recognize `c"..."`, reuse string escape decoding, reject embedded NUL (`\0`, `\u0000`, `\U00000000`, raw NUL byte) with `c-string literal cannot contain embedded NUL byte`.
  - `src/ast.h`, `src/ast.c`: add `AST_CSTRING`, `TYPE_CSTR` (`size_of == 8`, `align_of == 8`, `type_name == "CStr"`).
  - `src/parser.c`: parse `TOK_CSTRING` → `AST_CSTRING`, recognize `CStr` type name (`TOK_IDENT` `"CStr"`).
  - `src/ir/ir.h`, `src/ir/ir.c`: add `IRV_CSTR` operand kind (single 8-byte pointer to `IrProgram.strings[lit_index]`).
  - `src/ir/irgen.c`: handle `AST_CSTRING`, `TYPE_CSTR`, `cast(pointer(u8), c)`, `cast(CStr, ptr)`, `CStr::from_ptr(p)` (`unsafe`), and implicit conversion rejections (`CStr` ↔ `str`/`String`).
  - `src/backend/x64_ir.c`: emit `IRV_CSTR` via `g_be->emit_symbol_lea(cb, "rax", label)` (single 8-byte pointer, no `edx` length load).
- **L2 self-hosted frontend**:
  - `compiler/src/tokens.mtm`: add `TK_CSTRING(): i32`.
  - `compiler/src/lexer.mtm`: recognize `c"..."` with embedded-NUL check and emit `TK_CSTRING`.
  - `compiler/src/ast.mtm`: add `AST_CSTRING(): i32`.
  - `compiler/src/parser.mtm`: parse `TK_CSTRING` → `AST_CSTRING` and recognize `"CStr"` type name.
  - `compiler/src/codegen_types.mtm`: add `TY_CSTR(): i32` (8-byte pointer size/align).
  - `compiler/src/codegen_x64.mtm`: emit `AST_CSTRING`, type-check `TY_CSTR`, handle `cast(pointer(u8), c)` / `cast(CStr, ptr)` / `CStr::from_ptr(p)`, reject implicit `CStr` ↔ `str`/`String`, and keep `is_str = 0` so ABI passing is always single-slot.
- **Tests**:
  - New suite `tests/cstr/` (`meta.json`, `test.py`, positive & negative `.mtm` cases covering both C11 and L2).
- **Docs (at closeout)**:
  - `docs/plan/compiler-maturity-plan.md` (§1 `CM-21` status → Done).
  - `docs/low-level-design.md` (document `CStr` / `c"..."` contract if needed).
  - Record measured results in this card and a new `.ai/sessions/` handoff.

### 2.2 Technical Approach

- Reuse existing string literal storage (`IrProgram.strings` in C11, `add_string` in L2) so `c"..."` emits NUL-terminated bytes in read-only data with zero duplication and zero heap allocation.
- Represent `CStr` as a distinct nominal primitive type (`TYPE_CSTR` / `TY_CSTR`) with 8-byte size/align and single-slot scalar ABI — separate from `TYPE_STR`/`TYPE_STRING` (16-byte `{ptr, len}`) and `pointer(u8)`.
- Use `IRV_CSTR` in C11 IR to keep single-pointer emission explicit and platform-independent (I-02). Mark SSA fallback cleanly where `IRV_CSTR` is not yet SSA-lowered.

### 2.3 Compatibility and Impact

- No breaking changes to existing `"..."`, `str`, `String`, or `BUG-158` `pointer(T)` interop.
- Zero runtime overhead; freestanding compatible (`--target=x64-freestanding`).

### 2.4 Rejected Alternatives and Rationale

- **Reusing `pointer(u8)` without nominal `CStr`**: rejected in ADR-0079 Option D — cannot statically reject embedded `\0` or distinguish C strings from arbitrary byte pointers.
- **Using `IRV_STR` for `c"..."`**: rejected because `IRV_STR` represents a `{ptr, len}` fat string in `x64_ir.c`; adding `IRV_CSTR` avoids conflating 8-byte and 16-byte representations.

### 2.5 Verification Method and Expected Value Source

- TDD: add `tests/cstr/` positive and negative cases.
- C11: `python tools/test.py -c cstr`
- L2: `python tools/test.py -c cstr --compiler bootstrap/matumc.exe`
- Final closeout: `python tools/verify.py --bootstrap` (exit `0`, fixed-point SHA-256 identical, 0 unexpected failures).

## 3. Acceptance Criteria

- [x] `size_of(cstr) == 8` and `align_of(cstr) == 8` on both C11 and L2.
- [x] `c"hello"` has type `cstr`, is NUL-terminated in read-only data, and passes in a single ABI slot to `extern function(path: cstr, flags: i32, mode: i32)` with zero slot shift.
- [x] `cast(pointer(u8), c)`, `cast(cstr, ptr)`, and `unsafe { cstr::from_ptr(ptr) }` work on both frontends.
- [x] `c"a\u0000b"` and `c"a\0b"` fail at compile time with `c-string literal cannot contain embedded NUL byte` on both frontends.
- [x] Implicit conversion `let s: str = c"hi";` / `let c: cstr = "hi";` fails at compile time on both frontends.
- [x] `cstr::from_ptr(ptr)` outside `unsafe` fails at compile time on both frontends.
- [x] `python tools/verify.py --bootstrap` exits `0`.

## 4. Measured Verification Results

- `python tools/verify.py --bootstrap` → `VERIFY OK` (exit `0`, total `166.61s`):
  - Gates: `check_docs`, `doc_version`, `check_copyright`, `check_drift`, `gen_ai_index`, `check_context_budget`, `docs_site_selftest`, `docs_site`, `clang_format` all `[PASS]`.
  - 28-module binary fixed point: `matumc-stage2.exe == matumc-stage3.exe -> matumc.exe` (`SHA256: ECD4ED65B1CD85A17B0C28C524EFEA51D0878CFA2E188ED8204E06214B0119E0`).
  - `test (stage0)`: **63/63 suites, 1193/1193 passed, 0 failed** (`cstr 7/7`, `never 9/9`).
  - `test (self-hosted)`: **63/63 suites, 924/924 passed, 0 failed** (`cstr 7/7`, `never 9/9`).
- Notes:
  - Revised `ADR-0079` (`0.1` → `0.2`) to use lowercase built-in **`cstr`** (matching `str`/`rune`/`never`) and leave existing `core::memory::CStr` (`src/lib/memory.mtm`) and `alloc::buffer::CString` (`src/lib/buffer.mtm`) untouched.
  - Placed `TYPE_CSTR` at the end of `src/ast.h` enum (after `TYPE_NEVER`) to preserve primitive `TypeId` ordinals.
  - Bumped L2 `cg.ext_count` fixed cap `256` → `512` (`compiler/src/codegen_x64.mtm`) to unblock stage2 assembly; logged dynamic-growth follow-up as **`BUG-167`**.
