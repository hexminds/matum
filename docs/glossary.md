---
title: Matum Glossary
doc_id: GLOSSARY
version: 0.14
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Glossary

This file holds the **sole authoritative definition** of project terms. Other documents may only reference these definitions; adding a new term requires updating this file first (L2).

## 1. Compilation Pipeline

| Term | English / Code | Definition | Avoid Using |
| --- | --- | --- | --- |
| Frontend | frontend | Umbrella term for both the `stage0` C11 frontend (`src/`) and the `matumc` frontend (`compiler/src/`) | Saying "the compiler" when referring to only one |
| Lexer | lexer | Module that turns source text into Tokens (`src/lexer.c`) | Tokenizer, scanner |
| Parser | parser | Recursive-descent module that builds the AST (`src/parser.c`) | Ambiguous "analyzer" |
| Module loader | module loader | Module that recursively loads `import`, checks visibility, renames, and merges ASTs (`src/module.c`) | Linker |
| Three-address code / IR | TAC / IR | Intermediate representation with at most one operator, two sources, and one destination per instruction (`src/ir/`); always called **IR** | Intermediate code/language |
| Lowering | lowering | Converting AST to three-address code (`src/ir/irgen.c`), including symbol collection, type inference, overload and method resolution | Translating, converting (use "lowering" in formal docs) |
| Emit | emit | Writing IR as assembly text (`src/backend/x64_ir.c`) | Printing, outputting |
| Backend | backend | vtable describing assembly dialect, calling convention, and platform builtins (`src/backend/backend.h`) | Target (`CodegenTarget` is an enum, not a backend) |
| Dialect | dialect | Assembly text style: **MASM** (Windows `ml64`) and **GAS** (Linux/MinGW, Intel syntax) | Syntax, format |
| Platform layer | platform layer | Sole exit for assemble+link, default output names, path separators, and file suffixes (`src/platform/`) | OS layer, toolchain layer |
| Prelude | prelude | Standard library source automatically concatenated into the root module during compilation (`src/lib/stdio.mtm`, etc.) | Runtime library, builtin library |
| System library | system library | Module under `src/lib/` imported by library name (`import "jsonc";`) | "Standard library" (easily confused with libc) |
| Library search path | library search path | Directory sequence formed by `-L` / `MATUM_LIB_PATH` / `--config` / built-in defaults | Include path |
| Monomorphization | monomorphization | Expanding parameterized types/functions into concrete instances per type-arg tuple during `irgen` (ADR-0028) | Specialization, type erasure |
| Type parameter | type parameter | Placeholder type declared inside `[...]` in `type Name[T, ...]` or `function f[T, ...]`, kind `type` only | Template parameter |
| Generic instance | generic instance | Concrete type/function after monomorphization; symbol name appends `__T<hash>` (FNV-1a 32-bit over canonical type-arg string) | Instantiation (colloquial) |
| Allocator trait | Allocator trait | Language contract declaring the required allocator signature family (`alloc_raw`/`free_raw`) (ADR-0034); v1 uses static monomorphized dispatch with explicit type args and no global mutable state | Global allocator, `#[global_allocator]`, erased vtable |
| Trait declaration | trait declaration | `trait Name { function m(...): R; }` declaring a method signature family (ADR-0035); first parameter is implicitly the implementing type (no `Self` keyword) | Interface, virtual method, trait object |
| Static monomorphized dispatch | static monomorphized dispatch | Expanding allocator-parameterized calls in `irgen` to concrete instances with zero vtable/RTTI/indirect calls (ADR-0034 v1) | Dynamic dispatch, trait object |
| Sized free | sized free | Deallocation requiring size and alignment (`free_raw(slice, align)`), avoiding metadata lookups (ADR-0034 v1) | Unsized free, bare `free(ptr)` |

### 1.1 Four-Layer Code Organization Model (ADR-0016, Target Model)

The four terms below are defined by ADR-0016. See `plan/roadmap.md` T-16 for rollout status.

| Term | English / Code | Definition | Avoid Using |
| --- | --- | --- | --- |
| Package | Package | Unit of distribution and dependency management: stable unique ID, version, deps, build config; `matum.toml` and `matum.lock` | Module, library, repository |
| Module (target) | Module | Unit of compilation: may span multiple source files with a public interface and DAG deps; 3-tier visibility (default / `package` / `public`) | Conflating with legacy file-module without noting |
| Namespace (target) | Namespace | **Logical** naming hierarchy for types/functions/vars/consts, decoupled from dirs/Modules/Packages; separator `::` (ADR-0017) | Conflating with §2 mangling or `import ... as` aliases |
| Symbol (target) | Symbol | Language entity (Struct / Enum / Function / Variable / Constant / Type) belonging to a Namespace | Conflating with Token |
| Qualified name | qualified name | Name chain joined by `::` (`m::add`, `matum::memory::Page`) whose left side is a static name | Scope operator; never use `.` (ADR-0017) |
| Member access | member access | Instance + field/method joined by `.` (`p.x`, `p.sum()`), left side is a runtime value (with auto-deref) | Qualified name, namespace access (those use `::`) |

## 2. Representation & Data

| Term | Definition | Avoid Using |
| --- | --- | --- |
| Token | Lexical unit carrying token kind, literal value, and line number | Symbol |
| AST | Abstract syntax tree; node kinds in `design/architecture.md` §4.1.2 | — |
| Slot | Negative RBP offset allocated during emission for a local variable (`String` takes 16 bytes) | Var table, frame entry |
| Shadow space | 32 bytes reserved by the caller for the 4 register args under the Windows x64 ABI | Reserve area, spill area |
| sret | Hidden pointer for returning structs by value: caller passes the result buffer address as integer arg 0 | Return buffer pointer |
| Fat pointer | `{ptr, len}` two-field representation of `String`, not NUL-terminated (ADR-0008) | String pointer |
| Reference | Read-only reference `ref(T)`, created by `borrow(x)`; no write-through; `dereference(r)` is safe; 8-byte address at runtime (ADR-0033) | Raw pointer, Rust `&T` |
| Mutable reference | Mutable reference `mut ref(T)`, created by `borrow_mut(x)`; write-through allowed (ADR-0033) | Mutable pointer, Rust `&mut T` |
| Immutable raw pointer | Raw pointer `pointer(immut T)`: nullable, allows arithmetic, no write-through (`*const T` / `const T*`) (ADR-0033) | `pointer(T)`, `const T*` |
| const qualifier | General non-reassignable / non-rebindable qualifier `const T` for any type; orthogonal to `immut` (ADR-0033) | Compile-time constant (`comptime X = ...`), conflating with `immut` |
| Write-through | Modifying the pointee via a reference (`dereference(r) = x`); forbidden for `ref(T)`, allowed for `mut ref(T)` (ADR-0033) | Conflating with reseat/rebind |
| Reseat / rebind | Changing which object a reference variable points to (`r = other`); allowed by default unless `const` (ADR-0033) | Conflating with write-through |
| Mangling | Renaming top-level symbols to `<module>__<name>` during module merge; generic instances append `__T<hash>` (ADR-0028) | Name decoration |
| Module alias | `y` in `import "x.mtm" as y;`; defaults to filename. Qualified with `::` (`m::add`) per ADR-0017; legacy `m.add` is an error | Namespace prefix |

## 3. Bootstrap

| Term | Definition | Avoid Using |
| --- | --- | --- |
| Bootstrap | Compiling Matum source with the Matum-written `matumc` compiler | Self-compile (ambiguous) |
| stage0 | C11 seed compiler `matumc-stage0` (`src/`) | Phase 1 |
| stage1 | `matumc-stage1`, produced by compiling `compiler/matum.toml` with `stage0` | Bootstrap build |
| stage2 | `matumc-stage2`, produced by compiling `compiler/matum.toml` with `stage1` | — |
| stage3 | `matumc-stage3`, produced by compiling `compiler/matum.toml` with `stage2` | — |
| matumc | Verified self-hosted compiler copied from `matumc-stage3` after `stage2 == stage3` | — |
| Fixed point | Byte-identical `matumc-stage2` and `matumc-stage3` binaries (equal SHA-256) | Convergence, stability |
| Bootstrap source | `compiler/src/` (manifest `compiler/matum.toml`): the Matum compiler source | — |

## 4. Testing

| Term | Definition | Avoid Using |
| --- | --- | --- |
| Suite | A test directory under `tests/<category>/` containing `test.py`, fixture sources, and `meta.json` | Test group |
| Case | A single test entry declared in `test.py` with `name`/`file`/`type` | Test item |
| `run` case | Compile and run; assert stdout and exit code | Normal case |
| `run_input` case | Compile and run with fixed stdin; assert stdout | Interactive case |
| `compile_error` case | Assert compilation fails and stderr contains expected fragments | Negative case (use `compile_error` formally) |
| Diagnostic | Error message emitted by the compiler (file, line, reason) | Raw error code |
| Report | `tests/test_reports/report.html` and `results.json` | Dashboard |

## 5. Process

| Term | Definition | Avoid Using |
| --- | --- | --- |
| Task card | Authorization boundary for an implementation task: `tracking/task-cards/TC-NNNN-*.md` | Ticket, todo |
| Session handoff | Factual record of a collaboration round: `.ai/sessions/SESSION-YYYYMMDD-NN.md` | Log, notes |
| Bug log | `tracking/bug-log.md`, append-only, six fields (symptom/root cause/fix/verification/lesson/ID) | Issue list |
| Change level | L0–L3: see `process/change-control.md` §2 | Priority |
| Gate | Mandatory pre-commit check (docs consistency, version lock, build & tests) | Hook (hooks only implement gates) |
| Controlled doc | Frontmatter-bearing, version-locked `docs/**/*.md` and `AGENTS.md` | Formal doc |
