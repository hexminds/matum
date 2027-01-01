---
card_id: TC-0352
title: CM-21 S1: Contextual integer literal typing, range checks, and strict overload ambiguity rejection
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T18:40:00+08:00
adr: ADR-0079
requirements: [FR-33]
---

# TC-0352 — CM-21 S1: Contextual Integer Literal Typing (Dual Frontend)

## 1. Goal

Per accepted [ADR-0079](../../docs/adr/0079-contextual-literal-typing-and-extern-str-interop.md) §1, §2, and §4, implement **S1** in both the **C11 host frontend** and the **L2 self-hosted frontend**:

1. **Contextual typing for unsuffixed integer literals** (`AST_NUMBER` without `i128`/`u128` suffix) in all type-directed contexts:
   - Variable / global / constant initializer (`let x: u64 = 8;`)
   - Assignment and dereference store RHS (`g_heap_base = 0x20000000;`, `dereference(p) = 0x1F7;`)
   - Function return expression (`return 0;`)
   - Function / method call argument (`port_out16(0x1F7, 0);`)
   - Struct field / array element initializer (`PageEntry { raw: 0 }`, `let a: u64[4] = [0, 1, 2, 3];`)
   - Binary operators (`+`, `-`, `*`, `/`, `%`, `&`, `|`, `^`, `==`, `!=`, `<`, `<=`, `>`, `>=`) when one operand is an unsuffixed integer literal (optionally wrapped in unary `-` / `~`) and the other has concrete integer type `T`
   - Unary `-` and `~` propagating contextual integer type `T`
2. **Compile-time range checking**: validate `[min(T), max(T)]` for every contextually typed integer literal (including unary `-`), emitting `integer literal out of range for '<T>'`.
3. **Strict overload ambiguity rejection**: when an unsuffixed integer literal matches multiple integer overloads of a function (e.g., `foo(i32)` and `foo(u64)`), reject as ambiguous (`ambiguous call to overloaded function '<name>' for integer literal; specify explicit type with cast(...)`) instead of silently defaulting to `i32`.
4. **No implicit conversions for non-literals**: typed variables still require explicit `cast(T, x)`.
5. Note on `BUG-164`: already fixed in `compiler/src/parser.mtm:1728-1731` (verifies `name == "_"` on untyped `let`).

## 2. Five-Element Design Plan

### 2.1 Changes and Whitelist Files

- **C11 frontend**:
  - `src/ir/irgen.c`:
    - Extend `ast_is_unsuffixed_int_lit` helper (and add `ast_is_contextual_int_lit` supporting unary `-` / `~` wrappers and `check_int_lit_range(node, val, neg, target_type)`).
    - Thread `expected_type` into `lower_expr_expected(cx, node, expected)` (keeping `lower_expr` delegating with `TYPE_VOID`) across `let`/global/const init, assignment/store RHS, `return`, call/method args, struct/array initializers, binary ops (excluding shift RHS), and unary `-`/`~`.
    - Update overload resolution (`src/ir/irgen.c:2360-2426`) to detect when an unsuffixed integer literal argument fits multiple integer overloads and emit `ambiguous call to overloaded function '<name>' for integer literal; specify explicit type with cast(...)`.
- **L2 self-hosted frontend**:
  - `compiler/src/codegen_x64.mtm`:
    - Add contextual integer literal helpers (`is_unsuffixed_int_lit`, `check_int_lit_range_l2`).
    - Propagate expected integer type across `let`/global init, assignment/deref store, `return`, call args, struct/array init, binary ops, and unary `-`/`~`.
    - Update overload resolution (`compiler/src/codegen_x64.mtm:5934-6100`) to reject ambiguous unsuffixed integer literal matches with the matching diagnostic.
- **Tests**:
  - New suite `tests/contextual_literals/` (`meta.json`, `test.py`, positive & negative `.mtm` cases covering both C11 and L2).
- **Docs (at closeout)**:
  - Update `docs/plan/compiler-maturity-plan.md` §1 status for `CM-21` and bump version (`+0.1`).
  - Record measured results in this card and a new `.ai/sessions/` handoff.

### 2.2 Technical Approach

- Purely frontend / IR-gen (`src/ir/irgen.c` and `compiler/src/codegen_x64.mtm`), emitting literals directly at the resolved target width with zero runtime overhead and no backend dialect leak (I-01 / I-02 / I-03 / I-06).
- Existing `i128`/`u128` suffixed literals remain handled unchanged; contextual typing applies only to unsuffixed integer literals.
- Shift (`<<`, `>>`): LHS uses contextual expected type; RHS (shift count) does not force the LHS type.

### 2.3 Compatibility and Impact

- Code that already uses explicit `cast(T, lit)` continues to compile identically.
- Any existing call to an overloaded integer function passing an unsuffixed literal where multiple overloads fit will now be rejected as ambiguous (intentional per ADR-0079 Q1); any such test hits will be reviewed against the ADR before touching.
- Variables and non-literal expressions remain strictly typed (no implicit conversions).

### 2.4 Rejected Alternatives and Rationale

- **Integer literal suffixes (`8u64`, `0x1F7u16`)**: rejected in ADR-0079 Option B as unintuitive when `cast(T, lit)` covers rare ambiguous sites.
- **Implicit conversions between typed variables**: rejected in ADR-0079 Option C to preserve explicit-cast safety.
- **Silently defaulting ambiguous overloads to `i32`**: rejected in ADR-0079 Q1 to eliminate hidden defaults.

### 2.5 Verification Method and Expected Value Source

- TDD: add `tests/contextual_literals/` positive and negative cases first (confirm failing baseline where applicable).
- C11: `python tools/test.py -c contextual_literals`
- L2: `python tools/test.py -c contextual_literals --compiler bootstrap/l2_stage3.exe`
- Final closeout: `python tools/verify.py --bootstrap` (exit code `0`, L2 fixed point SHA-256 identical, 0 unexpected failures).

## 3. Acceptance Criteria

- [x] Positive cases pass on both C11 and L2: `let` (`u64`/`u32`/`u8`/`i8`/`u16`/`usize`), assign & deref store, `return`, call args, struct/array init, binary ops (`+`, `-`, `*`, `&`, `|`, `==`, `<`), unary `-`/`~`, shift count independence.
- [x] Negative cases fail with matching diagnostics on both C11 and L2:
  - `let a: u8 = 256;` / `let b: u8 = -1;` / `let c: i8 = 128;` / `let d: i8 = -129;` → `integer literal out of range for '<T>'`
  - `foo(8)` with `foo(i32)` and `foo(u64)` → `ambiguous call to overloaded function 'foo' for integer literal; specify explicit type with cast(...)`
  - `let w: u64 = n;` (where `n: i32`) → still rejected (no implicit variable conversion)
- [x] `python tools/verify.py --bootstrap` exits `0`.

## 4. Measured Verification Results

- `python tools/verify.py --bootstrap` → `VERIFY OK` (exit `0`, total `208.54s`):
  - Gates: `check_docs`, `doc_version`, `check_copyright`, `check_drift`, `gen_ai_index`, `check_context_budget`, `docs_site_selftest`, `docs_site`, `clang_format` all `[PASS]`.
  - L2 28-module binary fixed point: `l2_stage2.exe == l2_stage3.exe` (`SHA256: 95F55CC496AEC873C3A4FC0BB1513EC7FDBBF9EE2B69D3C17A71A02B8A0DA498`).
  - C11 release full suite: **62/62 suites, 1186/1186 passed, 0 failed** (`contextual_literals 9/9`).
  - L2 (`l2_stage3.exe`) full suite: **62/62 suites, 917/917 passed, 0 failed** (`contextual_literals 9/9`).
- Implementation notes discovered during verification:
  - Exempted `print`/`println` (bare and `__print`/`__println` mangled forms) from contextual integer literal overload ties so `print(0)`/`println(42)` keep natural `int`/`i64` selection.
  - Kept peer contextual typing in C11 `lower_binary` scoped to `type_size >= 4` so sub-32-bit promotion arithmetic (`u16 - 70000`, `u8 + 100`) keeps `i32` promotion semantics.
  - Fixed L2 `expr_base_type_tag` to preserve `loc_elem_type`/`glob_elem_type` for integers (so `pointer(byte)` keeps `u8` instead of falling back to `i8`).
  - Fixed L2 `to_i8`/`to_u8`/etc. explicit truncating cast intrinsics to skip contextual range checking on integer literal arguments.
  - Guarded L2 `ctx_is_unsuffixed_num` on `np.text_len <= 0` because L2 parses `null` as `AST_NUMBER` with empty text span.
