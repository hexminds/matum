---
title: Hardware Packed Struct Bitfields (CM-14)
adr_id: ADR-0076
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0076 Hardware Packed Struct Bitfields (`CM-14`)

## Status

`Accepted` (2027-01-01 user approved; S1 implementation tracked in `TC-0345`).

## Background and Problem

Systems and OS-kernel code written in Matum (notably `atalanta`) frequently models fixed-width hardware descriptors and control registers:

- x86-64 **page-table entries (PTE/PDE/PDPT/PML4E)** (`64-bit`),
- **GDT / IDT / TSS descriptors** (`64-bit` / `128-bit`),
- **PCI / PCIe configuration registers** (`16-bit` / `32-bit`),
- **APIC / MSR / port control words** (`32-bit` / `64-bit`).

`ADR-0049` delivered `#[packed]` and `#[align(N)]` for **byte-level** struct layout, which removes inter-field byte padding. However, Matum still lacks **sub-byte bitfield** support. As a result, kernel code must manually maintain magic shift counts and bitmasks (`(pte >> 12) & 0x000FFFFFFFFFF`), which is error-prone and cannot be verified by the compiler against accidental bit-width overflow, overlapping ranges, or missing reserved bits.

## Constraints

- **I-01 / I-02 (Pipeline direction & platform-independent IR)**: Bitfield parsing, layout validation, and read/write lowering happen in the frontend / IR generation phase (`src/ir/` and L2 `codegen_x64.mtm`) using ordinary integer shifts, masks, and loads/stores. No new x86-64 register names, bit-test instructions, or assembler dialects may enter `src/ir/`.
- **I-03 (Single semantic resolution)**: Each bitfield's `bit_offset`, `bit_width`, signedness, and backing integer width are resolved once during struct layout registration.
- **I-05 (Dual-frontend parity)**: Both C11 (`src/`) and L2 (`compiler/src/`) must accept the same syntax, compute identical LSB-first bit offsets, and emit matching diagnostic categories.
- **I-08 (Determinism)**: Bit ordering, field packing, padding zero-initialization, and read-modify-write masking are 100% deterministic across targets and hosts.
- **I-06 / P-06 (Zero extra dependencies)**: Purely frontend/lowering work; no external tools or libraries.
- **Builds on `ADR-0049`**: Reuses the existing `#[packed]` / `#[layout(packed)]` struct attribute slot rather than introducing a parallel struct modifier.
- **Pre-1.0 posture (`AGENTS.md` §3)**: Breaking refinements remain possible before 1.0, while existing non-bitfield `#[packed]` structs are completely unaffected.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Recommended)**: `#[packed]` bitfield fields using `name: BaseType : Width;` with mandatory LSB-first order, explicit backing size in `{8, 16, 32, 64}` bits, and pure shift/mask lowering | Familiar to systems programmers (C-like field syntax with Matum colon types); reuses `ADR-0049` `#[packed]`; catches width/total-bit bugs at compile time; minimal IR impact; straightforward to mirror in both C11 and L2 | Requires forbidding `&s.field`, mixing normal and bitfield fields in v1, and limiting v1 backing size to 64 bits | **Recommended** |
| **Option B (Rejected)**: C-style implementation-defined bitfields (unspecified packing direction, storage-unit straddling, and signedness rules) | Syntactically identical to legacy C | Violates determinism (`I-08`) and defeats the purpose of hardware-exact register mapping | Rejected |
| **Option C (Rejected)**: Zig-style `packed struct(u64) { ... }` header syntax | Explicit backing type written on the struct header | Introduces a second struct declaration grammar divergent from `#[packed]` / `#[layout(packed)]` (`ADR-0049`); higher parser churn in both frontends | Rejected |
| **Option D (Rejected)**: Library/macro-only bitfield helper functions | Zero compiler changes | Matum has no hygienic macro system; helper functions lose field-level readability and compile-time coverage/overlap checks | Rejected |

## Proposed Decision and Rationale

### 1. Syntax

Inside a `#[packed]` (or `#[layout(packed)]`) `struct`, a field declaration may carry a compile-time constant bit-width specifier:

```matum
field_name: BaseType : Width;
```

Unnamed reserved / padding bitfields use `_` as the field name:

```matum
_: u64 : 12;
```

- `BaseType` must be one of `bool`, `u8`, `u16`, `u32`, `u64`, `i8`, `i16`, `i32`, `i64`.
- `Width` must be a compile-time constant integer expression (evaluated via `eval_const_int` from `ADR-0075`).
- In v1, all fields of a bitfield struct must be bitfields (mixing regular fields and bitfields in the same struct is rejected to keep the backing-storage model single-unit and unambiguous).

### 2. Layout and Validation Rules

- **Bit ordering**: Strictly **LSB-first** in declaration order. The first field starts at `bit_offset = 0`; each subsequent field starts at `prev_offset + prev_width`.
- **Backing storage size**: The sum of all field widths (`total_bits`) must be exactly one of **`{8, 16, 32, 64}`** bits, yielding a struct size of `1`, `2`, `4`, or `8` bytes (`total_align = 1` unless raised by `#[align(N)]` per `ADR-0049`).
  - Rationale: Every v1 bitfield struct maps 1-to-1 to a single standard integer load/store (`u8`/`u16`/`u32`/`u64`). Requiring an exact match forces developers to declare reserved `_` bits explicitly so a 63-bit or 65-bit typo in a hardware register cannot silently compile.
- **Per-field checks** (hard compile-time errors):
  1. Bitfield declared outside a `#[packed]` / `#[layout(packed)]` struct → `"bitfield requires a #[packed] struct"`.
  2. Non-constant or non-integer `Width` → `"bitfield width must be a compile-time integer constant"`.
  3. `Width <= 0` or `Width > bit_size(BaseType)` → `"bitfield width out of range for field type"`.
  4. `BaseType == bool` and `Width != 1` → `"bool bitfield must have width 1"`.
  5. Unsupported `BaseType` (float, pointer, struct, array, enum, `i128`/`u128` in v1) → `"unsupported bitfield base type"`.
  6. `total_bits` not in `{8, 16, 32, 64}` → `"packed bitfield struct total width must be 8, 16, 32, or 64 bits"`.
  7. Mixing bitfield and non-bitfield fields in the same struct → `"cannot mix bitfield and non-bitfield fields in the same struct"`.
- **Address-taking forbidden**: Taking the address of a bitfield (`&entry.present`, `ref(entry.present)`, `mut ref(entry.present)`) is a compile-time error: `"cannot take address of a bitfield"`.

### 3. Lowering Semantics (Read / Write / Construction)

Let `T_backing` be the unsigned integer matching `total_bits` (`u8`, `u16`, `u32`, or `u64`), `off` be `field.bit_offset`, `w` be `field.bit_width`, and `raw_mask = (w == 64) ? ~0ULL : ((1ULL << w) - 1ULL)`.

- **Field read (`s.field`)**:
  1. Load `raw: u64 = zero_extend(load_backing(s))`.
  2. Extract `bits: u64 = (raw >> off) & raw_mask`.
  3. If `BaseType` is unsigned (`u8`..`u64`) or `bool`, return `bits` (truncated/cast to `BaseType`).
  4. If `BaseType` is signed (`i8`..`i64`), sign-extend from bit `w - 1`: `shift = 64 - w; return (cast(i64, bits << shift)) >> shift;` (cast to `BaseType`).
- **Field write (`s.field = v`)**:
  1. Compute `shifted_mask = raw_mask << off`.
  2. Load `old: u64 = zero_extend(load_backing(s))`.
  3. Compute `new_val: u64 = (old & ~shifted_mask) | ((cast(u64, v) & raw_mask) << off)`.
  4. Store `truncate(new_val, T_backing)` back to `s`.
- **Unnamed padding (`_`)**: Ignored on read/write; cannot be referenced by name.
- **Struct literal construction**: Initialize `acc: u64 = 0`, apply each named field's `(cast(u64, expr) & raw_mask) << off` via bitwise OR, and store `acc` into the backing integer. Unnamed `_` fields are always `0`.
- **Non-atomic / non-volatile note**: Plain bitfield writes emit a non-atomic read-modify-write. For memory-mapped I/O (MMIO) registers where read side-effects or atomicity matter, callers must read/write the whole backing word via `volatile_read` / `volatile_write` (see Review Triggers).

### 4. Phased Implementation Plan

| Slice | Scope | Acceptance |
| --- | --- | --- |
| **S1** | Parser + AST (`bit_width` field metadata) + layout calculation (`bit_offset`, `total_bits` check) + all 7 validation diagnostics + address-of guard in **both** C11 (`src/`) and L2 (`compiler/src/`) | Dual-frontend `compile_error` tests for every rule; `size_of(BitfieldStruct)` verified; `python tools/verify.py --bootstrap` exit `0` |
| **S2** | Read / write / struct-literal lowering (unsigned, signed sign-extension, `bool`, `_` padding, 8/16/32/64-bit backing widths) in C11 `src/ir/irgen.c` and L2 `compiler/src/codegen_x64.mtm` | Dual-frontend runtime tests including a 64-bit x86-64 PTE, 16-bit PCIe command register, and signed offset field; `python tools/verify.py --bootstrap` exit `0` |

## Positive and Negative Examples

### Positive: x86-64 Page Table Entry (`64-bit`) and PCIe Command Register (`16-bit`)

```matum
#[packed]
struct PageEntry {
    present: bool : 1;
    writable: bool : 1;
    user: bool : 1;
    write_through: bool : 1;
    cache_disable: bool : 1;
    accessed: bool : 1;
    dirty: bool : 1;
    huge_page: bool : 1;
    global: bool : 1;
    avail_low: u8 : 3;
    pfn: u64 : 40;
    avail_high: u16 : 11;
    no_exec: bool : 1;
}

static_assert(size_of(PageEntry) == 8, "x64 PTE must be 8 bytes");

#[packed]
struct SignedField16 {
    lo: u8 : 4;
    delta: i8 : 4;   // two's complement -8..7
    _: u8 : 8;       // explicit reserved padding to reach 16 bits
}

static_assert(size_of(SignedField16) == 2, "SignedField16 must be 2 bytes");
```

### Negative: Invalid bitfield declarations and address-taking

```matum
struct NotPacked {
    flag: bool : 1;            // Error: bitfield requires a #[packed] struct
    rest: u8 : 7;
}

#[packed]
struct BadTotalWidth {
    a: u8 : 3;
    b: u8 : 4;                 // Error: total width 7 not in {8, 16, 32, 64}
}

#[packed]
struct BadFieldWidth {
    flag: bool : 2;            // Error: bool bitfield must have width 1
    rest: u8 : 6;
}

#[packed]
struct OverflowField {
    x: u8 : 9;                 // Error: bitfield width out of range for u8
}

function bad_addr(p: mut ref(PageEntry)): ref(bool) {
    return ref(p.present);     // Error: cannot take address of a bitfield
}
```

## Negative Consequences

- Does not support `128-bit` bitfield structs (e.g., full 128-bit x86-64 IDT/TSS entries must be modeled as two 64-bit halves in v1).
- Plain bitfield read-modify-write is non-volatile and non-atomic, so MMIO registers require discipline at the call site until explicit volatile struct/register views are designed.
- Adds bitfield metadata and shift/mask lowering logic to both C11 (`src/`) and L2 (`compiler/src/`).

## Review Triggers

Revisit this ADR if any of the following occur:

1. `atalanta` needs native `128-bit` bitfield descriptors (e.g., x86-64 long-mode IDT/TSS entries) as a single struct.
2. Kernel MMIO drivers require compiler-enforced `volatile` bitfield access or `to_raw()` / `from_raw()` built-in conversions.
3. Mixed regular + bitfield fields in one `#[packed]` struct (e.g., PCIe config headers) become a recurring pain point.

## Invariant Compliance

| Invariant | Affected? | Notes |
| --- | --- | --- |
| I-01 | No | Strictly frontend/IR-gen; no reverse pipeline dependency. |
| I-02 | No | Lowers to ordinary platform-independent integer shifts, masks, and loads/stores. |
| I-03 | No | Bit offsets and widths are resolved once during struct layout registration. |
| I-04 | No | External `tatum` / `tatum-link` toolchain unchanged. |
| I-05 | No | Dual-frontend contract is explicitly specified and verified. |
| I-08 | No | LSB-first declaration-order packing with zero implicit padding is deterministic. |
| I-06～I-12 | No | Zero new dependencies; no OS coupling; `String` layout unchanged. |

## Related References

- `docs/plan/compiler-maturity-plan.md` (`CM-14`)
- `docs/adr/0049-packed-align-and-default-layout.md` (`#[packed]` and `#[align(N)]`)
- `docs/adr/0075-restricted-comptime-and-static-assert.md` (`eval_const_int` and `static_assert`)
- `src/ast.h`, `src/parser.c`, `src/ir/irgen.c` (C11 frontend)
- `compiler/src/ast.mtm`, `compiler/src/parser.mtm`, `compiler/src/codegen_types.mtm`, `compiler/src/codegen_x64.mtm` (L2 frontend)
