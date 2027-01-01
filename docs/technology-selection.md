---
title: Matum Technology Selection
doc_id: TECH
version: 0.23
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Technology Selection

This document records **selection decisions**: what we use, why, and what we explicitly exclude. Detailed rationale lives in the linked ADRs; this file summarizes decisions, trade-offs, and boundaries.

> **Authoring principle (four elements per key decision)**:
> Every major technology selection covers: (1) **Background & problem**, (2) **Alternatives comparison**, (3) **Decision & rationale**, and (4) **Complete positive/negative code examples** (never a bare table cell or hand-wave).

## 1. Selection Principles

1. **Zero third-party dependencies in the compiler**: only the C11 standard library and target OS APIs (Win32 / POSIX).
2. **Reuse toolchains over reinventing them**: assembly and linking are delegated to external tools (primary: sibling `tatum` / `tatum-link`; Windows also supports `ml64`/`link`; `8086-rom` uses `nasm`/`bochs`). The compiler emits assembly text only.
3. **The build system does one job**: CMake compiles `src/**/*.c` into `matumc[.exe]` — no codegen or test orchestration inside CMake.
4. **No test/gate ecosystem bloat**: all build, test, bootstrap, and documentation gates use pure Python 3 stdlib scripts (`tools/build.py`, `tools/test.py`, `tools/bootstrap.py`, `tools/verify.py`; PowerShell removed in `TC-0182`).
5. **Every new dependency is an L2 change**: requires an `Accepted` ADR before entering §5.

## 2. Evaluation Matrix (Key Items)

| Decision | Adopted | Alternatives | Why Rejected |
| --- | --- | --- | --- |
| Host implementation language | C11 | C++17 / Rust / Go / bootstrap-first | C++/Rust add runtime/build complexity; Go requires GC; bootstrap-first creates a chicken-and-egg problem |
| Build system | CMake ≥ 3.21 | Hand-written MSBuild / Makefile / raw `cl` scripts | Makefile needs extra shells on Windows; raw scripts lack Debug/Release & dep tracking |
| Code emission target | External assembler + linker | Built-in assembler / ELF/PE writer | Built-in couples compiler correctness to binary format correctness (`ADR-0006`) |
| Target architectures | x86-64 (hosted + freestanding) and 16-bit 8086 real mode (ROM) | 32-bit x86 / ARM64 | x86-64 covers desktop/server/bare-metal; 8086-rom approved by `ADR-0014`/`0015`; ARM64 lacks backend/test host |
| Assembly dialect | Tatum native syntax across Windows (`win64`), Linux (`elf64`), macOS (`macho64`); Windows also supports MASM | MASM-only / GNU GAS AT&T | Single dialect isn't cross-platform; AT&T diverges too far from existing templates (`ADR-0021`, `ADR-0040`, `ADR-0054`) |
| Intermediate representation | Custom TAC + Block-Argument SSA (`ADR-0029`) | LLVM IR / AST direct emit | LLVM is a massive dependency; AST-only proved hard to maintain (`ADR-0003`); Block-Argument SSA is equivalent to `phi` and cleaner (§8) |
| Bootstrap I/O | L1 via stdin/stdout; L2 multi-module via `std.sys` | File-only / stdin-only | L1 avoids chicken-and-egg (`ADR-0004`); L2 achieves CRT-free cross-platform self-hosting (`ADR-0021`, `ADR-0055`) |
| Test orchestration | Pure Python 3 concurrent runner (`tools/test.py` + `tests/*/test.py` + `meta.json`) + optional JSON/HTML report | CTest / Pester / PowerShell / pytest | `TC-0182` removed PowerShell; CTest lacks compile-run-stdout ergonomics; Pester/pytest add external deps |
| Doc gates | Python stdlib scripts | Node / PowerShell scripts | Node pulls npm; PowerShell has UTF-8/YAML pitfalls (`ADR-0010`) |
| Doc rendering | Markdown source, local HTML generator | Hand-maintained HTML / static-site framework | Hand-maintained HTML drifts; frameworks add deps (`ADR-0011`) |
| Code organization (`ADR-0016`) | Four layers: Package / Module / Namespace / Symbol | Keep `ADR-0005` file-level modules | T-16 ①–⑤ closed; `module` keyword retired (`TC-0254`) |
| Linker (all platforms) | Sibling `tatum-link` (Windows `win64` / Linux `elf64` / macOS `macho64`; Windows also supports `link.exe`) | `link.exe`-only / custom linker | Custom violates `I-04`/`ADR-0006`; `ADR-0021`/`0054` strip CRT dependencies |
| Resource destruction (`ADR-0059`) | **C1 two-tier model**: POD drops at scope exit + `linear` resources explicitly consumed (`defer`/`errdefer`), no implicit `Drop` | Affine + implicit `Drop` / strict linear for all / C2 three-tier hybrid | Implicit `Drop` conflicts with explicit `Allocator`, cannot return `Result`, and needs drop flags; all-linear is unusable for scalars (§7) |
| Memory access & borrowing (`ADR-0060`) | **B1 non-escaping second-class refs + XOR mutability (Polonius-lite) + V1 built-in views + R1 implicit return-borrow binding** | No borrow check (Zig) / `'a` lifetimes (Rust) / unchecked slices / forbid returning refs | No check misses realloc UAF & loses `noalias`; `'a` requires global solver; unchecked slices dangle; forbidding returns hurts ergonomics (§7) |
| Allocation & global state | **A1 explicit `Allocator` + 4-tier pyramid (Arena-1/2) + N1 `NonBlockingAllocator` (N-B) + G1–G3 global isolation + `MaybeUninit(T)`** | Implicit global heap (`new`/`delete`) / runtime `AllocFlags` / safe bare mutable globals | Implicit heap splits stdlib; runtime flags miss IRQ deadlocks at compile time (`ADR-0060`–`0064`) |

## 3. Runtime and Build Dependencies

| Component | Version | Purpose | Effect if Missing |
| --- | --- | --- | --- |
| MSVC (`cl`; optional `ml64`/`link`) | VS 2022+ (tested VS 18, MSVC 14.51/14.52) | Build C11 `matumc.exe` on Windows | Cannot build C11 frontend on Windows |
| Windows SDK | 10.0.26100 tested | `rc`/`mt`, link libs | CMake configure or link fails |
| CMake + Ninja | CMake ≥ 3.21 (tested 4.3.1-msvc1) | Build `matumc[.exe]` (`build/debug\|release/`) | Manual compiler invocation only |
| `tatum` / `tatum-link` (sibling repo) | Auto-detected by `tools/env_config.py` | Default assembler/linker on Win/Linux/macOS & L2 bootstrap | Cannot link default Tatum targets or run L2 bootstrap |
| Python | ≥ 3.10 (Win 3.13 / macOS 3.10.0 tested) | Build, test, bootstrap, and doc gates (`tools/*.py`, PEP 604 `X \| None`) | Python tool entries fail (see [process/build-environment-requirements.md](./process/build-environment-requirements.md) §2) |
| Node.js (optional) | ≥ 18 (tested 22) | Legacy `tests/scripts/gen_html.js` HTML report only | Does not affect builds or tests |

## 4. Dependency Inventory

- **Compiler binary**: zero third-party libraries. Links only `advapi32` (Windows registry API in platform layer) plus default system libs.
- **Tests & gates**: pure Python 3 stdlib (`pathlib`, `re`, `json`, `subprocess`, `argparse`, `concurrent.futures`); optional `gen_html.js` uses Node built-ins.
- **Generated artifacts**: `build/debug|release/matumc[.exe]`, `bootstrap/l2_stage{1,2,3}[.exe]`, `tests/test_reports/{results.json,report.html}`, `docs/site/**`.
- **External CLI tools (not bundled)**:
  - `nasm` (`-f bin` for `--target=8086-rom`) and `bochs` (ROM/OS execution evidence), overridden via `MATUM_NASM` / `MATUM_BOCHS`.
  - `tatum` and `tatum-link` for Win64, Linux ELF64, and macOS Mach-O (`ADR-0021`, `ADR-0040`, `ADR-0054`). `tests/freestanding/test_linux.py` also uses GCC for C/SysV interop checks.
  - `git` (for `--fetch` with `git:` deps over `https://` only, `ADR-0020`), overridden via `MATUM_GIT`. Invoked with `-c core.hooksPath= -c core.autocrlf=false -c advice.detachedHead=false`.

## 5. Explicitly Excluded (Requires ADR to Add)

| Excluded | Reason |
| --- | --- |
| LLVM / libclang / C++ IR frameworks | Huge dependency; conflicts with self-hosting |
| Assembler/linker libs (Keystone, LIEF, Capstone) | Violates `I-04` |
| Unit-test frameworks (Pester, pytest, GTest, Catch2) | Existing runner covers compile-run-assert cleanly |
| C/C++ package managers (vcpkg, Conan) | Zero third-party deps (distinct from Matum language-level `Package` in `ADR-0016`) |
| Static analyzers (clang-tidy, PVS) as hard gates | High noise; revisit later if needed |
| Docs frameworks (MkDocs, Docusaurus) | `tools/gen_docs_site.py` suffices with zero deps |

*Graduated from exclusion list (2026-12-30)*: GitHub Actions CI (`.github/workflows/ci.yml`: `docs-and-governance`, `build-windows`, `build-linux`, `build-macos`) and `clang-format` (`tools/format.py` + `.clang-format`).

## 6. Change Rules

Adding/replacing dependencies, major upgrades, or adopting anything from §5 is an **L2 change**: requires an `Accepted` ADR plus syncing §3–§5, `operations.md`, and `plan/risks.md`.

## 7. Memory Management & Access Model Decisions (`ADR-0058`–`ADR-0064`)

Full evolutionary plan and feasibility review live in [plan/memory-model-plan.md](./plan/memory-model-plan.md).

### 7.1 Destruction: C1 (`POD` + `linear` + `defer`/`errdefer`)
- **Background**: OS/UEFI code needs explicit allocator parameters (`v.deinit(alloc)`) and fallible cleanup (`Result`).
- **Alternatives**: (A) affine + implicit `Drop`; (B) linear-only for all types; (C1) **POD drops freely + `linear` explicit consume**; (C2) POD + implicit `Drop` + `linear`.
- **Decision**: **C1 (`ADR-0059`)** — zero drop flags, no unwinding, compatible with explicit `Allocator` and `defer`/`errdefer`.

### 7.2 Borrowing & Access: XOR Mutability + B1 + V1 + R1 + Polonius-lite
- **Decision (`ADR-0060`)**: exclusive mutable borrows (`mut ref(T)`), non-escaping second-class refs (B1, no `'a`), built-in non-escaping views (`Slice(T)`/`Str`, V1), implicit return-borrow binding (R1), and function-local Polonius-lite CFG/loan dataflow (supports sequential reuse, check-then-mutate, and conditional return-borrow).

### 7.3 Globals, `MaybeUninit`, Atomics, Bounds Checks & SSA `noalias`
- **G1–G3 (`ADR-0060`)**: `const` globals readable safely; bare mutable globals require `unsafe`; shared safe mutation uses `Atomic*`/`SpinLock`/`IrqCell`/`OnceInit`.
- **M4a (`ADR-0061`)**: `core::MaybeUninit(T)` and Policy A banning safe `address(uninit)`.
- **M4c-1 (`ADR-0063`)**: explicit five-tier `Ordering::{Relaxed, Acquire, Release, AcqRel, SeqCst}` on atomic builtins.
- **M4c-2 (`ADR-0063`)**: default runtime bounds check on safe array/slice indexing + `unsafe { s.get_unchecked(i) }`.
- **M4d (`ADR-0064`)**: `NA-A` SSA `noalias` tagging with `volatile`/`atomic`/`asm` barrier protection; `BC-A` `IR_BOUNDS_CHECK` with three conservative elimination rules; four deterministic counters in `--ssa-stats`.

### 7.4 Allocation: A1 + 4-Tier Pyramid + Arena-1/2 + N1 (`ADR-0062`)
- Explicit `Allocator` only; legacy `new`/`delete` rejected as compile errors (**D-A**).
- Four tiers: L0 stack/static, L1 `Arena` (Arena-1 slice borrow & Arena-2 index pool), L2 `Pool`/`Slab`, L3 page/heap backing.
- **N-B**: `trait NonBlockingAllocator: Allocator { }` + explicit zero-cost `impl NonBlockingAllocator for Arena;` marker declarations.

## 8. IR Representation Decision (`ADR-0029`)

Compared AST-direct, stack-slot TAC, classic `phi`-node SSA, and **Block-Argument SSA**.
- **Decision**: Block-Argument SSA (`ADR-0029`) — formally equivalent to `phi` SSA, eliminates awkward predecessor-list maintenance during control-flow edits, simplifies lowering to parallel copies + jumps, and matches modern compilers (Swift SIL, Cranelift, MLIR).

## 9. Other Key Language & Architecture Decisions

### 9.1 `#[cfg]` Conditional Compilation (`ADR-0056`)
Closed predicate set evaluated statically at parse time on top-level declarations and imports; stripped branches never load imported files.

### 9.2 `panic` & `#[panic_handler]` (`ADR-0051`)
Hosted default prints message and exits `101`; freestanding requires an `unsafe #[panic_handler]` function ending in trap (`ud2`); rejected on `8086-rom`.

### 9.3 ABI Boundaries & Section Control (`ADR-0053`)
Orthogonal split between assembler dialect and calling convention: `#[section(".text.boot")]`, `#[export_name("_start")]`, and `extern "C"|"win64"|"sysv64"|"efiapi"`.

### 9.4 Interned `TypeId` & `TypeTable` (`ADR-0057`)
Replaces 32-bit `VarType` bitmask and side-channel `struct_name` in C11, removing the 256 function-signature cap.

### 9.5 `std.sys` & UTF-8 Contract (`ADR-0055`)
Platform-neutral OS primitives backed by raw syscalls (`__syscall6`) on POSIX and `*W` UTF-16LE adapters on Windows; strict UTF-8 at all public boundaries.

### 9.6 `unsafe` Isolation (`ADR-0032`)
Explicit `unsafe { ... }` blocks and `unsafe function` declarations isolate raw pointer deref, int-to-ptr casts, FFI, bare mutable globals, and inline assembly.

### 9.7 `never` Type (`ADR-0067` / `TC-0285`)
Distinct bottom type for diverging functions (`panic`, `halt`, infinite loops), distinct from `void` and unit `()`, coercing cleanly in `match` arms and early returns.

### 9.8 Native Untagged `union` (`ADR-0068` / `TC-0286`)
- **Q1=A**: writing `union` fields is allowed in safe code; reading requires `unsafe` (except type-safety checks on non-POD).
- **Q2=B**: forbids `String`, `linear`, `never`, and `ref` fields (and generic instantiations carrying them).
- **Q3=B**: supports generic `type PoolSlot(T) = union { ... }` from S1.

### 9.9 `Range(T)` & `RangeInclusive(T)` (`ADR-0069` / `TC-0287`)
Half-open (`a..b`) and inclusive (`a..=b`) range structs with integer bounds, supporting `for` iteration and explicit bounds without hidden allocations.

### 9.10 Zero-Heap `dynamic(Trait)` (`CM-15` / `ADR-0077`)
Fat pointer `{ data_ptr, vtable_ptr }` with deterministic static vtables and value-receiver thunks — zero heap allocation, no RTTI, no class inheritance.

```matum
trait Reader {
    function read_byte(self: ref(Self)): i32;
}

function next_byte(r: dynamic(Reader)): i32 {
    return r.read_byte();
}
```

### 9.11 Contextual Integer Literal Typing & Nominal `CStr` / `c"..."` (`CM-21` / `ADR-0079`)
Unsuffixed integer literals infer width/signedness from expected context (ambiguous contexts fail loudly with no silent default); nominal `CStr` and `c"..."` literals provide explicit NUL-terminated C ABI interop distinct from `{ptr, len}` `String`/`str`.
