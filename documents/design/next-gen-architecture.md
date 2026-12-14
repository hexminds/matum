---
title: Next-Gen Matum Architecture Blueprint (OS / BIOS / UEFI Systems Language)
doc_id: NEXT_GEN_ARCH
version: 0.2
status: Draft
owner: funnyddq
last_reviewed: 2026-12-15
source_of_truth: false
---

# Next-Gen Matum Architecture Blueprint

> [!NOTE]
> **Document Status (`Draft`)**: This document records the interactive architecture and language-design decisions made on 2026-12-15 for evolving Matum into a modern, legacy-free C-like systems language targeting **Operating Systems, BIOS (16-bit/32-bit), and UEFI** development. It is a design blueprint and does **not** override the current implemented compiler baseline described in [01-charter.md](../01-charter.md) or [ADR-0016](../adr/0016-four-layer-package-architecture.md) until formally promoted by subsequent ADRs.

---

## 1. Design Goals & Target Domain

Matum's target domain is **bare-metal and low-level systems programming** (OS kernels, 16-bit BIOS bootloaders, UEFI applications, hypervisors, and firmware) with zero C historical baggage:

- **Maximum Efficiency**: Zero hidden runtime allocations, predictable memory layout, and zero-cost abstractions via monomorphized generics and cross-module inlining.
- **Portable & Explicit ABI**: Deterministic fixed-width types, explicit calling conventions (`efiapi`, `sysv64`, `win64`, `cdecl16`), explicit struct layouts, and native linker script interoperability.
- **Modern Compiler Architecture**: Clean separation between HIR semantic analysis, Block-Argument SSA middle-end optimization, and target-specific code generation.

---

## 2. Executive Summary of Architectural Decisions (For Architects)

The following six foundational decisions form a cohesive, orthogonal architecture:

| Dimension | Adopted Decision | Rejected Alternative & Rationale |
| --- | --- | --- |
| **1. Compilation Unit vs. Namespace** | **Manifest-aggregated Modules + Logical `namespace`** (`matum.toml` defines `[[module]]`; source files declare only `namespace`) | *Source-level `module` headers*: Avoids boilerplate duplication in every `.mtm` file and lets multi-target builds (e.g., x86_64 vs. RISC-V) compose files cleanly without editing source headers. |
| **2. Compilation Output & Linking** | **Separate Compilation Units producing `.o` / `.obj` + External/Custom Linkers** (`lld`, `ld`, `link`, `tatum-link`) | *Single whole-program AST merge*: Enables true incremental builds, mixed assembly/C linking, and full compatibility with custom `linker.ld` scripts essential for BIOS/OS images. |
| **3. Struct Memory Layout** | **Reorderable by Default (`#[layout(auto)]`) + Explicit `#[layout(C)]` / `#[layout(packed)]`** | *C-order by default*: Eliminates accidental padding bloat (often 30%–40% in kernel structs) while forcing developers to explicitly mark hardware/ABI boundaries. |
| **4. Middle-End IR** | **Block-Argument SSA IR** (Cranelift / MLIR style) | *Mutable-slot TAC*: Eliminates `phi`-node complexity, simplifies constant propagation, DCE, and inlining, and feeds directly into modern register allocators (Linear Scan / Graph Coloring). |
| **5. Polymorphism** | **No Function Overloading; Future Monomorphized Generics** | *C++-style overloading*: Prevents silent integer-width misselection on MMIO/port I/O literals, keeps function pointers unambiguous, and simplifies Name Mangling. |
| **6. Cross-Module Inlining** | **`.mtmi` Interface Files carry `#[inline]` & Generic SSA Bodies** | *Linker-only LTO*: Guarantees zero-overhead cross-module inlining (`in_u8`, `out_u8`, spinlocks) with any standard `.o`/`.obj` linker without requiring LTO plugin coupling. |

### Architecture Overview

```mermaid
flowchart TB
    subgraph Pkg["1. Distribution & Build Unit (Package — matum.toml / matum.lock)"]
        Toml["matum.toml: Package ID (owner.name), Target Matrix,<br/>[[module]] source aggregation & dependency DAG"]
        Core["Built-in core library (no-alloc, freestanding, atomics, MMIO, bitops)"]
    end

    subgraph Unit["2. Compilation Unit (Module — Parallel & Incremental)"]
        Src["Multiple .mtm source files<br/>(declare logical namespace, use, #[inline], #[layout(...)])"]
        FE["Frontend -> HIR (type/visibility checking, layout resolution, monomorphization)"]
        SSA["Middle-end: Block-Argument SSA IR (inlining, DCE, constant folding)"]
        BE["Backend: Register allocation + target instruction selection"]
        Src --> FE --> SSA --> BE
    end

    subgraph Out["3. Dual Artifacts per Module (Deterministic)"]
        MTMI["<module>.mtmi Interface File<br/>• public/package signatures & frozen struct layouts<br/>• #[inline] & generic SSA templates"]
        OBJ["<module>.o / .obj Object File<br/>• Mangled internal global symbols (_M...)<br/>• Unmangled extern / #[export_name] symbols<br/>• Explicit sections (#[section('.text.boot')])"]
    end

    subgraph Link["4. Low-Level Linking (lld / ld / link / tatum-link)"]
        ASM["Hand-written .s / .asm + linker.ld scripts"]
        IMG["Final Image: 16-bit BIOS ROM / UEFI .efi / OS Kernel ELF"]
        OBJ --> IMG
        ASM --> IMG
    end

    Toml --> Unit
    Core -. "freestanding dep" .-> Unit
    BE --> MTMI
    BE --> OBJ
    MTMI -. "incremental import" .-> FE
```

---

## 3. Language & Compiler Specifications (For Developers)

### 3.1 Physical Modules vs. Logical Namespaces

- **Physical Grouping (`matum.toml`)**:
  A `Module` is the unit of compilation, incremental caching, and `.o`/`.obj` emission. `matum.toml` maps source files and target triples to `[[module]]` entries. When compiling standalone files without a manifest, each `.mtm` file defaults to an independent compilation unit.
  ```toml
  [package]
  name = "kernel"
  id = "hexminds.kernel"
  version = "0.1.0"

  [[module]]
  name = "mm"
  sources = ["src/mm/*.mtm"]

  [[module]]
  name = "arch_x86_64"
  target = "x86_64-unknown-none"
  sources = ["src/arch/x86_64/*.mtm"]
  ```

- **Logical Hierarchy (`namespace` & `use`)**:
  Source files declare only logical namespaces. Multiple modules (e.g., `arch_x86_64` and `arch_riscv64`) may contribute to the same logical namespace (e.g., `kernel::arch::mmu`).
  ```rust
  namespace kernel::arch::mmu;

  use core::mem::size_of;
  use kernel::hal::port::out_u8;
  ```
  - `::` is strictly reserved for static paths (namespaces, enum variants, associated items).
  - `.` is strictly reserved for runtime value/pointer field and method access.

### 3.2 Three-Tier Visibility

| Visibility | Scope | Emitted in `.mtmi`? | Object Linkage |
| --- | --- | --- | --- |
| *(default)* `private` | Current `[[module]]` only (shared across all `.mtm` files in the same module) | No | Internal/local symbol (eligible for aggressive inlining & DCE) |
| `package` | Any `[[module]]` within the same Package | Package-internal section only | Global symbol (mangled with Package ID) |
| `public` | External Packages & downstream consumers | Yes | Global symbol (mangled with Package ID) |

### 3.3 Name Mangling & Explicit ABI Boundaries

- **Internal Symbols (No Overloading)**:
  Because function overloading is disallowed, internal symbol mangling does not encode parameter type lists (except for monomorphized generic instantiations). Symbols use length-prefixed ASCII encoding compatible with COFF and ELF assemblers/linkers:
  ```text
  _M<len><pkg_id>_<len><ns_part_1>_..._<len><symbol_name>[$<generic_args>]
  ```
  Two external packages defining `namespace common { public fn init() }` will never collide at link time.

- **External ABI, Hardware & Linker Script Exports**:
  Any symbol crossing into BIOS, UEFI, C, assembly, or `linker.ld` must opt out of mangling and specify its exact layout/calling convention:
  ```rust
  #[layout(C)]
  public struct MultibootHeader {
      magic: u32,
      flags: u32,
      checksum: u32,
  }

  #[layout(packed)]
  public struct IdtEntry {
      offset_low: u16,
      selector: u16,
      ist: u8,
      type_attr: u8,
      offset_mid: u16,
      offset_high: u32,
      reserved: u32,
  }

  #[export_name("efi_main")]
  #[section(".text.efi")]
  public extern "efiapi" fn uefi_entry(img: usize, st: *EfiSystemTable) -> usize {
      ...
  }

  #[naked]
  #[export_name("isr_timer")]
  public fn timer_stub() { ... }
  ```
  Supported calling conventions explicitly decouple target ABI from host OS (e.g., `extern "efiapi"` always emits MS x64 ABI even when cross-compiling from Linux).

### 3.4 Compiler Pipeline Responsibilities

1. **Frontend (`Lexer -> Parser -> HIR`)**:
   - Resolves `namespace` trees, `use` aliases, and three-tier visibility against imported `.mtmi` interfaces.
   - Computes and freezes struct sizes/offsets (`#[layout(auto)]` sorts fields by alignment descending; `#[layout(C)]` preserves declaration order; `#[layout(packed)]` sets alignment to `1`).
   - Performs monomorphization of generic functions/types before SSA lowering.
2. **Middle-End (`Block-Argument SSA`)**:
   - Constructs SSA using block parameters at control-flow join points (avoiding traditional `phi` nodes).
   - Performs cross-module inlining using SSA bodies embedded in `.mtmi` for `#[inline]` functions, followed by constant folding and dead-code elimination.
3. **Backend (`Machine IR -> .o / .obj + .mtmi`)**:
   - Performs register allocation (Linear Scan / Graph Coloring) and instruction selection.
   - Emits deterministic `.o` / `.obj` object files and deterministic `.mtmi` interface files.

### 3.5 Memory Model, Pointers, References & Safety Boundaries

Guided by **"Efficiency First + Pragmatic Static Analysis + Zero-Cost Infrastructure"** (without a heavy full-program Rust-style borrow checker):

- **Four-Way Type Stratification** (explicit type keywords, zero C declarator ambiguity):
  - `ref(T)` / `mut_ref(T)`: Shared read-only / exclusive mutable reference. Guaranteed non-null, aligned, and non-arithmetic. `mut_ref(T)` provides an explicit **no-alias** guarantee to the SSA optimizer for register caching and vectorization.
  - `?ref(T)` / `?pointer(T)`: Nullable wrappers using zero-cost `0`-value niche encoding; must be checked/unwrapped before access.
  - `slice(T)` / `mut_slice(T)`: Contiguous fat-pointer view `{ptr, len}` with bounds checking (eliminable via SSA range analysis).
  - `pointer(T)`: Raw address for page tables, physical hardware addresses, and `extern` FFI; permits integer casting and pointer arithmetic.
- **Ergonomic Postfix Operations** (eliminating nested `dereference(...)` calls):
  - Field access auto-dereferences (`hdr.magic`).
  - Subscript offset on pointers and slices (`vga[idx] = 0x0F41;`).
  - Postfix dereference `.*` (`p.* = p.* + 1;`, chained as `pp.*.*`), never conflicting with multiplication `*`.
- **Explicit `unsafe` Boundary**:
  Required strictly for four operations: (1) dereferencing or doing arithmetic on `pointer(T)`, (2) casting integers to `pointer(T)`, (3) calling `extern` FFI functions, and (4) `asm { ... }` / `mmio_read` / `mmio_write` hardware primitives.
- **Deterministic Cleanup & Hardware Primitives**:
  - `defer` executes cleanup in LIFO order on scope exit without C++ exception tables.
  - Explicit `Allocator` interfaces encourage Arena/Pool/Bump allocation in kernels.
  - `mmio_read` / `mmio_write` lower to non-reorderable, non-eliminable volatile SSA instructions.
- **Static Analysis & External Tooling Hooks**:
  - Lightweight HIR/SSA passes check definite assignment, prevent returning local stack references (local escape check), and flag obvious use-after-free / double-free paths.
  - Host test builds support runtime sanitizer instrumentation (bounds, null, alignment, integer overflow) and emit standard DWARF/PDB debug info plus optional SARIF static-analysis reports.

---

## 4. Verification & Test Contract (For Testers / QA)

To validate implementations against this blueprint, test suites must cover the following five verification axes:

| Area | Positive Test Cases | Negative / Compile-Error Cases |
| --- | --- | --- |
| **Module Aggregation & Visibility** | • Multi-file `[[module]]` shares `private` symbols.<br>• `package` symbols accessible across modules in the same Package.<br>• Multi-arch modules contribute to the same `namespace`. | • Duplicate file inclusion across two `[[module]]` entries fails.<br>• Accessing `private` or `package` symbols from an external Package fails.<br>• Cyclic dependencies between modules fail at compile time. |
| **Namespace & Separators** | • `::` resolves namespaces/variants; `.` accesses struct fields.<br>• `use` aliasing disambiguates colliding symbols. | • Using `.` for static namespace qualification fails.<br>• Unqualified collision across two imported namespaces fails. |
| **Layout & ABI Portability** | • `#[layout(auto)]` minimizes padding compared to declaration order.<br>• `#[layout(C)]` and `#[layout(packed)]` match C `sizeof`/`offsetof`.<br>• `extern "efiapi"` uses Win64 registers (`rcx/rdx/r8/r9`) regardless of host OS. | • Passing non-`#[layout(C)]` struct across `extern` boundary produces a diagnostic.<br>• Duplicate `#[export_name]` across linked modules fails cleanly. |
| **Incremental `.mtmi` & Inlining** | • Modifying a `private` or non-`#[inline]` `public` body preserves `.mtmi` byte-for-byte.<br>• `#[inline]` cross-module call emits zero `call`/`ret` instructions. | • Corrupted/version-mismatched `.mtmi` triggers clean re-compilation or error diagnostic. |
| **No-Overloading & SSA** | • Explicit width functions (`out_u8`, `out_u16`) emit exact instruction widths.<br>• Complex control-flow merges produce valid SSA and optimal branchless/register code. | • Defining two functions with the same name in the same `namespace` produces a redefinition error. |
| **Memory, Pointers & Safety** | • `ref`/`mut_ref` auto-deref `.`, slice `[]`, and postfix `.*` compile to zero-overhead instructions.<br>• `?ref`/`?pointer` unwrap safely.<br>• `mmio_write` preserves repeated hardware writes under SSA optimization. | • Returning a local stack `ref`/`slice` fails local escape analysis.<br>• Dereferencing `pointer(T)`, casting `usize` to `pointer(T)`, or `asm { ... }` outside `unsafe` fails.<br>• Accessing `?ref` without null check fails. |

---

## 5. Additional Role Perspectives (Build/Toolchain & Security Audit)

- **For Build & Toolchain Engineers**:
  - Multi-target compilation is driven by `matum.toml` target triples (`i386-pc-none16`, `x86_64-unknown-uefi`, `x86_64-unknown-none`) emitting standard `.o`/`.obj` artifacts compatible with `lld`, GNU `ld`, MSVC `link.exe`, and `tatum-link`.
  - Dependencies are pinned by `matum.lock` (SHA-256 source-tree digests) and cached under `.matum/deps/` for deterministic offline builds.
- **For Security Auditors & Firmware Integrators**:
  - Auditing memory safety and hardware side effects is localized to `unsafe { ... }` blocks, `#[layout(C/packed)]` FFI boundaries, and `#[naked]` / `asm { ... }` stubs.
  - Built-in `core` guarantees zero hidden heap allocations and zero OS dependencies, ensuring predictable execution in BIOS, UEFI, and kernel interrupt contexts.
