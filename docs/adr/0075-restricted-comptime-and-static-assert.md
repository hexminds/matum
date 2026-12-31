---
title: Restricted comptime Evaluation and Enhanced static_assert (CM-13)
adr_id: ADR-0075
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# ADR-0075 Restricted `comptime` Evaluation and Enhanced `static_assert` (`CM-13`)

## Status

`Accepted` (2027-01-01 user approved; S1 implementation tracked in `TC-0341`).

## Background and Problem

Systems and OS-kernel programs written in Matum rely on compile-time checks and derived constants (page-table masks, GDT/IDT layout invariants, CRC lookup tables, static buffer sizes). Inspecting both frontends reveals three concrete gaps:

1. **Limited and divergent `eval_const_int` implementations**:
   - **C11 host frontend (`src/ir/irgen.c:5178-5302`)**: Supports integer literals, `size_of`, `align_of`, `offset_of`, unary `-`/`+`/`~`/`!`, and binary arithmetic/comparison/logical/bitwise operators (`&`, `|`, `^`, `<<`, `>>`). It does **not** resolve `const` identifiers, boolean literals, enum constants in the same helper, array/struct literals, or pure compile-time function calls.
   - **L2 self-hosted frontend (`compiler/src/codegen_x64.mtm:1444-1536`)**: Supports integer literals, `size_of`, `align_of`, `offset_of`, enum variants, unary `-`/`!`, and binary arithmetic/comparison/logical operators. It is **missing** bitwise operators (`~`, `&`, `|`, `^`, `<<`, `>>`), `const` identifier resolution, and unary `+`.
2. **Minimal `static_assert` diagnostics**:
   - Both `src/ir/irgen.c:5304-5312` and `compiler/src/codegen_x64.mtm:2579-2586` accept only `static_assert(cond);`.
   - Custom failure messages (`static_assert(cond, "reason");`) are not supported.
   - L2 collapses non-constant expressions and false assertions into the single message `"static assertion failed"`, whereas C11 distinguishes `"static_assert condition must be a compile-time constant"`.
3. **No compile-time pure computation or derived tables**:
   - Developers currently cannot write a deterministic pure helper (e.g., `const fn align_up(...)` or a `comptime` block computing a fixed-size lookup table) and embed the resulting value directly in `.rodata` or feed it to `static_assert` / array lengths.

## Constraints

- **I-01 / I-02 (Pipeline direction & platform-independent IR)**: Compile-time evaluation runs strictly in the frontend/semantic phase before IR/SSA lowering and contains zero x86-64 register names or assembler dialects.
- **I-03 (Single semantic resolution)**: Evaluated constants and `static_assert` checks are resolved once before backend codegen.
- **I-05 (Determinism & bootstrap fixed-point)**: Same inputs must produce byte-identical outputs across hosts and runs. No host clock, randomness, environment variables, filesystem access, or floating-point rounding differences may enter `comptime` evaluation.
- **I-06 / P-06 (Zero extra dependencies)**: No embedded scripting engine or external interpreter.
- **Dual-frontend parity**: Both C11 (`src/`) and L2 (`compiler/src/`) must implement the same language subset and diagnostic categories.
- **Pre-1.0 posture (`AGENTS.md` §3)**: Breaking refinements are acceptable before 1.0, while existing `static_assert(cond);` syntax remains valid as the single-argument form.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Recommended)**: Restricted, deterministic `comptime` AST interpreter (pure `comptime fn` + `comptime { ... }` scalar/fixed-array values) + enhanced `static_assert(cond [, "msg"])` + unified `eval_const_int` | Enables hardware layout assertions with clear messages, derived constants, and `.rodata` lookup tables; zero I/O or non-determinism; bounded step/depth budget prevents compile hangs; clean dual-frontend implementation via small AST walker | Requires careful specification of the allowed expression/statement subset and matching implementations in both C11 and L2 | **Recommended** |
| **Option B (Rejected)**: General-purpose Turing-complete metaprogramming (Zig-style arbitrary types-as-values, compile-time I/O, reflection, heap allocation) | Maximum expressive power | Massive complexity in both C11 and L2; enlarges bootstrap TCB (`ADR-0070`); high risk of non-determinism (`I-05`), slow builds, and hard-to-diagnose compile-time crashes | Rejected |
| **Option C (Rejected)**: Only patch `eval_const_int` (add bitwise ops + `const` identifiers) without `comptime` functions or custom `static_assert` messages | Smallest immediate diff | Does not deliver `CM-13`'s stated goal (derived compile-time tables and expressive hardware layout assertions); forces users to hand-maintain magic tables | Rejected |

## Proposed Decision and Rationale

### 1. Unified Constant Expression Core (S1)

Unify `eval_const_int` semantics across C11 (`src/`) and L2 (`compiler/src/`):

- **Operators**: integer literals, `bool` literals (`true`/`false`), unary `-`/`+`/`~`/`!`, binary `+`/`-`/`*`/`/`/`%`/`==`/`!=`/`<`/`<=`/`>`/`>=`/`&&`/`||`/`&`/`|`/`^`/`<<`/`>>`.
- **Overflow & UB rules**:
  - Division or remainder by zero is a compile-time diagnostic (never a compiler crash).
  - Shift count `< 0` or `>= 64` is a compile-time diagnostic.
  - Arithmetic uses explicit 64-bit two's-complement wrapping or checked semantics specified per type (proposed default: checked `i64` for signed constant expressions unless explicitly wrapped, failing cleanly with a diagnostic on signed overflow / `INT64_MIN / -1`).
- **Symbol & layout queries**:
  - `size_of(T)`, `align_of(T)`, `offset_of(S, field)`.
  - Previously declared `const` scalar identifiers (with cycle detection).
  - Enum variant integer constants (`Enum::Variant`).

### 2. Enhanced `static_assert` (S1)

Extend syntax to support an optional string-literal diagnostic message:

```matum
static_assert(cond);
static_assert(cond, "message");
```

- First argument must evaluate to a compile-time constant integer/boolean.
- Both frontends must emit **distinct** diagnostics:
  - Non-constant condition: `"static_assert condition must be a compile-time constant"`
  - False condition without message: `"static assertion failed"`
  - False condition with message: `"static assertion failed: <message>"`
- Valid at both top-level and function-block scope (matching existing `AST_STATIC_ASSERT` placement).

### 3. Restricted `comptime` Functions and Expressions (S2)

Introduce a minimal, pure, deterministic AST evaluator for:

- **Syntax**:
  - `comptime function name(params...): RetType { ... }` (explicitly annotated pure compile-time callable function).
  - `comptime { ... }` expression or `const NAME: T = comptime expr;` binding.
  - (Reuse existing `const` keyword for immutable constant bindings; `comptime` marks compile-time evaluation.)
- **Allowed types in v1**:
  - Integers (`i8`..`i64`, `u8`..`u64`), `bool`, and fixed-size arrays `[T; N]` of those scalars (for lookup tables in S3).
  - Deferred from v1: floats (avoid host rounding divergence), heap strings, `pointer`/`ref` manipulation, `union`, generic type synthesis, and reflection.
- **Allowed statements in v1**:
  - `let` (mutable or immutable local scalars/fixed arrays), assignment, `if`/`else`, `while`/`for` (bounded by step budget), `return`, `break`, `continue`.
- **Forbidden inside `comptime` (hard compile-time error)**:
  - `unsafe` blocks, inline `asm`, `volatile_*`, `atomic_*`, `extern` calls, heap allocation, global mutable state reads/writes, pointer dereference/casts, non-`comptime` function calls, and any I/O.
- **Deterministic resource budgets** (prevent non-termination while staying target-independent):
  - Max evaluation steps per top-level `comptime` evaluation: `65536` steps (configurable constant, same in C11 and L2).
  - Max call recursion depth: `64`.
  - Max local/array storage per evaluation: `64 KiB`.
  - Exceeding any budget produces a deterministic compile-time diagnostic (`"comptime evaluation step limit exceeded"`, `"comptime recursion limit exceeded"`).

### 4. Compile-Time Lookup Tables (S3)

- Allow `const TABLE: [u32; 256] = comptime build_crc_table();` to evaluate at compile time and emit directly into read-only static storage (`.rodata` / `.rdata` depending on target) with zero runtime initialization cost.
- Works identically on hosted targets (`win64`, `linux-x64`, `macos-x64`) and freestanding targets (`x64-freestanding`, `uefi`, `8086-rom` within ROM budget).

### 5. Phased Implementation Plan

| Slice | Scope | Acceptance |
| --- | --- | --- |
| **S1** | Unified `eval_const_int` (bitwise ops, `const` ident, enum variants, shift/div-zero/overflow guards) + `static_assert(cond, "msg")` + L2 diagnostic alignment | Dual-frontend positive + `compile_error` tests; `python tools/verify.py --bootstrap` exit `0` |
| **S2** | Scalar `comptime function` + `comptime { ... }` AST interpreter with step/depth/memory budgets and forbidden-op diagnostics | Dual-frontend tests (recursion limit, step limit, div-by-zero, forbidden `unsafe`/`extern` call); `--bootstrap` exit `0` |
| **S3** | Fixed-size array returns / `.rodata` constant tables (`const TABLE: [T; N] = comptime ...`) | Byte-identical `.rodata` emission test + freestanding zero-init runtime check; `--bootstrap` exit `0` |

## Positive and Negative Examples

### Positive: Hardware layout check with message and derived constant table

```matum
#[packed]
struct PageEntry {
    value: u64,
}

const PAGE_SHIFT: u64 = 12;
const PAGE_SIZE: u64 = 1 << PAGE_SHIFT;

static_assert(size_of(PageEntry) == 8, "x64 PTE must be 8 bytes");
static_assert((PAGE_SIZE & (PAGE_SIZE - 1)) == 0, "PAGE_SIZE must be a power of two");

comptime function align_up(n: u64, align: u64): u64 {
    return (n + align - 1) & ~(align - 1);
}

const KERNEL_HEAP_ALIGNED: u64 = align_up(0x1005, PAGE_SIZE); // 0x2000

comptime function make_bit_masks(): [u64; 4] {
    let out: [u64; 4] = [0, 0, 0, 0];
    let i: u64 = 0;
    while (i < 4) {
        out[i] = 1 << i;
        i = i + 1;
    }
    return out;
}

const BIT_MASKS: [u64; 4] = make_bit_masks();
```

### Negative: Non-deterministic, unsafe, or unbounded `comptime` code

```matum
extern function read_rtc(): u64;

comptime function bad_io(): u64 {
    // Error: cannot call non-comptime / extern function in comptime context
    return read_rtc();
}

comptime function bad_loop(): u64 {
    let x: u64 = 0;
    while (true) {
        x = x + 1;
    }
    // Error: comptime evaluation step limit exceeded (65536)
    return x;
}

comptime function bad_div(): i64 {
    // Error: division by zero in compile-time constant expression
    return 10 / 0;
}
```

## Negative Consequences

- Adds a small, deterministic AST interpreter to **both** C11 (`src/`) and L2 (`compiler/src/`), modestly increasing code size and bootstrap TCB (`ADR-0070`).
- Developers expecting full Zig-style type-level `comptime`, floats, or string formatting inside `static_assert` messages will hit explicit v1 restrictions.
- Fixed budgets (`65536` steps, `64` recursion depth, `64 KiB` storage) may require tuning if real OS lookup tables exceed them.

## Review Triggers

Revisit this ADR if any of the following occur:

1. A concrete Matum workload (e.g., kernel table generator or crypto primitive) hits the `65536` step or `64 KiB` storage limit.
2. Users require floating-point constant evaluation with guaranteed IEEE-754 bit-exact cross-host determinism.
3. `CM-20` Option B (L2 lightweight IR/SSA) is later adopted, allowing C11 and L2 to share a unified IR-level constant-folding design rather than separate AST walkers.

## Invariant Compliance

| Invariant | Affected? | Notes |
| --- | --- | --- |
| I-01 | No | Strictly frontend/semantic; no reverse pipeline dependency. |
| I-02 | No | Zero target registers, assembly syntax, or platform specifics in evaluator. |
| I-03 | No | Evaluated once before IR/SSA emission. |
| I-04 | No | External `tatum` / `tatum-link` toolchain unchanged. |
| I-05 | No | Pure, deterministic evaluation with fixed step/depth/memory budgets. |
| I-06～I-12 | No | Zero new dependencies; no host I/O or OS coupling. |

## Related References

- `docs/plan/compiler-maturity-plan.md` (`CM-13`)
- `src/ir/irgen.c:5178-5312` (C11 `eval_const_int` and `check_static_assert`)
- `compiler/src/codegen_x64.mtm:1444-1536`, `2579-2586` (L2 `eval_const_int` and `check_static_assert_node`)
- `docs/adr/0070-full-source-bootstrap-strategy.md` (bootstrap TCB discipline)
- `docs/adr/0073-l2-ir-and-ssa-strategy.md` (L2 AST-direct architecture)
