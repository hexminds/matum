---
title: Matum Project Charter
doc_id: CHARTER
version: 0.15
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Matum Project Charter

This document is the project's **highest constraint**. When any design doc, code, task card, or AI output conflicts with this file, this file wins. Changing it requires an L3 change per `process/change-control.md` and a new ADR.

## 1. Vision & Positioning

Matum is a **self-hosting systems programming language and compiler**. It provides a C11 host frontend (`src/`), a single-file L1 bootstrap frontend (`matumc.mtm`), and a multi-module L2 bootstrap compiler (`compiler/src/`, 28 modules). Both lower the same source to x86-64 assembly, which the platform toolchain assembles and links into executables.

One-line summary: *a small systems language with explicit semantics, deterministic output, and self-hosting proof*.

Matum is not "yet another C replacement": it does not pursue syntax compatibility with C/C++. It pursues **explicit semantics, pinned behavior, and a compiler that proves itself**—fixed-point bootstrapping (byte-identical output across consecutive stages) is the primary correctness signal. Both C11 and L2 frontends now also support controlled `-O1` optimization (see §3.2), though LLVM-scale loop optimizations and auto-vectorization remain out of scope.

## 2. Users & Value Proposition

| Role | Core Need | Matum's Promise |
| --- | --- | --- |
| Language user | Type widths, integer overflow, and pointer semantics are explicit | Explicit semantics: no implicit integer conversions, fixed widths, predictable layouts |
| Compiler developer | Local changes stay local; adding backends never touches the frontend | Four-layer unidirectional pipeline; platform differences isolated in backend/platform |
| Bootstrap maintainer | Both frontends behave identically; drift is caught immediately | Fixed-point comparison + `bootstrap` suite |
| Reader / researcher | Understand the full compilation pipeline in a day or two | Single-file builds, zero third-party deps, docs aligned 1:1 with code |

## 3. Scope Boundaries

### 3.1 In Scope

Lexing, parsing, packages/modules/namespaces (`T-16` four-layer model shipped; legacy `module` keyword retired), type system (fixed-width ints incl. `i128`/`u128`, floats, `str`, `rune`, `()`, tuples, `never`, `union`, `Range`, pointers, references, arrays, `struct`, `class`, payload `enum`, monomorphized generics, restricted function pointers), TAC and Block-Argument SSA lowering (C11 defaults to `-O1`), x86-64 assembly emission (Windows MASM/COFF64; Linux C11 Tatum native syntax & ELF64/SysV AMD64; **macOS `x86_64` hosted target shipped per `ADR-0054` / `MAC-01`–`14`**; **UEFI target `--target=uefi` shipped per `ADR-0031` / `TC-0284`**), **16-bit 8086 real-mode ROM target** (ADR-0014, probe stage via NASM `-f bin`), platform assemble/link wrappers, three-tier prelude stdlib (`core` / `alloc` / `std`), bootstrap and fixed-point verification, and Python 3 test suites & reporting.

### 3.2 Explicit Non-Goals

| Non-goal | Rationale |
| --- | --- |
| Garbage collection / automatic memory management | Matum targets explicit ownership and deterministic resource management; `new`/`delete` were retired per ADR-0062 / TC-0272 in favor of `Allocator` / `Arena` / `linear` / `errdefer` |
| JIT / interpretation | AOT compilation to assembly only; interpreters/runtimes are separate engineering efforts |
| Custom assembler or linker | Reuse `tatum`/`tatum-link`, `ml64`/`link`, and `nasm`; rolling our own couples compiler correctness with toolchain bugs (ADR-0006) |
| Heavy optimizing compilation (LLVM-scale polyhedral loops, auto-vectorization) | C11 defaults to `-O1` (SSA const-fold/DCE/leaf inline/`noalias`/bounds-check elim/linear-scan regalloc + backend peepholes, `ADR-0029`/`0064`), and L2 supports `-O1` peepholes/strength reduction/wide copies/leaf reg caching (`ADR-0073`); heavier loop opts remain out of scope |
| Source-level C/C++ compatibility | Only `extern` calls and type-level interop are kept; syntax compatibility would hijack design |
| ~~Package management & dependency resolution~~ (unblocked by ADR-0016, shipped in `T-16`) | `matum.toml`/`matum.lock`, SemVer solving, `--resolve`/`--fetch`/`--verify-lock`, and `core`/`alloc`/`std` are shipped |
| Stable binary module ABI | Modules compile to `.obj`/`.mtmi` and link with the host linker; no cross-compiler-version binary ABI stability is promised (I-04 unchanged) |
| `dyn Trait` erasure, closures, macro systems | Static `trait` (`Allocator`/`NonBlockingAllocator`, `VecCore`, `Arena`, ADR-0034/0035/0062) is shipped; `dyn Trait` (`CM-15`), closures, and macros require ADRs before introduction |
| ~~Generics~~ (unblocked by ADR-0028, shipped) | Monomorphized generic types and functions are shipped on both frontends (`TC-0101`, etc.) |
| ~~Function pointers~~ (unblocked by ADR-0026, shipped) | `function` type and indirect calls are shipped on both frontends (`TC-0097`, etc.) |
| 32-bit x86, ARM / RISC-V backends | Windows x64 is primary; Linux x86-64 C11, **macOS x86_64 hosted (ADR-0054, `MAC-01`–`14`)**, and **`--target=uefi` (ADR-0031, `TC-0284`)** are shipped; **16-bit 8086 real-mode ROM** is the second architecture (ADR-0014, probe stage). ARM/RISC-V and 32-bit x86 remain out of scope |
| IDE, LSP, debugger, package search UI | Ecosystem tooling, not compiler-core responsibilities |

**Check this table before adding any capability.** Implementing a non-goal incidentally is the main source of scope drift in this project.

### 3.3 Four-Layer Code Organization Model (Shipped)

The four-layer model established by ADR-0016 (2026-12-10 Accepted, L3)—**Package (distribution) / Module (compilation) / Namespace (naming) / Symbol (entity)**—has shipped across `T-16` slices. The legacy `module` keyword is retired (`TC-0254` / `TC-0338`), and static qualified names uniformly use `::`. Stable binary ABIs across compiler versions and custom linkers remain disallowed; I-04 is unchanged.

## 4. Engineering Principles

| ID | Principle | Meaning & Criterion |
| --- | --- | --- |
| P-01 | Determinism over convenience | Same source + compiler version + target must emit byte-identical assembly. Different targets may use different dialects/formats. No hash-order, timestamp, or absolute-path nondeterminism |
| P-02 | Explicit semantics | Widths, signedness, overflow, and truncation are specified in docs and tests—never "matches host C compiler" |
| P-03 | Bootstrap honesty | Differences between C and bootstrap frontends must be listed explicitly (`high-level-design.md` §3), never hidden behind "supported" |
| P-04 | Docs reflect reality | Docs describe implemented capabilities; unimplemented items must be explicitly labeled unimplemented |
| P-05 | Locatable diagnostics | Every compile error includes file, line, and an actionable reason—no bare error codes |
| P-06 | Minimal dependencies | Compiler uses only C11 + platform APIs; tests and gates use only the Python 3 standard library |

## 5. Architectural Invariants

Invariants are hard constraints that **no phase, task, or AI session may violate**. Static checks live in `tools/check_docs.py`, complemented by code review.

| ID | Invariant | Verification |
| --- | --- | --- |
| I-01 | Unidirectional pipeline: `lexer → parser → module → irgen → backend → platform`; no reverse deps or cycles | Header include review + `check_docs.py` dependency rules |
| I-02 | `src/ir/` is platform-independent: no MASM/GAS text, register names, section names, or ABI constants | Static dialect keyword scan over `src/ir/` |
| I-03 | Semantic resolution happens once: type inference, overload selection, and field offsets occur only in `irgen`; emitters never re-infer | Code review + `--ir` dump comparison |
| I-04 | Object code is emitted via external assemblers and linkers; the compiler never writes object files directly | Code review (`platform/platform.h` is the sole exit) |
| I-05 | Output determinism: bootstrap stage1 and stage2 assembly SHA256 match | `python tools/bootstrap.py` |
| I-06 | Every language feature has tests; `compile_error` cases assert diagnostic text fragments, not just exit codes | `tests/<suite>/test.py` + traceability matrix |
| I-07 | Docs match implementation: unimplemented capabilities are never described as existing | `check_docs.py` + change control |
| I-08 | Every substantive edit to a controlled doc bumps `version` by exactly `+0.1` in the same commit | `tools/doc_version.py` / pre-commit |
| I-09 | Generated artifacts (`tests/test_reports/*`, `docs/site/*`, legacy `docs/**/*.html`) are never sources of truth | Index registration + review |
| I-10 | Language behavior, cross-module contract, and backend interface changes require an `Accepted` ADR first | `check_docs.py` reference check + review |
| I-11 | Every FR traces to a design section, ADR, module, and test suite/case | `traceability.md` + `check_docs.py` coverage |
| I-12 | Platform-specific code lives only in `src/platform/**` and `src/backend/**`; new platforms never edit `ir/` | Directory review + ADR-0007 |

## 6. Single Source of Truth

Drift starts when the same fact lives in two places and diverges. Each category below has **exactly one** authoritative home:

| Fact Category | Authoritative Source | Allowed Derivatives | On Conflict |
| --- | --- | --- | --- |
| Scope, principles, invariants | This file | `AGENTS.md` summary | This file wins |
| Term definitions | `glossary.md` | None (other docs link only) | Glossary wins |
| Requirements & acceptance | `requirements.md` | Traceability matrix, task cards | Requirements wins |
| Architectural decisions & rationale | `Accepted` ADRs in `adr/` | Design doc links | ADR wins |
| Tech selection conclusions | `technology-selection.md` | `CMakeLists.txt`, script comments | Tech selection wins |
| Layering & data flow | `high-level-design.md` | README summary | HLD wins |
| Language behavior (syntax/semantics/keywords) | `design/keywords.md`, `design/design.md` | `architecture.md` §6 summary | Keywords/design docs win |
| Current module system & lib search path | `design/architecture.md` §2.3–2.4 | ADR-0005 (`Superseded`, historical) | `architecture.md` wins |
| Four-layer code organization (target model) | `adr/0016-four-layer-package-architecture.md` | This file §3.3, glossary entries | ADR-0016 wins |
| Internal structures & algorithms | `design/architecture.md`, `implementation/*.md` | Code comments | Resolve design first, then align code/doc |
| Traceability mapping | `traceability.md` | None | Matrix wins |
| Phases, tasks, gates | `plan/roadmap.md` | Task card references | Roadmap wins |
| Current status & runtime numbers | `development-status.md` | None | Status page wins |
| Collaboration workflow & permissions | `process/*` | `AGENTS.md` summary | Process docs win |
| Task authorization scope | `.ai/task-cards/*` | None | Task card wins |
| Bug records | `.ai/bug-log.md` | Session notes cite IDs only | Bug log wins |

## 7. Success Metrics

| Metric | Target | Measurement |
| --- | --- | --- |
| Bootstrap fixed point | stage1 and stage2 assembly SHA256 match after every change | `python tools/bootstrap.py` |
| Green test suite | 0 failures across all suites; any failure blocks delivery | `python tools/test.py` |
| Dual-frontend honesty | All C vs. bootstrap differences registered; no hidden drift | `high-level-design.md` §3 matrix |
| Doc gate | `python tools/check_docs.py` 0 error; no unregistered docs | pre-commit |
| Version lock | No unbumped edits or double bumps | `tools/doc_version.py` |
| Portability | New backend only adds `backend/` files; zero `ir/` edits | ADR-0007 review |

## 8. Constraints & Compliance

- **License**: Apache-2.0, copyright holder `Hexminds Technology Co., Ltd.`; see root [LICENSE](../LICENSE) and [NOTICE](../NOTICE) ([ADR-0078](./adr/0078-apache2-license-and-spdx.md)).
- **Dependencies**: Zero third-party libraries in the compiler core; build/test tools (CMake, Python, Node) must not become runtime dependencies.
- **No network**: Compiler, tests, and gates make no network requests; no telemetry or accounts.
- **Trust boundary for generated code**: The compiler never executes user programs. Raw `asm { ... }` passthrough lets users write arbitrary assembly—a known design boundary (`security-privacy.md` §3).
- **Platforms**: Windows x64 is primary; Linux x86-64 C11 supports hosted and `x64-freestanding` ELF64 targets (ADR-0040); **macOS `x86_64` hosted target shipped (ADR-0054, `MAC-01`–`14`)**; **UEFI target `--target=uefi` shipped (ADR-0031, `TC-0284`)**; **16-bit 8086 real-mode ROM target** (ADR-0014, probe stage). Linux L1/L2 bootstrap scope is governed by ADR-0041 / ADR-0072.

## 9. Documentation Rules

- Every `docs/**/*.md` and `AGENTS.md` requires frontmatter (`title/doc_id/version/status/owner/last_reviewed/source_of_truth`); format in `index.md` §4.
- Substantive edits to `Accepted` docs follow `process/change-control.md`, bump `+0.1`, and update `last_reviewed` (I-08).
- New controlled docs start at `version: 0.1`. `.ai/sessions/*`, `.ai/task-cards/*`, and READMEs are uncontrolled.
- **Derived docs** (root `README.md`, `docs/index.html`) hold no contracts and must separate "Currently implemented" from "Target design."
- Deprecated docs are never deleted: mark `status: Deprecated` and link to the replacement.
- Run a documentation audit at the end of each phase (`process/ai-workflow.md` §9) and log the result in the session handoff.
