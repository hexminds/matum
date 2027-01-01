---
title: Matum High-Level Design
doc_id: HLD
version: 0.25
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# High-Level Design

This document describes **layering, data flow, the process model, and replacement points**. Algorithms and data structures inside individual modules are documented in `low-level-design.md` and the detailed documents it references.

## 1. System Context

```
┌──────────────┐   .mtm source   ┌────────────────┐   .asm/.s    ┌──────────────────────────┐
│  User/Script │ ──────────────▶ │  matumc        │ ───────────▶ │ Platform Assembler/Linker│
│              │                 │ (Host Frontend)│              │                          │
└──────────────┘                 └────────────────┘              └─────────────┬────────────┘
                                         ▲                                     │
                                         │ source (stdin)                      ▼
                                  ┌──────┴────────┐                     ┌────────────┐
                                  │  stage1/2     │                     │ Executable │
                                  │(Bootstrap FE) │                     └────────────┘
                                  └───────────────┘
```

- **External platform dependencies**: Windows uses `ml64`/`link`; Linux x86_64 uses `tatum`/`tatum-link`. Linux stage0 is built with GCC/CMake.
- **Linux C11 ABI**: The Linux x86-64 backend follows SysV AMD64; regular targets are assembled and linked by Tatum, while `x64-freestanding` emits only an ELF64 relocatable object without injecting Linux syscalls or runtime glue. Aggregate argument and return classification contracts are specified in `low-level-design.md` §3; this support does not imply macOS/Mach-O is complete.
- **No network, no server, no runtime daemon**: one invocation performs one compilation.
- **Dual frontends**: the C11 seed compiler (`src/`, emitting `matumc-stage0`) and the self-hosted `matumc` compiler (`compiler/`), which share the language specification but do not share code.

## 2. Layering

| Layer | Directory | Responsibility | Forbidden |
| --- | --- | --- | --- |
| Entry & orchestration | `src/main.c`, `src/codegen.c` | Parse CLI, read source, concatenate prelude libraries, chain stages | Type inference or dialect text |
| Lexing | `src/lexer.c`, `src/tokens.c` | Source text → Token stream (including `asm` block capture) | Depending on AST |
| Parsing | `src/parser.c`, `src/ast.c` | Tokens → AST | Type checking |
| Modules | `src/module.c` | Recursive `import` loading, visibility checks, namespace renaming, AST merging | Code generation |
| Lowering | `src/ir/irgen.c` | AST → IR: symbol collection, type inference, overload/method resolution, field offsets | Register names, section names, or dialect text |
| IR data | `src/ir/ir.c`, `src/ir/ir.h` | Creation, destruction, and printing of three-address code | Depending on backend |
| Emission | `src/backend/x64_ir.c` | IR → x86-64 assembly text: stack slot allocation, call lowering, instruction selection | Secondary type inference |
| Inline assembly | `src/backend/inline_asm.c` | `asm { ... }` text → parsed as a Tatum syntax subset, rendered per dialect (ADR-0013) | Backend details beyond dialect rendering |
| Dialect & ABI | `src/backend/backend.h`, `backend_masm.c`, `backend_gas.c`, `x64_common.c` | Dialect text hooks and calling-convention data | Depending on frontend structures outside `ir` |
| Platform | `src/platform/**` | Assemble+link, default output names, path separators, prelude library selection | Depending on AST or IR |
| Output buffer | `src/codebuf.c` | Assembly text buffer | Business logic |

Dependency direction (I-01):

```
main → module → parser → lexer → tokens
                parser → ast
codegen → irgen → ir
codegen → x64_ir → backend → codebuf
main → platform
```

Any reverse arrow (e.g., `ir/` including `backend/`, or `platform/` including `parser.h`) is a violation.

**Target state (ADR-0016 Accepted, in progress)**: The target organization is a four-layer orthogonal model — Package (distribution) / Module (compilation) / Namespace (naming) / Symbol (entity). Package resolution sits before `main → module` (exact insertion governed by L2 ADRs), Module expands from one-file-per-module to multi-file modules with DAG ordering, and Namespace forms a distinct logical layer. The layering table and dependency arrows above describe the baseline model (ADR-0005); per P-04/I-07, unimplemented layers must not be documented as existing capabilities. Implementation slices are tracked in `plan/roadmap.md` T-16.

**OS primitive abstraction layer (ADR-0055, Accepted, implemented in slices)**: Platform-independent OS primitives live in `src/lib/sys.mtm` (`module std.sys`), with target-selected implementations `sys_win.mtm` / `sys_linux.mtm` / `sys_darwin.mtm` (following `stdio`'s pattern of platform-neutral module + platform implementation + `platform_*` selection, keeping selection out of IR and shared driver paths). Platform implementations may use target syscall numbers, struct layouts, libSystem symbols, and platform error codes, exposing Matum enums/structs and a unified error enum without leaking Win32 constants or `HANDLE` semantics. Text is uniformly UTF-8; `sys_win` is the only module that contains UTF-16LE (`*W` APIs + strict `UTF-8 ↔ UTF-16LE` boundary conversion); POSIX targets pass bytes through. Backend trailers retain only minimal entry/memory/syscall stubs; legacy Win32-named shims are scheduled for removal from POSIX trailers in S3. **Current status**: S1 (part 1) landed (`TC-0211`: `std.sys` primitive surface + three platform implementations + `platform_sys_file()` selection + `tests/std_sys` probes); `src/lib/sys.mtm` still retains legacy `sys_*` Win32 APIs for `compiler/src/`, so the new surface is not yet the sole entry point (P-04). Remaining S1 domains and S2–S4 are pending future slices.

## 3. Dual-Frontend Capability Matrix (Must Stay Synced with Implementation)

Divergence between the C frontend and the bootstrap frontends is the easiest place for docs to drift. This table is the **sole** registry of differences; any capability change on either side must update this table first.

| Capability | `stage0` (`src/`, C11) | `matumc` (`compiler/`, Matum) |
| --- | --- | --- | --- |
| Language | C11 | Matum | Matum (12 modules) |
| Input | File path | stdin / single file | File path / `--manifest` multi-module |
| Output | `.asm` / `.exe` (via platform layer) | Assembly text | `.asm` / `.mtmi` / `.exe` (`tatum` + `tatum-link`) |
| CLI options | Full (`-o`/`-c`/`-S`/`-L`/`--config`/`--tokens`/`--ast`/`--ir` and package management) | Not supported | Full x64/8086 compilation and package management (`--manifest`/`--check-specs`/`--lock`/`--checksum`/`--verify-lock`/`--fetch`/`--registry`/`--target=8086-rom`/`--tokens`/`--ast`/`--help`) |
| Prelude injection | Auto-located and concatenated | Manually included by user | Auto-resolves `import` and attaches `memory`/`buffer` by default (built-in `stdio`) |
| Modules & 4-layer model (ADR-0016) | Supported (`[[module]]` + `namespace`/`use` + read-only/fetch package management) | Not supported | Supported (aligned with C frontend on x64 suites) |
| Output dialect & targets | Windows MASM, Linux x64 Tatum native syntax, 8086-rom | Windows MASM x64; Linux x64 Tatum native syntax (default) with NASM compatibility mode; 8086-rom (`nasm -f bin`) |
| Integers & floats | Full `i64` range + full `f32`/`f64` | Two's-complement truncated `i32` + partial float | Full (`basics` 11/11, `datatypes` 35/35 green) |
| Symbol table capacity | Dynamically grown | Fixed arrays (`tok_*` 65536, `loc_*` 512, etc.) | Dynamically grown (struct field registration temp tables, `sr.fld_*`, and name pools double via `realloc` with no fixed field cap; FR-27 / BUG-065) |
| Intermediate representation | Standalone three-address code IR + Block-Argument SSA (`ir/`, `ADR-0029`; default `-O1`) | Direct AST lowering | Direct AST lowering + `asm_peephole.mtm` local optimization (`ADR-0073` Accepted: lightweight TAC/SSA deferred until revisit triggers are met) |
| Restricted function pointers (ADR-0026) | Supported (`TYPE_FN` + signature registry + `IRF_INDIRECT`) | **Not implemented** | Supported (`function(...): R`, `address(fn)`, callback fields, structured signature diagnostics; explicitly rejected on 8086-rom) |
| Monomorphized generics (ADR-0028) | **Not implemented** (T-19 generic slices pending) | **Not implemented** | **Not implemented** (T-19 generic slices pending) |
| Explicit allocator contract (ADR-0034 / ADR-0035, v1 static monomorphization) | **Partially implemented** (`trait` declarations, `A: Trait` bounds, signature-family registration/checking, and static monomorphized dispatch; full `Allocator` family/container migration/Arena pending later slices) | **Not implemented** | **Partially implemented** (synced with C11: trait declarations/bounds/checking/static dispatch; no standalone `--ir` output, verified via `-S` assembly and runtime output; dynamic erasure is out of scope for v1 until ADR-0028 is revisited) |
| Diagnostic format | `<file>:<line>[:<col>]: error: <reason>` (stderr) | `<file>:<line>: error: <reason>` (stdout) | `<file>:<line>[:<col>]: error: <reason>` (stderr) |
| Struct layout attributes & default layout (ADR-0049) | Supports `#[layout(auto/C/packed)]`, `#[packed]`, `#[align(N)]` (N ∈ {1,2,4,8,16}), bare default natural field alignment (min size 8), and true x86-64 address alignment for locals/globals/array elements (TC-0161) | Not supported | Supports `#[layout(auto/C/packed)]`, `#[packed]`, `#[align(N)]` (N ∈ {1,2,4,8,16}), bare default natural field alignment (min size 8), and true x86-64 address alignment for locals/globals/array elements (TC-0161, matches C11 contract) |
| External data symbols `extern let` (ADR-0047) | Supported (S1: unmangled linkage, on-demand `EXTERN`, idempotent dedup & conflict diagnostics, `unsafe` access boundary; S2: `extern let immut` read-only and `#[linker_symbol]` address-only symbols; rejected on 8086-rom; TC-0162 / TC-0168) | Not supported | Supported (S4 aligned S1 with C11, S2 synced with C11; TC-0162 / TC-0168) |
| Conditional compilation `#[cfg]` (ADR-0056) | Supported (v1 static elimination of top-level declarations and `import`/`use`, closed predicate set, token-range skipping before `parse_*`; TC-0214) | Not supported | Supported (v1 matches C11 contract; target snapshot injected by driver; TC-0214) |
| Build-input constants & version identity (ADR-0082 / `FR-38`) | Supported (repeatable `--build-define NAME=VALUE`; `build_const("KEY")` lowers like an equal string literal; `-V`/`--version` and `--help` identity from generated `matum_version.h`; `TC-0366`) | Not supported | Supported (parity `--build-define`/`build_const`, identity from injected `MATUM_VERSION`/`MATUM_REVISION`/`MATUM_DIRTY` defines supplied to every bootstrap stage; `TC-0366`) |

**Rule**: When adding a language feature implemented on only one side, it must be marked "Not implemented" in this table and evaluated in `plan/risks.md` for synchronization (RISK-01).

## 4. Data Flow and State

All state for a single compilation lives in **in-process memory** with no persistence:

Compilation input is the triple **(source, target, build-define map)** (ADR-0082): the define map comes from repeatable `--build-define NAME=VALUE` options and resolves `build_const("KEY")` once during lowering, so identical source + defines + compiler version produce byte-identical output.

1. `main` reads the input file → source text buffer;
2. `lexer` produces the Token array (including raw `asm` block text);
3. `parser` produces the root AST;
4. `module` recursively resolves `import`, merges dependency module ASTs into the root program, and renames top-level symbols in non-root modules;
5. `irgen` walks the merged AST and produces `IrProgram` (functions, globals, string/float literal pools); restricted function addresses (ADR-0026) lower here to `IR_LEA` with a function symbol operand, and indirect calls lower to `IR_CALL` with `IRF_INDIRECT`; generics (ADR-0028) are monomorphized here — parameterized `type` aliases and generic functions instantiate per concrete type-argument tuple with `__T<hash>` suffixes, so emission sees only concrete types; when a generic type parameter carries an `A: TraitName` bound (ADR-0035), the trait signature registry validates that the concrete type provides matching implementations (reporting `compile_error` if missing or mismatched) before instantiating and resolving trait method calls to direct `call` instructions;
6. `x64_ir` allocates stack slots per function and emits assembly text into `CodeBuf` (`IR_ASM` delegates to `inline_asm`);
7. `codegen` concatenates the four sections (`.code`/`.data`/`.data?`/`.const`) into the final assembly text;
8. `platform` invokes the assembler and linker to produce the executable (skipped under `-S`).

The **only cross-stage contracts** are the AST and `IrProgram`; all other state (symbol tables, literal pools, label counters) stays private to its stage and is not reused across stages.

## 5. Process and Concurrency Model

- **Single-process, single-threaded, synchronous**: the compiler has no threads, no async I/O, and no background tasks.
- **Subprocesses**: the platform layer spawns the assembler and linker: Windows `ml64`/`link`, Linux `tatum`/`tatum-link`; Linux bootstrap additionally invokes CMake/GCC from scripts.
- **Test concurrency**: test suites are isolated in per-suite working directories `tests/_test_tmp/<suite>-<pid>/` and may run in parallel (`tests/scripts/test_runner.py`).
- **Determinism requirement**: state depending on wall-clock time, randomness, directory traversal order, or absolute paths is forbidden (I-05).

## 6. Replacement Points

| Replacement Point | Current Implementation | Blast Radius | Requirement |
| --- | --- | --- | --- |
| Target backend | Windows MASM + Linux Tatum native syntax | Add a file under `backend/` + register in `backend_select()` | ADR (L2) |
| Target architecture | x86-64 | Rewrite instruction selection and ABI data in `x64_ir.c` | ADR (L3) |
| IR form | Three-address code | Affects both `irgen` and `x64_ir`; optimization passes may be added without changing backend interface | ADR (L2) |
| Prelude injection | Source concatenation | Affects `main.c` and bootstrap frontends | ADR (L2) |
| OS primitive platform impl | Legacy Win32 shims (POSIX targets emit identically named symbols from backend trailer) | New targets only implement the `std.sys` primitive surface and `platform_sys_file()` selection (ADR-0055) | ADR-0055 (Accepted), S1 part 1 landed (`TC-0211`), proceeding by slices S1–S4 |
| Module loading strategy | AST merge + renaming | Switching to separate object files is L3 (affects ABI; ADR-0016 does not unlock this yet) | ADR (L3) |
| Code organization model (target) | File-level modules + library search path | ADR-0016 four-layer model: Package resolution insertion point, Namespace lookup, three-layer visibility | ADR-0016 (Accepted) + per-slice ADRs; T-16 |
| Test orchestration | Python 3 suites (`tests/<suite>/test.py`) | Replacing the runner requires rewriting every `test.py` | ADR (L2) |

## 7. Deployment and Artifacts

- **Artifact shape**: a single `matumc.exe` (roughly 400 KB in Debug/Release scale), with no installer, no registry entries, and no service.
- **Installation**: place `matumc.exe` and `src/lib/` in the same relative layout; the library search path can be overridden with `MATUM_LIB_PATH` (`low-level-design.md` §7).
- **Release gate**: `plan/roadmap.md` Gate passes; `python tools/test.py` is all green; `python tools/bootstrap.py` produces matching fixed-point outputs (`matumc-stage2 == matumc-stage3 -> matumc`).
- **Rollback**: keep the previous executable (no data migration); at the repository level use `git revert` (`process/change-control.md` §6).

## 8. Relationship to Detailed Design

This document provides only layering and contract boundaries. Concrete type definitions, instruction sets, algorithm pseudocode, and diagnostic formats live in:

- `low-level-design.md` (contract index)
- `design/architecture.md` (structure and algorithms)
- `design/design.md` (type-system semantics)
- `design/keywords.md` (language keywords and syntax)
- `design/memory.md`, `implementation/memory-implementation.md` (memory library)
- `implementation/tac-ir-codegen.md` (IR implementation notes)
