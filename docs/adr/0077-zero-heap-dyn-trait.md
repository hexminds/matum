---
title: Zero-Heap Dynamic Trait Objects (`dynamic(Trait)`, CM-15)
adr_id: ADR-0077
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0077 Zero-Heap Dynamic Trait Objects (`dynamic(Trait)`, `CM-15`)

## Status

`Accepted` (2027-01-01 user approved; explicit `as_dynamic(Trait, ptr_or_ref)` in v1; S1 implementation pending task card).

This ADR revisits the deferral recorded in `ADR-0034` / `ADR-0035` ("dynamic erasure postponed until `ADR-0028` review") in light of `atalanta` kernel modularization needs (`CM-15` in `docs/plan/compiler-maturity-plan.md`).

## Background and Problem

Matum currently supports **static monomorphized traits** (`ADR-0035` / `ADR-0062`):

- `trait Name { function m(p1: T1, ...): R; }` declares a method-signature family whose implicit first parameter is the concrete implementing type.
- `trait Sub: Super { ... }` and `impl Trait for Type;` support marker traits and supertrait hierarchies.
- Generic functions constrain type parameters with `A: TraitName` and monomorphize to direct calls (`__T<hash>`).
- `trait` names are rejected in type positions (`trait 'X' cannot be used as a type`).

However, OS kernels like `atalanta` (whose `kernel.mtm` has grown past 7,200 lines) need **heterogeneous runtime dispatch without heap allocation** for driver and subsystem boundaries:

- **VFS / file handles**: storing `Fat32File`, `TmpfsFile`, or `DevConsoleFile` behind a uniform reader/writer interface.
- **Block devices**: dispatching reads/writes across `AtaDisk`, `AhciDisk`, or `RamDisk` via a single mount table.
- **Consoles / logging sinks**: routing `write_str` to VGA, COM1 serial, or ring buffers interchangeably.
- **IPC / device registries**: fixed-size static arrays of heterogeneous driver handles in freestanding kernels with no heap.

Without zero-heap dynamic dispatch, callers are forced to either duplicate giant `match` / `enum` dispatchers everywhere or hand-roll fragile `struct { data: pointer(byte); fn_read: function(...): i64; ... }` callback tables with no compiler-verified trait conformance.

## Constraints

- **I-01 / I-02 (Pipeline direction & platform-independent IR)**: `dynamic(Trait)` parsing, vtable layout generation, object-safety checks, coercion, and method-call lowering happen in the frontend / IR generation phase (`src/ir/` and L2 `codegen_x64.mtm`) using existing aggregate fields, function-symbol `IR_LEA`, and `IRF_INDIRECT` calls (`ADR-0026`). No x86-64 register names or assembler dialects may enter `src/ir/`.
- **I-03 (Single semantic resolution)**: Object-safety validation, vtable slot ordering, method-thunk resolution, and coercion checks occur once during semantic/IR generation.
- **I-05 (Dual-frontend parity)**: Both C11 (`src/`) and L2 (`compiler/src/`) must share the same syntax, 2-pointer ABI layout, deterministic vtable symbol naming, and diagnostic categories.
- **I-06 / P-06 (Zero heap, freestanding-compatible)**: Creating, passing, copying, and calling a `dynamic(Trait)` value **must never call `malloc`/`realloc`/`free`**, must emit no RTTI metadata, and must work identically under `--target=x64-freestanding --no-runtime`.
- **I-08 (Determinism)**: Vtable slot order is strictly declaration order (supertraits depth-first, then the trait's own methods). Vtable symbol names are deterministic hashes/mangles with no paths or timestamps.
- **Builds on existing mechanisms**: Reuses `AST_TRAIT_DECL` (`ADR-0035`), `IRF_INDIRECT` / `IR_LEA` (`ADR-0026`), and non-escaping borrow rules (`ADR-0033` / `ADR-0060`).
- **Pre-1.0 posture (`AGENTS.md` §3)**: Breaking refinements remain possible before 1.0, while existing static `A: TraitName` monomorphization is completely unaffected.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Recommended)**: Explicit full-word type constructor `dynamic(Trait)` (value/borrow-backed `{ data_ptr: pointer(byte), vtable_ptr: pointer(byte) }`) with static read-only vtables in `.rodata`/`.data` and zero heap allocation | Zero heap, works in freestanding kernels; exact 16-byte ABI (2 pointers, `size_of == 16`, `align_of == 8` on x64); matches Matum's full-word parenthesized grammar (`pointer(T)`, `dereference(p)`, `address(x)`, `function(...)`); compiler verifies trait conformance and emits vtables + thunks automatically | Requires object-safety rules (no generic methods, fixed receiver slot); adds `dynamic` keyword; caller must ensure the backing concrete object outlives the fat pointer (enforced for `ref`/`mut ref` by M3 rules) | **Recommended** |
| **Option B (Rejected)**: Abbreviated `dyn(Trait)` or bare `dyn Trait` syntax | Shorter spelling / familiar to Rust users | Abbreviating `dyn` breaks Matum's full-word keyword convention (`pointer`, `dereference`, `address`, `function`); bare form also adds parser ambiguity in `let x: dyn Foo;`, `dyn Foo[N]`, `pointer(dyn Foo)` | Rejected |
| **Option C (Rejected)**: Heap-allocated `Box(dynamic(Trait))` only | Owns the concrete value so lifetime is trivially safe | Requires a heap allocator; unusable in early boot, interrupt handlers, static driver tables, and freestanding kernels without `malloc` | Rejected |
| **Option D (Rejected)**: Tagged `enum` closed sum type everywhere | Exhaustive matching, no indirect calls | Closed world: adding a new driver requires editing central enums across modules; poor modularity for `atalanta` | Rejected |
| **Option E (Rejected)**: Hand-written callback structs (status quo) | Zero compiler changes | Boilerplate per driver; no compiler check that a struct satisfies a named trait contract; easy to mismatch function pointer signatures or forget fields | Rejected |

## Proposed Decision and Rationale

### 1. Keyword and Type Syntax

Add **`dynamic`** (full word, consistent with `pointer`, `dereference`, `address`, `function`) as a type-constructor keyword matching Matum's existing parameterized type syntax:

- **`dynamic(TraitName)`** — a 16-byte (on x64) two-word fat pointer holding:
  ```matum
  // Conceptual layout (compiler-managed, 16 bytes, align 8 on x64):
  struct DynamicObject {
      data_ptr: pointer(byte);    // offset 0: address of concrete value
      vtable_ptr: pointer(byte);  // offset 8: address of static vtable
  }
  ```
- Module-qualified trait names are supported: `dynamic(ns::TraitName)`.
- Bare `TraitName` remains **forbidden** in type positions (`trait 'X' cannot be used as a type`, preserving `ADR-0035`).
- `dynamic(TraitName)` is a first-class type: allowed in parameters, return types (subject to borrow rules), struct fields, and fixed-size arrays (`dynamic(BlockDev)[8]`).

### 2. Construction (Zero-Heap Coercion)

A `dynamic(TraitName)` value is constructed explicitly from an address/borrow of a concrete value that satisfies `TraitName`:

```matum
// Explicit coercion (v1):
let dev: dynamic(BlockDev) = as_dynamic(BlockDev, address(ata));
// Or via borrow/mutable borrow (respecting M3 non-escaping rules):
let dev_ref: dynamic(BlockDev) = as_dynamic(BlockDev, mut ref(ata));
```

*(Open question Q1 for user approval: prefer explicit built-in `as_dynamic(Trait, ptr_or_ref)` in v1 for clarity and minimal parser impact, or implicit coercion at `let d: dynamic(T) = address(x);` / call-argument sites? This ADR recommends starting with **explicit `as_dynamic(Trait, ptr_or_ref)`** in S1, and optionally evaluating implicit coercion later.)*

Construction steps (zero heap):
1. Verify at compile time that `Trait` is **object-safe** (Section 3).
2. Verify that the concrete pointee type `C` satisfies `Trait` (including all supertraits, reusing `ADR-0035` / `ADR-0062` signature checking).
3. Emit (or reuse by deterministic symbol name) a static read-only vtable for `(Trait, C)` containing function pointers for every method in declaration order.
4. Populate `{ data_ptr = ptr_value, vtable_ptr = &vtable_Trait_C }`.

### 3. Object Safety Rules (Compile-Time Errors)

A trait is **object-safe** (usable in `dynamic(Trait)`) if and only if:

1. All methods have a fixed non-generic signature (no method-level `[T]` type parameters) → `"trait 'T' is not object-safe: generic method 'm'"`.
2. The trait has at least one method (empty marker traits cannot carry a meaningful dynamic interface in v1) → `"trait 'T' is not object-safe: empty marker trait"`. *(Marker traits like `NonBlockingAllocator` remain static bounds only.)*
3. If the trait inherits from supertraits (`trait Sub: Super`), every supertrait must also be object-safe (empty marker supertraits are skipped in vtable layout while the child's own methods populate the vtable).
4. Unsupported target: `8086-rom` rejects `dynamic(Trait)` explicitly (consistent with `ADR-0026` function-pointer restriction) → `"dynamic trait objects are not supported on 8086-rom"`.

### 4. Vtable Layout and Method Dispatch

- **Slot ordering**: Deterministic, strictly declaration order — inherited supertrait methods first (depth-first, left-to-right, deduplicated by signature), followed by the trait's own declared methods.
- **Vtable symbol naming**: Deterministic global read-only symbol:
  ```
  __vtbl_<TraitName>__<ConcreteCanonicalType>_<fnv1a8hex>
  ```
  containing one pointer-sized entry (`.quad` / `dq`) per method slot, placed in `.rodata` (or `.rdata` on COFF / `.const` on Mach-O / `.data` fallback where required).
- **By-value receiver thunks**: In `ADR-0035`, trait implementations take the concrete type as parameter 0 (`function read_blk(d: AtaDisk, lba: u64): i32` or `function read_blk(d: pointer(AtaDisk), lba: u64): i32`).
  - If the implementation's first parameter is a pointer/reference (`pointer(C)`, `ref(C)`, `mut ref(C)`), the vtable slot points **directly** to the implementation function (zero wrapper overhead!).
  - If the implementation's first parameter is a **value** `C` (`sizeof(C) <= 8` or larger struct), the compiler emits a tiny deterministic trampoline thunk `__dthunk_<Trait>__<C>__<method>(data_ptr: pointer(byte), args...)` that loads/copies `*cast(pointer(C), data_ptr)` and tail/direct-calls the real implementation.
- **Method call lowering (`dev.read_blk(lba)`)**:
  1. Load `data = dev.data_ptr` (offset 0) and `vtbl = dev.vtable_ptr` (offset 8).
  2. Load `fn_ptr = *(vtbl + slot_index * 8)`.
  3. Perform indirect call (`IRF_INDIRECT`) `fn_ptr(data, lba)`.
  - Zero RTTI, zero dynamic lookup, single pointer dereference + indirect call.

### 5. Lifetime and Safety Semantics

- `dynamic(Trait)` is a **non-owning fat pointer** (analogous to `RawSlice` / `Slice` in `ADR-0060`):
  - Constructing from `ref(x)` / `mut ref(x)` obeys M3 non-escaping borrow rules (cannot return a `dynamic(Trait)` borrowing a local stack variable).
  - Constructing from a raw `pointer(C)` (e.g. static global driver instance `&g_ata_disk` in a kernel) is allowed in `unsafe` context (or follows existing raw-pointer rules), matching freestanding driver registries where instances live for `'static`.
- **No automatic `Drop` / destructor slot** in v1 (consistent with Matum's non-goal of implicit destructors; resources use explicit `deinit` / `defer` / `errdefer`).

### 6. Phased Implementation Plan

| Slice | Scope | Acceptance |
| --- | --- | --- |
| **S1** | Lexer/Parser (`dynamic` keyword, `dynamic(Trait)` type syntax, `as_dynamic(Trait, ptr)` builtin) + `TypeTable` / AST support + object-safety validation + conformance check + `8086-rom` rejection in **both** C11 (`src/`) and L2 (`compiler/src/`) | Dual-frontend `compile_error` tests for non-object-safe traits, missing impl, bare `Trait` type, and `8086-rom`; `size_of(dynamic(T)) == 16`; `python tools/verify.py --bootstrap` exit `0` |
| **S2** | Deterministic vtable emission (`.rodata`/`.rdata`), direct slot binding (for pointer/ref receivers) + trampoline thunks (for by-value receivers), and `dev.method(args...)` indirect dispatch lowering in C11 (`src/ir/irgen.c`) and L2 (`compiler/src/codegen_x64.mtm`) | Dual-frontend runtime tests: heterogeneous array `dynamic(Writer)[2]`, supertrait dispatch, pointer-receiver & value-receiver impls, freestanding `--no-runtime` build with zero heap symbols; `python tools/verify.py --bootstrap` exit `0` |

## Positive and Negative Examples

### Positive: Heterogeneous Freestanding Console / Block Device Dispatch

```matum
trait Writer {
    function write_byte(b: u8): i32;
}

struct SerialWriter {
    port: u16;
}

struct VgaWriter {
    cursor: u32;
}

function write_byte(w: pointer(SerialWriter), b: u8): i32 {
    // Write byte to COM1 port
    return 1;
}

function write_byte(w: pointer(VgaWriter), b: u8): i32 {
    // Write byte to VGA buffer
    w.cursor = w.cursor + 1;
    return 1;
}

function emit_ok(out: dynamic(Writer)): i32 {
    return out.write_byte(cast(u8, 79)) + out.write_byte(cast(u8, 75));
}

function main(): i32 {
    let s: SerialWriter = SerialWriter { port: cast(u16, 0x3F8) };
    let v: VgaWriter = VgaWriter { cursor: 0 };
    let sinks: dynamic(Writer)[2] = [
        as_dynamic(Writer, address(s)),
        as_dynamic(Writer, address(v))
    ];
    let total: i32 = 0;
    for (let i: i32 = 0; i < 2; i = i + 1) {
        total = total + emit_ok(sinks[i]);
    }
    return total; // 4
}
```

### Negative: Non-Object-Safe, Missing Conformance, and Bare Trait Type

```matum
// 1. Bare trait name in type position remains forbidden (ADR-0035):
function bad_bare(w: Writer): void { }
// error: trait 'Writer' cannot be used as a type

// 2. Empty marker trait cannot be used as dynamic(T):
trait Marker { }
function bad_marker(m: dynamic(Marker)): void { }
// error: trait 'Marker' is not object-safe: empty marker trait

// 3. Concrete type missing a required method:
struct Broken { x: i32; }
function bad_missing(): void {
    let b: Broken = Broken { x: 0 };
    let w: dynamic(Writer) = as_dynamic(Writer, address(b));
    // error: type 'Broken' does not implement trait 'Writer': missing 'write_byte' with matching signature
}
```

## Consequences

### Positive

- Enables clean, zero-heap driver/subsystem interfaces (`VFS`, `BlockDev`, `Console`, `IPC`) in `atalanta` without central closed `enum`s or fragile hand-rolled callback structs.
- Reuses existing `trait` declarations, `IRF_INDIRECT` calls, and deterministic symbol mangling.
- Exact 16-byte ABI with predictable single-indirection dispatch cost.

### Negative

- Indirect calls inhibit inlining and devirtualization compared to static `A: TraitName` monomorphization.
- Adds a new keyword (`dynamic`) and a new type-table entry kind across both C11 and L2 frontends.
- Value-receiver implementations incur one tiny trampoline thunk per `(Trait, Concrete, method)` triple (avoidable whenever implementations take `pointer(C)` / `ref(C)` / `mut ref(C)`).

## Review Triggers

Revisit this ADR if any of the following occur:

1. `atalanta` requires **object-to-supertrait upcasting** (`dynamic(Sub)` → `dynamic(Super)`), which requires either embedded supertrait vtable offsets or sub-vtable pointers.
2. `atalanta` requires **implicit coercion** (`let w: dynamic(Writer) = address(s);`) to reduce verbosity across many call sites.
3. Static vtable duplication across multiple translation units causes measurable binary bloat (triggering weak/COMDAT deduplication in `tatum-link`).
4. Cross-trait / multi-trait objects (`dynamic(Read + Write)`) become necessary.

## Invariant Compliance

- **I-01 (Unidirectional pipeline)**: Satisfied; no backend → frontend back-edges.
- **I-02 (Platform-independent IR)**: Satisfied; lowers to struct fields, `IR_LEA`, and `IRF_INDIRECT`.
- **I-03 (Single semantic resolution)**: Satisfied; object safety and vtable slots resolved once before codegen.
- **I-05 (Dual-frontend parity)**: Satisfied; S1 and S2 require both C11 and L2 + L2 fixed point.
- **I-06 (Zero extra dependencies / freestanding)**: Satisfied; zero heap, zero RTTI, zero external libraries.
- **I-08 (Determinism)**: Satisfied; declaration-order vtable layout and deterministic symbol names.
- **I-10 (Change control)**: L3 language-keyword addition; no implementation code until this ADR is `Accepted` and explicitly approved by the user.

## Traceability

- Related ADRs: `ADR-0026` (restricted function pointers), `ADR-0028` (monomorphized generics), `ADR-0033` / `ADR-0060` (references and non-escaping borrows), `ADR-0034` / `ADR-0035` / `ADR-0062` (static traits & supertraits).
- Related Plan: `docs/plan/compiler-maturity-plan.md` (`CM-15`, T1 priority for `atalanta`).
- Related Requirements: `FR-33` (trait contract extension; to be updated in `docs/03-requirements.md` and `docs/07-traceability.md` upon acceptance).
