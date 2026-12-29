---
title: Next-Gen Matum Architecture Blueprint (OS / BIOS / UEFI Systems Language)
doc_id: NEXT_GEN_ARCH
version: 0.6
status: Draft
owner: funnyddq
last_reviewed: 2026-12-30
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
        BE["Backend: Register allocation + tatum assembly emission -> tatum (.o / .obj)"]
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
  Source files declare only logical namespaces (the legacy source-level `module` keyword is retired in a single hard cut; physical modules live strictly in `matum.toml` `[[module]]`). Multiple modules (e.g., `arch_x86_64` and `arch_riscv64`) may contribute to the same logical namespace (e.g., `kernel::arch::mmu`), and a single `[[module]]` may contain source files declaring different logical namespaces (relaxed mode: namespace ownership is tracked per symbol).
  ```rust
  namespace kernel::arch::mmu;

  use core::mem::size_of;
  use kernel::hal::port::out_u8;
  ```
  - `duplicate module name` checks apply only to `[[module]].name` in `matum.toml`, never to `namespace` declarations.
  - Non-manifest single-file/`import` mode remains supported (including bootstrap stdin/stdout) and derives physical mangle prefixes from the existing filename/index rule.
  - In `--target=x64-freestanding`, `std` layer rejection checks `[[module]].layer = "std"` (when a manifest is present) and `namespace std` / `namespace std::*`.
  - `use <ns> [as <alias>];` resolves to the merged view of accessible symbols across all reachable contributing modules (respecting `[[module]].deps` in manifest mode), never a last-writer-wins overwrite. Colliding visible exports across modules report an explicit `ambiguous symbol` error.
  - `::` is strictly reserved for static paths (namespaces, enum variants, associated items).
  - `.` is strictly reserved for runtime value/pointer field and method access.
  - **Design rationale & trade-offs**: Matum adopts the decoupled C#/C++20 model over Rust/Go's fused module-tree model so multi-arch units (e.g., `arch_x86_64` and `arch_riscv64`) can naturally contribute to the same logical namespace. Relaxed mode (`ModuleSymbol.ns_name`) keeps `matum.toml` compact (`core`/`alloc`/`std` = 3 modules instead of ~10, `compiler/` = 1–3 instead of 12). Source-level `module` is retired in one hard cut to eliminate overlapping syntax; zero-manifest single-file/bootstrap compilation remains intact.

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
  Two external packages defining `namespace common { public function init() }` will never collide at link time.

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
  public extern "efiapi" function uefi_entry(img: usize, st: *EfiSystemTable) -> usize {
      ...
  }

  #[naked]
  #[export_name("isr_timer")]
  public function timer_stub() { ... }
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
3. **Backend (`Machine IR -> tatum asm -> .o / .obj + .mtmi`)**:
   - Performs register allocation (Linear Scan / Graph Coloring) and instruction selection.
   - Emits deterministic `tatum`-syntax assembly (seamlessly supporting `#[naked]` and structured `asm { ... }` stubs without duplicating x86/x64 instruction encoders), assembled by `tatum` into deterministic `.o` / `.obj` object files alongside deterministic `.mtmi` interface files, and linked by `tatum-link` (or `lld` / `ld` / `link`).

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

### 3.6 Error Handling Model

Designed for environments where C++ exception stack unwinding (`.eh_frame` / RTTI tables) is unavailable or unacceptable:

- **Recoverable Errors (`Result(T, E)` + `?` + `#[must_use]`)**:
  - Standard built-in generic tagged union: `enum Result(T, E) { Ok(T), Err(E) }`, implicitly marked `#[must_use]` so errors cannot be silently discarded (must be matched, propagated, or explicitly ignored via `let _ = ...;`).
  - The postfix `?` operator works on `Result(T, E)` and nullable `?T`: on `Err`/`null`, it executes all active `defer` blocks in LIFO order and returns early. In Block-Argument SSA, `?` lowers directly to a simple conditional branch with zero hidden unwinding metadata.
  - Cross-domain error mapping is explicit (e.g., `.map_err(...)`), keeping every error conversion visible in source and avoiding cross-`.o` global error-ID conflicts.
  - **Zero-Cost Niche Optimization**: Under `#[layout(auto)]`, `Result(ref(T), SmallErr)` folds the tag into invalid bit patterns (such as the `0` address of non-null `ref(T)`), fitting into a single 8-byte register return.
  - **FFI / UEFI Boundary**: `extern "C"` / `extern "efiapi"` functions returning raw status codes (`EfiStatus`, `i32`) support `#[must_use]` and convert into `Result` at the Matum wrapper boundary.
- **Unrecoverable Errors (`panic` without Unwinding)**:
  - No stack unwinding. `panic(msg: slice(u8)) -> !` invokes the single globally registered `#[panic_handler]` provided by the binary (e.g., disabling interrupts, logging to serial/UEFI `ConOut`, and executing `cli; hlt` or `Exit`). Test builds (`#[cfg(test)]`) may plug in a test-runner trap handler.

### 3.7 Hardware Primitives, Interrupts & Concurrency

- **Function Attributes & Explicit ABIs**:
  - `#[naked]`: Suppresses compiler-generated prologue/epilogue and stack-frame setup; body contains only raw assembly (used for `_start`, context switches, and real-mode trampolines).
  - `#[interrupt]`: Marks an Interrupt Service Routine (ISR), saving/restoring clobbered volatile registers, passing the hardware `InterruptFrame` as the first parameter, and returning via `iret` (8086) / `iretq` (x64).
  - Explicit ABIs: `extern "C"`, `extern "efiapi"` (always MS x64 ABI for UEFI regardless of host), `extern "sysv64"`, and `extern "win64"`.
- **Three-Tier Assembly Architecture**:
  1. **`core::arch` Intrinsics (~95% of hardware ops)**: `pause()`, `hlt()`, `cli()`, `sti()`, `rdtsc()`, `inb`/`outb`, `rdmsr`/`wrmsr` lower directly to SSA intrinsics with full optimizer awareness.
  2. **`#[naked]` Pure Assembly**: Unconstrained raw Intel-syntax assembly blocks (`tatum`-compatible) for boot/switch stubs.
  3. **Structured `asm { ... }` in Normal Functions (`unsafe`-only)**: Uses explicit named operand constraints (`in`, `out`, `inout`, `lateout`, `clobber`, `options(nomem, nostack, pure)`) instead of cryptic GCC `%0`/`"=r"` syntax, allowing register allocation and DCE around inline instructions like `cpuid` or `vmcall`.
- **No C `volatile` Qualifier — Strict MMIO vs. Atomics Separation**:
  - C-style `volatile` type qualifiers are **removed** to prevent misuse as synchronization.
  - **Hardware / MMIO**: Explicit `mmio_read(ptr)` / `mmio_write(ptr, val)` guarantees no coalescing, elimination, or reordering across MMIO operations without cross-core bus locks.
  - **Concurrency / SMP / IRQ Sharing**: Explicit `Atomic(T)` types with memory orderings (`Ordering::Relaxed`, `Acquire`, `Release`, `AcqRel`, `SeqCst`) and `compiler_fence(...)`.

### 3.8 Compile-Time Evaluation & Conditional Compilation

- **Restricted Pure `comptime` / `comptime function` + Static Assertions**:
  - `comptime` defines compile-time constants; `comptime function` marks pure functions evaluable both at compile time (for GDT/IDT descriptors, page tables, CRC tables) and at runtime.
  - Built-in compile-time introspection and checks: `static_assert(cond)`, `size_of(T)`, `align_of(T)`, and `offset_of(Struct, field)`.
  - `.mtmi` interface files preserve `comptime` values and `comptime function` signatures cleanly across independent compilation units without requiring Zig's dynamic (type-returning) `comptime`.
- **No C Text Preprocessor (`#define` / `#ifdef` / `#include`)**:
  - Text-based preprocessing is **removed**. Constants and inline functions (`#[inline] function`) replace `#define` macros.
  - Conditional compilation uses AST-level attributes (`#[cfg(target_arch = "x86_64")]`, `#[cfg(target_env = "uefi")]`, `#[cfg(test)]`) attached only to complete syntax nodes, plus `if cfg!(...)` expressions whose inactive branches are statically pruned before codegen.
  - No macro system is included in the initial language version, keeping parsing, IDE tooling, and `.mtmi` generation simple and deterministic.

### 3.9 Standard Library Stratification & Self-Hosting Runtime

To serve both bare-metal firmware/OS kernels and hosted tools (including the self-hosting `matumc` compiler itself) cleanly:

- **Three-Tier Standard Library (`core` -> `alloc` -> `std`)**:
  - **`core` (Freestanding)**: Zero heap allocation, zero OS dependencies. Provides primitives, `Result`, `slice`, `Atomic(T)`, `mmio_read`/`mmio_write`, `core::arch` intrinsics, and the `Allocator` interface. Available to all targets (BIOS, UEFI, OS kernels, and hosted binaries).
  - **`alloc` (Explicit-Allocator Containers)**: Depends only on `core` with **no hidden global `malloc`**. All containers (`Vec(T, A)`, `StringBuf(A)`, `HashMap(K, V, A)`) take an explicit `Allocator` (e.g., Arena, Slab, or Page allocator). Shared between OS kernels and the self-hosting compiler.
  - **`std` (Hosted OS Layer)**: For Windows/Linux user-space binaries (`matumc` compiler, CLI tools). Wraps `kernel32.dll` / POSIX syscalls directly (zero CRT) to provide `SystemAllocator`, `std::fs`, `std::io`, `std::env`, and `std::process` (for invoking `tatum` and `tatum-link`).
- **Build Target Kind (`freestanding` vs. `bin` in `matum.toml`)**:
  - `kind = "freestanding"` (BIOS, UEFI, OS kernels): The compiler injects no startup stub and no default panic handler; the target defines its own entry (`#[export_name("efi_main")]` / `#[naked] _start`) and `#[panic_handler]`.
  - `kind = "bin"` (Hosted CLI / Self-hosting compiler): `std` injects a minimal CRT-free entrypoint stub (`matum_start`) and default console `#[panic_handler]`, converting OS arguments into `public function main(args: slice(slice(u8))) -> i32`.

---

## 4. Verification & Test Contract (For Testers / QA)

To validate implementations against this blueprint, test suites must cover the following verification axes:

| Area | Positive Test Cases | Negative / Compile-Error Cases |
| --- | --- | --- |
| **Module Aggregation & Visibility** | • Multi-file `[[module]]` shares `private` symbols.<br>• `package` symbols accessible across modules in the same Package.<br>• Multi-arch modules contribute to the same `namespace`. | • Duplicate file inclusion across two `[[module]]` entries fails.<br>• Accessing `private` or `package` symbols from an external Package fails.<br>• Cyclic dependencies between modules fail at compile time. |
| **Namespace & Separators** | • `::` resolves namespaces/variants; `.` accesses struct fields.<br>• `use` aliasing disambiguates colliding symbols. | • Using `.` for static namespace qualification fails.<br>• Unqualified collision across two imported namespaces fails. |
| **Layout & ABI Portability** | • `#[layout(auto)]` minimizes padding compared to declaration order.<br>• `#[layout(C)]` and `#[layout(packed)]` match C `sizeof`/`offsetof`.<br>• `extern "efiapi"` uses Win64 registers (`rcx/rdx/r8/r9`) regardless of host OS. | • Passing non-`#[layout(C)]` struct across `extern` boundary produces a diagnostic.<br>• Duplicate `#[export_name]` across linked modules fails cleanly. |
| **Incremental `.mtmi` & Inlining** | • Modifying a `private` or non-`#[inline]` `public` body preserves `.mtmi` byte-for-byte.<br>• `#[inline]` cross-module call emits zero `call`/`ret` instructions. | • Corrupted/version-mismatched `.mtmi` triggers clean re-compilation or error diagnostic. |
| **No-Overloading & SSA** | • Explicit width functions (`out_u8`, `out_u16`) emit exact instruction widths.<br>• Complex control-flow merges produce valid SSA and optimal branchless/register code. | • Defining two functions with the same name in the same `namespace` produces a redefinition error. |
| **Memory, Pointers & Safety** | • `ref`/`mut_ref` auto-deref `.`, slice `[]`, and postfix `.*` compile to zero-overhead instructions.<br>• `?ref`/`?pointer` unwrap safely.<br>• `mmio_write` preserves repeated hardware writes under SSA optimization. | • Returning a local stack `ref`/`slice` fails local escape analysis.<br>• Dereferencing `pointer(T)`, casting `usize` to `pointer(T)`, or `asm { ... }` outside `unsafe` fails.<br>• Accessing `?ref` without null check fails. |
| **Error Handling & `panic`** | • `Result(ref(T), SmallErr)` folds into 8 bytes under `#[layout(auto)]`.<br>• `?` triggers `defer` in LIFO order before returning.<br>• `#[panic_handler]` executes on `panic(...)` without `.eh_frame`. | • Discarding a `Result` or `#[must_use]` FFI return without `let _ =` fails.<br>• Missing or duplicate `#[panic_handler]` in a binary target fails at compile/link time. |
| **Hardware, `asm` & Atomics** | • `#[naked]` emits zero prologue/epilogue; `#[interrupt]` emits `iret`/`iretq`.<br>• Named `asm { ... }` constraints (`inout("eax")`) avoid redundant `mov` instructions.<br>• `Atomic(T)` emits ordered hardware barriers (`lock`/fence). | • Calling `asm { ... }` or `mmio_read` outside `unsafe` fails.<br>• Non-asm statements inside a `#[naked]` function fail.<br>• Using C-style `volatile` keyword fails syntax check. |
| **Compile-time & `#[cfg]`** | • `comptime function` populates static tables at compile time.<br>• `static_assert(size_of(T) == N)` validates ABI layouts.<br>• `#[cfg(...)]` prunes target-specific modules cleanly. | • Side effects or `unsafe` pointer casts inside `comptime function` fail.<br>• Failing `static_assert` aborts compilation with exact layout values.<br>• C `#define` / `#ifdef` directives fail cleanly. |
| **Stdlib Tiers & Self-Hosting** | • `freestanding` targets compile with `core`/`alloc` only and zero CRT symbols.<br>• `bin` targets receive `args: slice(slice(u8))` in `main` and self-host via `tatum` + `tatum-link` with identical `stage1`/`stage2` outputs. | • Importing `std::fs`/`std::process` in a `kind = "freestanding"` target fails.<br>• Calling `alloc` containers without an explicit `Allocator` fails. |

---

## 5. Additional Role Perspectives (Build/Toolchain & Security Audit)

- **For Build & Toolchain Engineers**:
  - Multi-target compilation is driven by `matum.toml` target triples (`i386-pc-none16`, `x86_64-unknown-uefi`, `x86_64-unknown-none`) emitting standard `.o`/`.obj` artifacts compatible with `lld`, GNU `ld`, MSVC `link.exe`, and `tatum-link`.
  - Dependencies are pinned by `matum.lock` (SHA-256 source-tree digests) and cached under `.matum/deps/` for deterministic offline builds.
  - Eliminating the C preprocessor and text macros guarantees every `.mtm` file parses into an unambiguous AST, simplifying incremental caching and `.mtmi` generation.
- **For Security Auditors & Firmware Integrators**:
  - Auditing memory safety and hardware side effects is localized to `unsafe { ... }` blocks, `#[layout(C/packed)]` FFI boundaries, `#[naked]` / `#[interrupt]` / `asm { ... }` stubs, and the single `#[panic_handler]`.
  - Built-in `core` guarantees zero hidden heap allocations, zero stack-unwinding tables, and explicit separation of `mmio_read`/`mmio_write` from `Atomic(T)` synchronization, ensuring predictable execution in BIOS, UEFI, and kernel interrupt contexts.
