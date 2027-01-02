---
title: Matum Documentation Index
doc_id: INDEX
version: 0.103
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# Documentation Index

This page is the **documentation map**: look here to find where any topic lives. It holds pointers, not facts (for the authoritative source list, see `charter.md` §6).

> Enforced by `tools/check_docs.py`: every `.md` file under `docs/` must be linked here, or the gate fails.

## 1. Shortest Reading Paths

| Who you are / What you're doing | Read in order |
| --- | --- |
| **New to the project** | [getting-started.md](./getting-started.md) → [reference/tri-repo-overview.md](./reference/tri-repo-overview.md) → `charter.md` → `development-status.md` |
| **Changing compiler code** | `charter.md` §5 invariants → `low-level-design.md` → relevant `adr/` → target source & tests |
| **Changing language behavior** | `design/keywords.md` → `design/design.md` → `requirements.md` → `traceability.md` |
| **Adding/updating tests** | `process/tdd-policy.md` → `tests/<suite>/meta.json` → `traceability.md` |
| **Just building and running** | `operations.md` §2 common commands |
| **Picking up the last session** | Latest `.ai/sessions/` note → `process/session-handoff.md` → `development-status.md` |
| **AI agent entering the repo** | Root `AGENTS.md` (protocol) → this page → task-relevant controlled docs |

## 2. Core Documents (Read in Order)

| # | File | Contents | Status |
| --- | --- | --- | --- |
| 01 | [Project Charter](./charter.md) | Vision, scope & non-goals, principles P-01–P-06, invariants I-01–I-12, single-source-of-truth table | Accepted |
| 02 | [Glossary](./glossary.md) | Pipeline / representation / bootstrap / testing / process terms, including forbidden usages | Accepted |
| 03 | [Requirements](./requirements.md) | Roles & scenarios UC-01–UC-07, functional FR-01–FR-34 (FR-29 target/unimplemented; FR-33/FR-34 partial), non-functional NFR-01–NFR-08 | Accepted |
| 04 | [Technology Selection](./technology-selection.md) | Selection principles, evaluation matrix, dependency versions, deferred list | Accepted |
| 05 | [High-Level Design](./high-level-design.md) | Context, layering & dependency direction, **dual-frontend capability matrix**, data flow, process model, extension points | Accepted |
| 06 | [Low-Level Design](./low-level-design.md) | Stage/IR/calling-convention/layout/mangling/diagnostic/CLI/prelude/test contracts | Accepted |
| 07 | [Traceability Matrix](./traceability.md) | FR/NFR ↔ design ↔ ADR ↔ implementation ↔ tests, and known coverage gaps | Accepted |
| 08 | [Security & Privacy](./security-privacy.md) | Assets & threat model, no-network statement, **known security boundaries**, supply chain, incident response | Accepted |
| 09 | [Operations Manual](./operations.md) | Environment requirements, common commands, first-time setup, **known pitfalls**, release & rollback | Accepted |

Core slot numbers `01`–`09` are fixed; no vacant slots remain.

## 3. Topic Documents

### 3.1 Architecture Decision Records (ADRs)

| File | Contents |
| --- | --- |
| [adr/README.md](./adr/README.md) | ADR rules, state machine, **full entry index**, authoring guide |
| [adr/0000-template.md](./adr/0000-template.md) | New ADR template (copy and renumber; do not edit in place) |
| [ADR-0001](./adr/0001-adopt-lucia-doc-framework.md) | Adopt lucia-style documentation governance framework |
| [ADR-0002](./adr/0002-host-frontend-c11-cmake.md) | Host frontend in C11 + CMake |
| [ADR-0003](./adr/0003-ast-ir-asm-three-layers.md) | AST → TAC IR → assembly three-layer lowering |
| [ADR-0004](./adr/0004-bootstrap-stdin-stdout-fixed-point.md) | Bootstrap over stdin/stdout with fixed-point equivalence |
| [ADR-0005](./adr/0005-file-level-modules-mangling.md) | File-level modules and `<module>__<name>` mangling (Superseded by ADR-0016; describes legacy model) |
| [ADR-0006](./adr/0006-external-assembler-linker.md) | Reuse external assemblers and linkers instead of building custom ones |
| [ADR-0007](./adr/0007-backend-vtable.md) | Backend abstraction via vtable |
| [ADR-0008](./adr/0008-string-fat-pointer.md) | `String` as `{ptr,len}` fat pointer |
| [ADR-0009](./adr/0009-powershell-test-suites.md) | PowerShell test suites + `meta.json` discovery (historical; migrated to Python 3) |
| [ADR-0010](./adr/0010-doc-gates-python-precommit.md) | Python doc gates + pre-commit hooks |
| [ADR-0011](./adr/0011-markdown-single-source.md) | Markdown as single source of truth; HTML demoted to legacy copies |
| [ADR-0012](./adr/0012-keep-documents-dir.md) | Keep `documents/` dir name (Superseded; renamed to `docs/`) |
| [ADR-0013](./adr/0013-inline-asm-tatum-subset.md) | Inline assembly uses a restricted tatum syntax subset (Proposed) |
| [ADR-0014](./adr/0014-8086-real-mode-target.md) | 16-bit 8086 real-mode target (NASM flat ROM, verified in Bochs) |
| [ADR-0015](./adr/0015-8086-writable-ram-data-segment.md) | 8086 ROM writable RAM data segment (DS = SS = 0x1000) |
| [ADR-0016](./adr/0016-four-layer-package-architecture.md) | Four-layer code organization (Package / Module / Namespace / Symbol) (Accepted) |
| [ADR-0017](./adr/0017-namespace-and-member-separators.md) | Separators: `::` for namespaces, `.` for members (Accepted, T-16 ③ implemented) |
| [ADR-0018](./adr/0018-package-manifest-format-and-parse-boundary.md) | Package manifest format and zero-dependency parse boundary (Accepted, L3) |
| [ADR-0019](./adr/0019-dependency-spec-and-lock-format.md) | Dependency spec syntax and `matum.lock` format (Accepted, TC-0030–0033) |
| [ADR-0020](./adr/0020-dependency-fetch-boundary-and-cache.md) | Dependency fetch boundary and cache layout (Accepted, TC-0034–0036) |
| [ADR-0021](./adr/0021-win64-crt-free-and-tatum-bootstrap.md) | Win64 CRT-free static build and Tatum toolchain integration (Accepted) |
| [ADR-0022](./adr/0022-x64-freestanding-target.md) | x64 freestanding target (`--target=x64-freestanding`) and no-runtime contract (Accepted) |
| [ADR-0023](./adr/0023-os-interrupt-and-mmio-primitives.md) | x64 freestanding interrupt frame saving and MMIO/port primitives (Accepted) |
| [ADR-0024](./adr/0024-volatile-memory-access-builtins.md) | `volatile_read` / `volatile_write` builtins (Accepted, TC-0092) |
| [ADR-0025](./adr/0025-atomic-operations-and-memory-barrier-builtins.md) | Atomic operations and memory barrier builtins (seq_cst minimal set) (Accepted) |
| [ADR-0026](./adr/0026-restricted-function-pointers.md) | Restricted function pointers (`function` type and indirect calls) (Accepted) |
| [ADR-0027](./adr/0027-heap-hook-contract.md) | x64 freestanding heap hook contract (Superseded by ADR-0034) |
| [ADR-0028](./adr/0028-monomorphized-generics.md) | Monomorphized generics (parameterized types and functions) (Accepted) |
| [ADR-0029](./adr/0029-block-argument-ssa-ir.md) | Block-Argument SSA IR (Accepted) |
| [ADR-0030](./adr/0030-three-tier-stdlib.md) | Three-tier standard library (`core` / `alloc` / `std`) (Accepted) |
| [ADR-0031](./adr/0031-uefi-target.md) | UEFI target (`--target=uefi`) (Accepted) |
| [ADR-0032](./adr/0032-unsafe-boundary.md) | `unsafe` boundary (MMIO / atomics / inline asm / raw pointer deref) (Accepted) |
| [ADR-0033](./adr/0033-reference-types.md) | Reference types `ref(T)` / `mut ref(T)`, `pointer(immut T)`, and `const` qualifier (Proposed) |
| [ADR-0034](./adr/0034-explicit-allocator-trait.md) | Explicit `Allocator` trait and static dispatch (Accepted) |
| [ADR-0035](./adr/0035-allocator-trait-v1-slice1.md) | Explicit allocator v1 slice 1: trait and static dispatch (Accepted, TC-0116) |
| [ADR-0036](./adr/0036-result-t-e-promotion.md) | `Result(T,E)` promotion: payload enums, `match`, and `?` propagation (Accepted) |
| [ADR-0037](./adr/0037-result-s1-payload-enum.md) | Result S1: payload enums (Accepted, TC-0126) |
| [ADR-0038](./adr/0038-result-s2-match.md) | Result S2: `match` pattern matching (Accepted, TC-0127) |
| [ADR-0039](./adr/0039-result-s3-question-mark.md) | Result S3: `?` error propagation (Accepted, TC-0128) |
| [ADR-0040](./adr/0040-linux-x64-freestanding.md) | Linux C11 `x64-freestanding` ELF64 target (Accepted, TC-0129) |
| [ADR-0041](./adr/0041-linux-tatum-native-bootstrap.md) | Linux L1/L2 bootstrap with Tatum native syntax (Accepted, TC-0130) |
| [ADR-0042](./adr/0042-version-solving-semver-range.md) | Dependency version solving and SemVer range semantics (Accepted, TC-0136/0137/0235) |
| [ADR-0043](./adr/0043-dependency-tree-recursion.md) | Dependency tree recursion and greedy per-layer solving (Accepted) |
| [ADR-0044](./adr/0044-atalanta-static-user-code.md) | Atalanta static user-space code generation (Accepted) |
| [ADR-0045](./adr/0045-lock-writing-and-locked-frozen.md) | Lockfile writing and `--locked` / `--frozen` (Accepted) |
| [ADR-0046](./adr/0046-lock-leaf-identity-validation.md) | `matum.lock` v1 manifestless leaf validation (Accepted) |
| [ADR-0047](./adr/0047-extern-data-and-linker-symbols.md) | External data symbols (`extern let`) (Accepted, TC-0162) |
| [ADR-0048](./adr/0048-aggregate-payload-match-and-question-mark.md) | Result extension: aggregate payload binding, arm results, and `?` (Accepted, TC-0153) |
| [ADR-0049](./adr/0049-packed-align-and-default-layout.md) | `#[packed]`, `#[align(N)]`, and unified default layout (Accepted, TC-0161) |
| [ADR-0050](./adr/0050-i128-u128.md) | `i128` / `u128` integer types (Accepted, L3, TC-0164) |
| [ADR-0051](./adr/0051-panic-and-panic-handler.md) | `panic` and `#[panic_handler]` (Accepted, TC-0172) |
| [ADR-0052](./adr/0052-platform-owned-intermediate-asm.md) | Platform-owned intermediate assembly files (Accepted, TC-0174) |
| [ADR-0053](./adr/0053-abi-boundary-and-section-control.md) | ABI boundary and section control (Accepted, TC-0177) |
| [ADR-0054](./adr/0054-macos-x86-64-hosted-target.md) | macOS hosted target (`x86_64` shipped; v0.3 adds `arm64` / Apple Silicon) |
| [ADR-0055](./adr/0055-os-primitive-abstraction-and-utf8-contract.md) | OS primitive abstraction and UTF-8 single text contract (Accepted, 2026-12-29) |
| [ADR-0056](./adr/0056-cfg-conditional-compilation.md) | Conditional compilation `#[cfg]` (Accepted, `TC-0214` / `FR-37`) |
| [ADR-0057](./adr/0057-typeid-type-table.md) | Interned `TypeId` and `TypeTable` type pool (Accepted, `TC-0236`) |
| [ADR-0058](./adr/0058-definite-init-and-errdefer.md) | Definite initialization and `errdefer` (Accepted, `TC-0260`) |
| [ADR-0059](./adr/0059-linear-resources.md) | `linear` resources and three-state consumption check (Accepted, `TC-0261`) |
| [ADR-0060](./adr/0060-borrow-exclusivity-and-global-isolation.md) | Borrow exclusivity, non-escaping views, and global mutable isolation (Accepted) |
| [ADR-0061](./adr/0061-maybe-uninit-and-init-tightening.md) | `MaybeUninit(T)` and initialization tightening (Accepted) |
| [ADR-0062](./adr/0062-nonblocking-allocator-arena-and-new-delete.md) | `NonBlockingAllocator`, `Arena-1/2`, and `new`/`delete` retirement (Accepted) |
| [ADR-0063](./adr/0063-atomic-orderings-and-slice-bounds-check.md) | Five atomic memory orderings and slice bounds checking (Accepted) |
| [ADR-0064](./adr/0064-ssa-noalias-and-bounds-check-elim.md) | SSA `noalias` and bounds-check elimination (Accepted) |
| [ADR-0065](./adr/0065-zero-heap-str-and-rune.md) | Zero-heap `str` and `rune` (NP-10, Accepted) |
| [ADR-0066](./adr/0066-unit-and-tuple-types.md) | Unit `()` and tuple `(A, B)` types (NP-14, Accepted) |
| [ADR-0067](./adr/0067-never-type.md) | Never-returning `never` type (NP-14, Accepted, `TC-0285`) |
| [ADR-0068](./adr/0068-untagged-union-type.md) | Native untagged `union` type (NP-14, Accepted, `TC-0286`) |
| [ADR-0069](./adr/0069-range-type.md) | `Range(T)` type and range literals (NP-14, Accepted, `TC-0287`) |
| [ADR-0070](./adr/0070-full-source-bootstrap-strategy.md) | Full-source trustable bootstrap strategy (Route A `stage0-posix`/TinyCC → Route B, Accepted) |
| [ADR-0071](./adr/0071-minimal-dwarf-debug-line.md) | Minimal DWARF `.debug_line` contract (CM-10, Accepted) |
| [ADR-0072](./adr/0072-l2-driver-boundary-and-sysv-path.md) | L2 driver boundary (NP-15) and removing `convert_masm_to_linux` (CM-12, Accepted) |
| [ADR-0073](./adr/0073-l2-ir-and-ssa-strategy.md) | L2 IR/SSA strategy (CM-20, Accepted) |
| [ADR-0074](./adr/0074-charter-sync-implemented-capabilities.md) | Charter scope and non-goals sync (CM-04, Accepted) |
| [ADR-0075](./adr/0075-restricted-comptime-and-static-assert.md) | Restricted `comptime` evaluation and enhanced `static_assert` (CM-13, Accepted) |
| [ADR-0076](./adr/0076-packed-struct-bitfields.md) | Hardware packed bitfields (`packed struct`, CM-14, Accepted) |
| [ADR-0077](./adr/0077-zero-heap-dyn-trait.md) | Zero-heap dynamic trait objects (`dynamic(Trait)`, CM-15, Accepted) |
| [ADR-0078](./adr/0078-apache2-license-and-spdx.md) | License migration: MIT → Apache-2.0 and English SPDX headers (D-02, Accepted, `TC-0348`) |
| [ADR-0079](./adr/0079-contextual-literal-typing-and-extern-str-interop.md) | Contextual literal typing and nominal `CStr`/`c"..."` (CM-21, Accepted) |
| [ADR-0080](./adr/0080-retire-l1-single-file-bootstrap.md) | Retire legacy L1 single-file bootstrap and rename multi-module bootstrap to `stage{1,2,3}` (Accepted, `TC-0353`) |
| [ADR-0081](./adr/0081-unified-compiler-stage-naming.md) | Unified compiler stage naming (`matumc-stage{0,1,2,3}` and `matumc`, Accepted, `TC-0354`) |
| [ADR-0082](./adr/0082-build-input-constants-and-version-identity.md) | Build-input constant injection (`build_const("KEY")`) and product version identity (`matumc <X.Y.Z>+g<sha>[.dirty]`, Accepted, `TC-0366` / `FR-38`) |
| [ADR-0083](./adr/0083-naked-interrupt-and-smp-constraints.md) | Hardened `#[naked]` / `#[interrupt]` contracts and SMP constraints (CM-22, Accepted: 1A + 2A) |
| [ADR-0084](./adr/0084-cpu-feature-gating-and-simd.md) | CPU feature gating (`--target-feature`), scalar ops, and SSA auto-vectorization (CM-16, Accepted: 1B + 2A + 3C + 4A) |

### 3.2 Plans & Status

| File | Contents |
| --- | --- |
| [plan/roadmap.md](./plan/roadmap.md) | Phases M0–M7, task groups T-01–T-25, execution order, gates G1/G2 |
| [plan/next-phase-plan.md](./plan/next-phase-plan.md) | Next-phase execution playbook (Waves 1–4, slices `NP-01`–`NP-15`) |
| [plan/compiler-maturity-plan.md](./plan/compiler-maturity-plan.md) | Compiler maturity plan (P0–P3, `CM-01`–`CM-22` cross-session board) |
| [plan/performance-and-os-readiness-plan.md](./plan/performance-and-os-readiness-plan.md) | Performance & OS/BIOS/UEFI readiness plan (P1–P3, `PO-01`–`PO-09` cross-session board) |
| [plan/tri-repo-governance-baseline.md](./plan/tri-repo-governance-baseline.md) | Tri-repo unified architecture and engineering governance (`tatum` / `matum` / `atalanta`) |
| [plan/os-kernel-plan.md](./plan/os-kernel-plan.md) | M6 (`T-18`–`T-22`) x64 OS kernel and shell development plan |
| [plan/os-language-plan.md](./plan/os-language-plan.md) | M6 language/compiler support plan for OS/shell (companion to `os-kernel-plan.md`) |
| [plan/semver-lock-improvement-plan.md](./plan/semver-lock-improvement-plan.md) | SemVer and `matum.lock` improvement plan (SL-01–SL-12) |
| [plan/macos-hosted-target-plan.md](./plan/macos-hosted-target-plan.md) | macOS first-class hosted target plan (`MAC-01`–`MAC-14`) |
| [plan/type-system-and-utf8-plan.md](./plan/type-system-and-utf8-plan.md) | Type system evolution and UTF-8 / C string support plan (T0–T4) |
| [plan/memory-model-plan.md](./plan/memory-model-plan.md) | Memory management, access, and allocation evolution plan & feasibility evaluation (Draft) |
| [development-status.md](./development-status.md) | Latest measured status snapshot and runtime numbers (**only doc allowed to hold runtime numbers**, ≤24 KB) |
| [plan/milestones.md](./plan/milestones.md) | Key project milestones, breakthroughs, and evidence links |
| [development-log.md](../tracking/development-log.md) | Historical measurements and evolution log (append-only, uncontrolled under `tracking/`) |
| [plan/risks.md](./plan/risks.md) | Risk register RISK-01–RISK-18 with observable triggers and mitigations |

### 3.3 Process (How to Work)

| File | Contents |
| --- | --- |
| [process/ai-workflow.md](./process/ai-workflow.md) | Main workflow: permissions, L0–L3, 8-step lifecycle, context loading matrix, 7 drift defenses |
| [process/dev-test-playbook.md](./process/dev-test-playbook.md) | Integrated design/review/dev/test playbook: tiered verification, parallel runner, cold-env detection |
| [process/environment-reproducibility.md](./process/environment-reproducibility.md) | Cross-developer environment reproducibility and distribution spec |
| [process/build-environment-requirements.md](./process/build-environment-requirements.md) | **Per-platform minimum build environment matrix** |
| [process/definition-of-ready.md](./process/definition-of-ready.md) | DoR 9 items and level-based trimming |
| [process/definition-of-done.md](./process/definition-of-done.md) | Task / iteration / milestone three-tier DoD |
| [process/tdd-policy.md](./process/tdd-policy.md) | Test-first policy, assertion rules, command table, exemptions, failure triage |
| [process/task-card.md](./process/task-card.md) | Task card policy and template (authorization whitelist) |
| [process/change-control.md](./process/change-control.md) | Change sources, decision tree, ADR triggers, impact check, sync order |
| [process/document-versioning.md](./process/document-versioning.md) | Versioning rules, state machine, bump SOP, error → fix guide |
| [process/session-handoff.md](./process/session-handoff.md) | Session handoffs: when to write, template, startup protocol, retention |
| [process/notification-protocol.md](./process/notification-protocol.md) | Notification signals N-1–N-6 and platform fallback |
| [process/branching-strategy.md](./process/branching-strategy.md) | Branch naming, solo-maintainer exception, commit granularity, hotfix |

### 3.4 Reference & Historical Design

| File | Contents | Role |
| --- | --- | --- |
| [getting-started.md](./getting-started.md) | 15-minute quickstart and one-page L1/L2 source map (mirror: `docs/zh-Hans/getting-started.md`) | Guide |
| [reference/tri-repo-overview.md](./reference/tri-repo-overview.md) | `tatum → matum → atalanta` tri-repo overview and integration order (mirror: `docs/zh-Hans/reference/tri-repo-overview.md`) | Reference |
| [reference/sources.md](./reference/sources.md) | External references S-01–S-08 | Reference |
| [reference/bootstrap-guide.md](./reference/bootstrap-guide.md) | Matum bootstrap guide: setup, one-command bootstrap, manual stages, FAQ | Guide |
| [reference/toolchain-capabilities.md](./reference/toolchain-capabilities.md) | Toolchain and bootstrap capability inventory | Reference |
| [reference/string_design/README.md](./reference/string_design/README.md) | System string and UTF-8 C11 reference prototype notes | Reference |
| [design/keywords.md](./design/keywords.md) | Keywords, literals, types, and operators spec | **Language source of truth** |
| [design/design.md](./design/design.md) | Language design: type system, expressions, statements, conversions | **Language source of truth** |
| [design/philosophy-and-evolution.md](./design/philosophy-and-evolution.md) | Matum design philosophy and evolution timeline (Draft) | Philosophy |
| [design/special-syntax.md](./design/special-syntax.md) | Special syntax quick reference mapped to positive/negative tests | Reference (derived from source) |
| [design/architecture.md](./design/architecture.md) | Module system, library search path, internal architecture | **Module/architecture source of truth** |
| [design/next-gen-architecture.md](./design/next-gen-architecture.md) | Next-gen OS/BIOS/UEFI architecture blueprint (Draft) | **Draft** |
| [design/memory.md](./design/memory.md) | Memory model and allocation strategy | Design |
| [design/pointer-and-reference-design.md](./design/pointer-and-reference-design.md) | Pointer/reference draft (dual-track, slices, `unsafe`; mirror: `docs/zh-Hans/design/`) | **Draft** |
| [design/module-design-deprecated.md](./design/module-design-deprecated.md) | Legacy module draft (`require`, superseded by ADR-0016) | **Deprecated** |
| [implementation/compiler-internals.md](./implementation/compiler-internals.md) | Compiler internals (split from `design/architecture.md`) | Implementation |
| [implementation/tac-ir-codegen.md](./implementation/tac-ir-codegen.md) | TAC IR and codegen implementation notes | Implementation |
| [implementation/memory-implementation.md](./implementation/memory-implementation.md) | Memory implementation details | Implementation |

`design/*.html` and `implementation/*.html` are legacy HTML copies written before 2026-10, demoted per ADR-0011 (`status: Deprecated`); they are **not sources of truth and are no longer updated**. [index.html](./index.html) serves only as a navigation page.

## 4. Frontmatter Specification

Every `docs/**/*.md` and root `AGENTS.md` must begin with (enforced by `tools/check_docs.py`):

```yaml
---
title: Document Title        # required, human-readable
doc_id: REQ                  # required, globally unique; ADRs use adr_id: ADR-0001
version: 0.1                 # required, major.minor; substantive edits bump +0.1
status: Accepted             # required; Draft | Accepted | Deprecated (ADRs also allow Proposed | Superseded | Rejected)
owner: funnyddq              # required
last_reviewed: 2026-11-17    # required, YYYY-MM-DD, updated on bump
source_of_truth: true        # required; true = authoritative, false = derived/reference/mirror
---
```

Conventions:

- `doc_id` uses uppercase short names without reuse: `CHARTER` `GLOSSARY` `REQ` `TECHSEL` `HLD` `LLD` `TRACE` `SEC` `OPS` `ROADMAP` `STATUS` `RISKS` `SOURCES` `INDEX`; topic docs derive from filename.
- Only `source_of_truth: true` documents may be listed in `charter.md` §6; adding one is an L2 change.
- Versioning rules and state machine: `process/document-versioning.md`; gate: `tools/doc_version.py`.

## 5. Registering a New Document

1. Choose location: core / `adr/` / `plan/` / `process/` / `design/` / `implementation/` / `reference/`.
2. Add frontmatter with `version: 0.1` and today's `last_reviewed`. **Default to English as the single source of truth** (optional Chinese mirrors go under `docs/zh-Hans/` at matching relative paths and are exempt from version bumps).
3. Add a link row to the appropriate table in **this file** (otherwise `check_docs.py` reports unregistered).
4. If introducing a new ID family (e.g., `GAP-xx`), update `tools/check_docs.py` and run `--selftest`.
5. Run `python tools/check_docs.py` and `python tools/doc_version.py --check`.
6. Record the new doc and rationale in the current `.ai/sessions/` handoff.

## 6. Unregistered Area

`docs/requirements/` is an empty legacy directory (all requirements live in `requirements.md`). Do not place files there without registering rules in this index first.
