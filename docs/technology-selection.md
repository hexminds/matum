---
title: Matum Technology Selection
doc_id: TECH
version: 0.27
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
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
| Bootstrap I/O | `matumc` multi-module via `std.sys` | File-only / stdin-only | Achieves CRT-free cross-platform self-hosting (`ADR-0021`, `ADR-0055`) |
| Test orchestration | Pure Python 3 concurrent runner (`tools/test.py` + `tests/*/test.py` + `meta.json`) + optional JSON/HTML report | CTest / Pester / PowerShell / pytest | `TC-0182` removed PowerShell; CTest lacks compile-run-stdout ergonomics; Pester/pytest add external deps |
| Doc gates | Python stdlib scripts | Node / PowerShell scripts | Node pulls npm; PowerShell has UTF-8/YAML pitfalls (`ADR-0010`) |
| Doc rendering | Markdown source, local HTML generator | Hand-maintained HTML / static-site framework | Hand-maintained HTML drifts; frameworks add deps (`ADR-0011`) |
| Code organization (`ADR-0016`) | Four layers: Package / Module / Namespace / Symbol | Keep `ADR-0005` file-level modules | T-16 ①–⑤ closed; `module` keyword retired (`TC-0254`) |
| Linker (all platforms) | Sibling `tatum-link` (Windows `win64` / Linux `elf64` / macOS `macho64`; Windows also supports `link.exe`) | `link.exe`-only / custom linker | Custom violates `I-04`/`ADR-0006`; `ADR-0021`/`0054` strip CRT dependencies |
| Resource destruction (`ADR-0059`) | **C1 two-tier model**: POD drops at scope exit + `linear` resources explicitly consumed (`defer`/`errdefer`), no implicit `Drop` | Affine + implicit `Drop` / strict linear for all / C2 three-tier hybrid | Implicit `Drop` conflicts with explicit `Allocator`, cannot return `Result`, and needs drop flags; all-linear is unusable for scalars (§7) |
| Memory access & borrowing (`ADR-0060`) | **B1 non-escaping second-class refs + XOR mutability (Polonius-lite) + V1 built-in views + R1 implicit return-borrow binding** | No borrow check (Zig) / `'a` lifetimes (Rust) / unchecked slices / forbid returning refs | No check misses realloc UAF & loses `noalias`; `'a` requires global solver; unchecked slices dangle; forbidding returns hurts ergonomics (§7) |
| Allocation & global state | **A1 explicit `Allocator` + 4-tier pyramid (Arena-1/2) + N1 `NonBlockingAllocator` (N-B) + G1–G3 global isolation + `MaybeUninit(T)`** | Implicit global heap (`new`/`delete`) / runtime `AllocFlags` / safe bare mutable globals | Implicit heap splits stdlib; runtime flags miss IRQ deadlocks at compile time (`ADR-0060`–`0064`) |
| Product version identity & build inputs (`ADR-0082`) | **Manual release bump + every git build carries `+g<rev12>[.dirty]`; identity injected through `--build-define` / `build_const("KEY")`; one format across matum/tatum/atalanta** | Auto `X.Y.(Z+1)-dev.<n>` counter / per-commit PATCH bump; generated `version.mtm` source / sidecar JSON | Dev counters need tags and full history and yield environment-dependent strings; per-commit bump erases MINOR semantics; generated source dirties the tree; sidecar loses identity when a binary is copied (§10) |
| Interrupt & SMP compiler boundary (`ADR-0083`) | **1A minimal safe `#[interrupt]` (no-error-code, 0-arg, `void`/`()`/`never`, GP-only, `cld`) + 2A zero-magic SMP contract** | Auto `fxsave64`/`xsave` + `#[interrupt(error_code)]`; leave unconstrained; compiler-managed `#[per_cpu]` / locks / `swapgs` | `fxsave64` `#UD`s in early boot & bloats frames 512B+; `xsave` is CPUID-sized; `volatile`/`cli` are not SMP locks; implicit `swapgs` crashes ring 0→0 (§11) |
| CPU feature gating, scalar bit ops & SIMD (`ADR-0084`, `CM-16`) | **1B fine-grained `--target-feature=+feat,-feat` + 2A compile-time-only `popcnt`/`tzcnt`/`lzcnt` (zero runtime overhead) + 3C SSA auto-vectorization + 4A dual-frontend S1→S3** | 1A psABI presets (`-march=x86-64*`); 1C default `v3`/`-march=native`; 2B hard compile error without feature; 3A explicit `f64x4`/`f32x8` types; 3B inline-asm wrappers; 4B C11-only | User chose maximum fine-grained control (1B), zero runtime `cpuid`/dispatch overhead with portable compile-time fallbacks (2A), automatic vectorization for scalar loops (3C), and dual-frontend phased parity (4A); `native` violates `I-05`, default `v3` `#UD`s early boot (§12) |

## 3. Runtime and Build Dependencies

| Component | Version | Purpose | Effect if Missing |
| --- | --- | --- | --- |
| MSVC (`cl`; optional `ml64`/`link`) | VS 2022+ (tested VS 18, MSVC 14.51/14.52) | Build C11 `matumc.exe` on Windows | Cannot build C11 frontend on Windows |
| Windows SDK | 10.0.26100 tested | `rc`/`mt`, link libs | CMake configure or link fails |
| CMake + Ninja | CMake ≥ 3.21 (tested 4.3.1-msvc1) | Build `matumc[.exe]` (`build/debug\|release/`) | Manual compiler invocation only |
| `tatum` / `tatum-link` (sibling repo) | Auto-detected by `tools/env_config.py` | Default assembler/linker on Win/Linux/macOS & `matumc` bootstrap | Cannot link default Tatum targets or run `matumc` bootstrap |
| Python | ≥ 3.10 (Win 3.13 / macOS 3.10.0 tested) | Build, test, bootstrap, and doc gates (`tools/*.py`, PEP 604 `X \| None`) | Python tool entries fail (see [process/build-environment-requirements.md](./process/build-environment-requirements.md) §2) |
| Node.js (optional) | ≥ 18 (tested 22) | Legacy `tests/scripts/gen_html.js` HTML report only | Does not affect builds or tests |

## 4. Dependency Inventory

- **Compiler binary**: zero third-party libraries. Links only `advapi32` (Windows registry API in platform layer) plus default system libs.
- **Tests & gates**: pure Python 3 stdlib (`pathlib`, `re`, `json`, `subprocess`, `argparse`, `concurrent.futures`); optional `gen_html.js` uses Node built-ins.
- **Generated artifacts**: `build/debug|release/matumc-stage0[.exe]`, `bootstrap/matumc-stage{1,2,3}[.exe]`, `bootstrap/matumc[.exe]`, `tests/test_reports/{results.json,report.html}`, `docs/site/**`.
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

## 10. Product Version Identity and Build-Input Injection (`ADR-0082`, `FR-38`, `TC-0366`)

> Normative contract, invariants, and rejected alternatives live in [adr/0082-build-input-constants-and-version-identity.md](./adr/0082-build-input-constants-and-version-identity.md). This section preserves the full background knowledge, concrete examples, and comparison tables behind the selection.

### 10.1 Background: why a version-managed toolchain needs two numbers

Version metadata answers three separate questions, and conflating them is the root cause of "every build says 0.1.0":

1. **What does this artifact promise?** → the *release number* (`MAJOR.MINOR.PATCH`), a human semantic decision committed in source.
2. **Which exact source produced this binary?** → the *build identity* (VCS revision plus dirty state), which can only come from version-control state at build time.
3. **Is this an official release?** → a *tag* on a clean commit, not something the version string can decide by itself.

**SemVer 2.0.0 rules that shape the design:**

| Rule | Consequence for Matum |
| --- | --- |
| Format `MAJOR.MINOR.PATCH[-prerelease][+build]` | `0.2.0+g027c9947049f` is a valid SemVer 2.0.0 version |
| Build metadata (`+...`) is ignored in precedence | `0.2.0+gAAA` and `0.2.0+gBBB` compare equal; `+g<sha>` identifies a commit but cannot order two dev builds |
| Prerelease sorts below the same `X.Y.Z`; dot segments compare numerically | `0.2.1-dev.2 < 0.2.1-dev.10 < 0.2.1 < 0.3.0` (the comparison rule a dev-counter scheme would rely on) |
| Under `0.x`, anything may change | Pre-1.0 convention: breaking/language/CLI/package-contract changes bump MINOR, fixes/tests/tooling bump PATCH |
| Matum package parser rejects `+build` (`src/pkg/semver.c:19`, `ERR_BUILD`) and accepts `-prerelease` | `compiler/matum.toml` `version` (package identity, `src/pkg/depclosure.c`) stays pure `X.Y.Z`; `+g<sha>` lives only in `--version` stdout |

**Release number vs build identity — why the hash cannot be written into source:**

- A commit's SHA is computed over the commit content. Writing that SHA into a source file changes the content, hence the SHA (self-reference). The release number can be committed *before* the commit; the SHA can only be read *after* the commit exists, at build time.
- Hashing the binary itself is circular (the hash is part of the binary).
- A timestamp, hostname, path, or environment variable would make output depend on the machine (`NFR-01` / `I-05` violation) and cannot distinguish two builds on the same day.
- Industry practice: Rust `rustc 1.75.0 (82e1608df 2023-12-21)` (release + commit), Go 1.18+ embeds `vcs.revision` + `vcs.modified`, Linux appends `+` to locally modified trees, container references pin `tag@sha256`. Matum adopts the same separation with the SemVer build-metadata slot: `+g<rev12>` and `.dirty`.
- Reading the revision: `git rev-parse HEAD` truncated to 12 lowercase hex characters by our own code (not `--short`, whose length follows `core.abbrev`); dirty from non-empty `git status --porcelain`; without `.git`, omit `+g...` instead of inventing an identity.
- **Matum-specific constraints**: two frontends (C11 `matumc-stage0` and self-hosted `matumc`) must agree byte-for-byte; `.mtm` source has no compile-time environment/file access (`ADR-0075` pure `comptime`); `ADR-0056` rejected user-defined `--cfg` flags because they extend compile inputs; the bootstrap fixed point requires `matumc-stage2 == matumc-stage3`; `tools/build.py:275-280` re-runs CMake configure only when `CMakeCache.txt` is missing, so a configure-time-only stamp goes stale on incremental builds.

### 10.2 State before the change (measured 2027-01-02)

| Location | State |
| --- | --- |
| `CMakeLists.txt:5,68` | `project(matumc VERSION 0.1.0)` → `MATUM_VERSION` compile definition |
| `src/main.c:1031-1035` | `matumc-stage0 --version` prints `matumc 0.1.0`, with a hardcoded fallback literal |
| `bootstrap/matumc.exe --version` | `unknown option: --version`, exit 1 (self-hosted driver has only `--help/-h`) |
| `src/main.c:210`, `compiler/src/driver.mtm:2197` | Both `--help` banners still print `matum compiler v0.0.1` |
| `compiler/matum.toml:4` | `version = "0.1.0"` (third literal) |
| `CHANGELOG.md` / git | `[0.1.0] - 2026-12-26` at `cf02450`, `[Unreleased]` section, `git tag -l` empty, 299 commits to HEAD `027c9947049f` |

### 10.3 Decision point 1: how the release number advances

Timeline using the real repository state (baseline `cf02450` = 0.1.0, HEAD `027c9947049f` = 299 commits later; this feature would release as `0.2.0` under the pre-1.0 MINOR rule):

| Build point | A: bump at release | B: auto dev counter | C: bump PATCH per commit |
| --- | --- | --- | --- |
| Baseline `cf02450`, tagged `v0.1.0`, clean | `0.1.0+gcf02450` | `0.1.0+gcf02450` | `0.1.0` |
| First commit after baseline | `0.1.0+g<sha>` | `0.1.1-dev.1+g<sha>` | `0.1.1` |
| Current HEAD (299th commit) | `0.1.0+g027c9947049f` | `0.1.1-dev.299+g027c9947049f` | `0.1.299` |
| Release commit (version set to 0.2.0, tagged `v0.2.0`) | `0.2.0+g<sha>` | `0.2.0+g<sha>` | `0.1.300` (MINOR meaning lost) |
| Build with uncommitted edits | `0.1.0+g<sha>.dirty` | `0.1.1-dev.299+g<sha>.dirty` | same + `.dirty` |

| Option | Pros | Cons |
| --- | --- | --- |
| **A: manual bump at release, always `+g<rev12>[.dirty]`** | Needs only HEAD + worktree; works in shallow CI clones (`fetch-depth: 1`, the current CI default); release number stable between releases; matches the documented source of truth (`docs/process/document-versioning.md:36`); `+g...` is ignored by SemVer precedence so `>=` gates are not fooled; one format for three repos | The string alone cannot tell the release build apart from a later commit on the same number (compare sha against tag); depends on release discipline; a missed bump is caught only by the gate |
| **B: auto `X.Y.(Z+1)-dev.<n>+g<rev12>`** | Self-describing: `-dev.N` marks unreleased builds; SemVer ordering meaningful (`dev.2 < dev.10 < release`); downstream can gate "release only" without tag lookup | Needs tags + full history (no tags exist; every build CI job is shallow and would need `fetch-depth: 0`); same commit yields different strings in full clone vs shallow clone/tarball, contradicting `NFR-01` expectations; the PATCH digit is a guess (HEAD should become `0.2.0`, would print `0.1.1-dev.299`); manifest and binary versions lose prefix containment; cost triples across repos |
| **C: bump PATCH per commit** | Total order in the number itself; no tag or history needed | 299 commits become `0.1.299`, erasing MINOR semantics; three version literals edited per commit, merge conflicts and colliding numbers across branches; still needs the sha to identify the commit |

| Dimension | A | B | C |
| --- | --- | --- | --- |
| String alone separates release vs development | No (tag needed) | Yes | Yes |
| No tag/history dependency | Yes | No | Yes |
| Same commit → same string in every environment | Yes | No (shallow/tarball degrade) | Yes |
| Correct SemVer ordering | Yes (metadata ignored) | Yes | Yes (semantics distorted) |
| Release number is predictable | Yes (human decision) | No (PATCH digit is a guess) | No |
| Three-repo adoption cost | Low | High ×3 | Medium ×3 with merge noise |
| Version and manifest prefix agree | Yes, natively | Needs extra rule | Yes |

**Selected: A.** It already satisfies linearity, comparability, and commit-level traceability (`X.Y.Z` + sha); B buys only self-description of prerelease at the cost of tag discipline, clone-depth divergence, and patch-digit guessing, multiplied by three repos. A is upgradeable: adding `-dev.N` later inserts a prerelease segment before `+` without breaking the format or parsers.

### 10.4 Decision point 2: how identity reaches the self-hosted compiler

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| 1: stamp generates `compiler/src/version.mtm` (gitignored) + C header | No language change | Generated file inside `compiler/src/`; a forgotten gitignore entry or interrupted stamp dirties the tree and flips `.dirty`; bare `--manifest` compile requires a pre-existing file; hand edits overwritten | Rejected |
| 2: source holds release number; sha in `bootstrap/matumc.build.json` sidecar | Zero generated source | Copying the binary loses identity for CI artifacts, installers, and hand-copied tools; `--version` cannot show sha; original pain remains | Rejected |
| 3: language-level build-input injection (`--build-define NAME=VALUE` + `build_const("KEY")`) | One formal mechanism for all build-derived strings; nothing generated in source tree; explicit deterministic compile input; both frontends share one contract; user programs can embed their own identity; removes the dirty loop | L3 language + CLI change in both frontends; extends the `NFR-01` input definition; new reserved word; every bootstrap stage must receive identical flags | **Selected** |

### 10.5 Decision point 3: matum only or one three-repo contract

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: matum only | Smallest scope | Mixed formats in cross-repo logs (`matumc 0.2.0+g...` beside `tatum 0.1.0`); no single parser; triage stays ambiguous | Rejected |
| B: one format, matum lands first, then handoff notes to `tatum` and `atalanta` `.ai/inbox/` | Consistent `<tool> <X.Y.Z>[+g<rev12>][.dirty]` across all user-facing binaries; other repos stay read-only here; they can adopt with the same rules | Their implementation and verification are outside this repo's gates | **Selected** |

### 10.6 Adopted scheme and examples

- **Format**: `matumc <X.Y.Z>+g<rev12>[.dirty]` (no-git build: `matumc <X.Y.Z>`); one stdout line, exit 0, empty stderr, `-V` ≡ `--version`.
- **Language**: `build_const("KEY")` takes a string-literal key and yields the injected UTF-8 value, lowered exactly like an equal string literal (hosted `String`; `str`-expected or freestanding zero-heap `.rdata`; injected bytes never re-lexed). Limits: name `[A-Za-z_][A-Za-z0-9_]*` ≤ 64 bytes, value ≤ 256 bytes valid UTF-8 without control bytes, ≤ 64 defines, duplicates rejected; unknown key is a compile error with verbatim dual-frontend diagnostics.
- **Compiler self-build**: `tools/version.py` computes the stamp from `CMakeLists.txt` + git; `tools/build.py` refreshes the generated header under `build/` every build; `tools/bootstrap.py` passes the same triple as `--build-define` to every stage, preserving `matumc-stage2 == matumc-stage3`.
- **Guardrails**: (1) `tools/version.py --check` aligns `CMakeLists.txt` / `compiler/matum.toml` / `CHANGELOG.md` (and requires declared version == tag when HEAD is tagged `vX.Y.Z`); (2) release procedure in `docs/operations.md`; (3) three-repo format contract with handoff notes after matum verification.

```matum
// app.mtm — built with:
//   matumc --build-define APP_REV=027c9947049f --build-define APP_CHANNEL=nightly app.mtm -o app.exe
import "std";

function main(): i32 {
    println(build_const("APP_REV"));      // 027c9947049f
    println(build_const("APP_CHANNEL"));  // nightly
    return 0;
}
```

```text
$ matumc --version            # clean tree at tag v0.2.0
matumc 0.2.0+g<c330 sha12>
$ matumc --version            # dirty worktree
matumc 0.2.0+g<c333 sha12>.dirty
$ matumc --build-define APP_REV app.mtm
error: malformed --build-define 'APP_REV' (expected NAME=VALUE)
```

## 11. `#[naked]` / `#[interrupt]` and SMP Constraints (`ADR-0083`, `CM-22`)

Approved 2027-01-02 (**Decision 1 Option A + Decision 2 Option A**), implemented in `TC-0373` (`5685196`), extending `ADR-0023`.

### 11.1 Background & Problem

`matum` ships `#[naked]` and `#[interrupt]` on both frontends (`src/parser.c`, `src/backend/x64_ir.c`, `compiler/src/parser.mtm`, `compiler/src/codegen_x64.mtm`). After `TC-0359` (`BUG-168`) restored saving/restoring all 14 general-purpose registers (`rax`–`r15`), auditing the live code before multi-core (SMP) kernel bring-up exposed six contract gaps:

1. **Missing parameter check & incomplete return-type check on `#[interrupt]`**: both parsers checked only `void` return and allowed arbitrary parameters (silently reading arbitrary interrupted registers as arguments) and did not permit `()` or `never`.
2. **Error-code exception layout vs `iretq` (Intel SDM Vol. 3A §6.14.2)**: on x86-64 entry, the CPU aligns `RSP` to 16 bytes (`rsp &= ~0xF`) and pushes **5 qwords** (`SS, RSP, RFLAGS, CS, RIP`, 40B → `rsp % 16 == 8`) for normal interrupts, or **6 qwords** (adding `error_code`, 48B → `rsp % 16 == 0`) for `#DF`/`#TS`/`#NP`/`#SS`/`#GP`/`#PF`/`#AC`/`#CP`. Pushing 14 GP regs (112B) + `push rbp` (8B) yields `rsp % 16 == 0` **only** for the no-error-code case; `iretq` pops `{RIP..SS}`, so an unpopped `error_code` is interpreted as `RIP` and crashes immediately.
3. **Direction Flag (`RFLAGS.DF`, bit 10)**: interrupted code may have executed `std; rep movsb` (e.g. backward `memmove`). System V and Win64 ABIs require `DF == 0` on function entry; without `cld`, copy loops inside an ISR walk *backward* and corrupt memory. `iretq` restores `RFLAGS`, preserving the caller's original `DF`.
4. **Vector / FPU state (`SSE`, `MMX`, `x87`, `AVX`)**: saving GP registers does not save `xmm0`–`xmm15`, `mxcsr`, or `x87`.
5. **No compiler-level SMP contract**: `volatile` (`ADR-0024`), `cli`/`sti`, hidden compiler scratch globals, and `swapgs` boundaries were undocumented.
6. **`#[naked]` body parity**: confirmed during `TC-0373` that both parsers already enforce `naked function body may only contain asm blocks` (now locked by `freestanding/naked_rejects_non_asm_stmt`).

### 11.2 Why OS Kernels Disable SSE and MMX

Production kernels (Linux, Rust/Zig OS kernels, most OSDev kernels) typically compile with `-mno-sse -mno-mmx -mno-avx -msoft-float` for five concrete hardware/engineering reasons:

1. **Avoid saving 512–2,688+ bytes on every syscall/IRQ**: 16 GP registers are 128B; `fxsave64` requires a **512B** 16-byte-aligned buffer (`xmm0`–`xmm15` + `mxcsr` + `x87`), and `xsave` requires **832–2,688+ B** (size determined dynamically via `CPUID.(EAX=0x0D, ECX=0):EBX`). If kernel code never touches vector registers, user-space FPU/SSE state stays untouched across syscalls/IRQs and only needs saving/restoring during user-thread context switches.
2. **Prevent `#UD` during early boot**: right after entering long mode, `CR4.OSFXSR` / `CR4.OSXMMEXCPT` may still be 0 (or `CR0.EM`/`CR0.TS` set); executing `movaps`/`movdqa` before SSE initialization triggers `#UD` → `#DF` → triple fault.
3. **Stop implicit compiler vectorization**: even with zero `float`/`double` source code, optimizing compilers emit `movups`/`movdqu` for `memcpy`, `memset`, and struct copies/zero-initialization unless explicitly disabled.
4. **Protect tiny interrupt/IST stacks**: IST and kernel stacks are often 4 KB–16 KB; pushing a 512B–2 KB vector frame per nested interrupt risks stack overflow.
5. **Opt-in SIMD only where needed**: rare kernel hot paths (RAID6 XOR, AES-NI, accelerated copies) bracket vector use explicitly:

```c
// Typical Linux kernel pattern for rare SIMD use inside kernel code
kernel_fpu_begin();   // disable preemption + save current FPU/SSE state
// ... run controlled SSE/AVX routine ...
kernel_fpu_end();     // restore state + re-enable preemption
```

### 11.3 Decision 1: `#[interrupt]` Scope (Error Codes, `cld`, Vector State)

#### Industry Practice (Mainstream Systems Languages)

| Language | Mechanism | Error-code exceptions | Auto `fxsave64`/`xsave`? | Typical production kernel usage |
| --- | --- | --- | --- | --- |
| **C/C++** (GCC/Clang) | `__attribute__((interrupt))` | Yes (2nd arg `error_code`; compiler emits `add rsp, 8` before `iretq`) | **No** (requires `-mgeneral-regs-only`) | Linux (`entry_64.S`) and most production kernels still use asm stubs + plain C functions |
| **Rust** | `extern "x86-interrupt"` (nightly) | Yes (2nd arg `error_code: u64`) | **No** (kernel target sets `-sse,-mmx,+soft-float`) | Tutorials use it; Redox/Asterinas/Rust-for-Linux largely use asm stubs + `extern "C"` |
| **Zig** | `callconv(.{ .x86_64_interrupt = .{} })` | Yes (via LLVM) | **No** (target disables SSE or stub saves it) | Commonly uses asm stubs for `#PF`/`#GP`/`swapgs` |

No mainstream systems language emits automatic `fxsave64`/`xsave` in interrupt prologues.

#### Alternatives Comparison

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **A: Minimal safe contract** (strictly no-error-code, 0-arg, `void`/`()`/`never`, GP-only `rax`–`r15`, emits `cld`) | Smallest dual-frontend change; guaranteed `rsp % 16 == 0` after `push rbp`; no `#UD` in early boot; no 512B+ frame bloat; matches production kernel practice | Error-code exceptions (`#PF`/`#GP`/`#DF`) use a small `#[naked]` / `tatum` `isr_common_stub`; SSE use inside ISRs requires caller discipline | **Selected** |
| **B: Full auto interrupt ABI** (`#[interrupt(error_code)]` + automatic `fxsave64`/`xsave`) | Allows writing `#PF`/`#GP` handlers and FP ISRs directly without stubs | `fxsave64` `#UD`s when `CR4.OSFXSR == 0`; `xsave` buffer size is runtime-dependent via `CPUID`; high C11 + L2 complexity with no blocking demand | Rejected (revisit if needed) |
| **C: Leave unconstrained** (previous state) | Zero work | Leaves silent dirty-register reads, `DF = 1` memory corruption, and missing `()`/`never` support | Rejected |

### 11.4 Decision 2: Compiler-Level SMP & Per-CPU Contract

#### Industry Practice (Mainstream Systems Languages)

| Language | Does `volatile` sync CPUs? | `cli`/`sti` or kernel locks | `swapgs` / per-CPU storage |
| --- | --- | --- | --- |
| **C / C++** | **No** (MMIO/signal only) | Explicit `stdatomic.h` / `<atomic>` `memory_order_*` | Kernel-managed linker sections + inline asm (`gs:` / `swapgs`) |
| **Rust** | **No** (`read_volatile` has no SMP order) | Explicit `core::sync::atomic` `Ordering::*`; `SpinLock`/`IrqGuard` in libs | Kernel-managed `unsafe` + `asm!` |
| **Zig** | **No** (`@volatile` is MMIO only) | Explicit `@atomicLoad`/`@atomicStore` | Kernel-managed inline asm |

(User-space managed runtimes like Go hide scheduling behind a GC runtime and are not applicable to bare-metal kernels.) All systems languages are 100% unanimous on **Option A**.

#### Alternatives Comparison

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **A: Zero-magic SMP contract** (no hidden global mutable scratch state; `volatile` ≠ SMP ordering; `cli` is local-CPU only; no implicit `swapgs`/`gs:`) | Simple, deterministic, OS-layout-independent; prevents hidden cross-core races and ring 0→0 `swapgs` crashes; matches C/C++/Rust/Zig | Kernel writes explicit `per_cpu`, `SpinLock`, and `IrqGuard` helpers | **Selected** |
| **B: Built-in `#[per_cpu]` / compiler-managed locks** | Slightly less kernel boilerplate | Couples IR/backend to OS-specific GS/FS/TLS ABI and layout; far beyond `CM-22` scope | Rejected |

### 11.5 Detailed Illustrations and Code Examples

#### Stack Frame Alignment: No-Error-Code vs Error-Code

```text
No-error-code entry (e.g. IRQ0 timer)        Error-code entry (e.g. #PF vector 14)
-------------------------------------        -------------------------------------
[+40] old SS       (CPU aligned RSP to 16)   [+48] old SS       (CPU aligned RSP to 16)
[+32] old RSP                                [+40] old RSP
[+24] old RFLAGS                             [+32] old RFLAGS
[+16] old CS                                 [+24] old CS
[ +8] old RIP      <-- rsp % 16 == 8         [+16] old RIP
      push rax..r15 (112B)                   [ +8] error_code   <-- rsp % 16 == 0
      cld           (DF = 0)                       push rax..r15 (112B)
      push rbp      (8B)                           push rbp      (8B)
      --> rsp % 16 == 0 (call-safe!)               --> rsp % 16 == 8 (MISALIGNED!)
      iretq pops {RIP..SS} cleanly                 iretq pops error_code AS RIP -> CRASH
```

#### Positive Examples

```matum
// Valid no-error-code #[interrupt] handler (x64 freestanding)
extern "C" function pic_send_eoi(irq: u8): void;

#[interrupt]
unsafe function irq0_timer_handler(): void {
    pic_send_eoi(0);
}
```

```matum
// Error-code exception handled via #[naked] stub (ADR-0023 pattern)
#[naked]
unsafe function page_fault_stub(): void {
    asm {
        "push 14"
        "jmp isr_common_stub"
    }
}
```

```text
// Ring-conditional swapgs belongs in the kernel entry stub, NEVER in compiler prologue:
isr_entry:
    test qword [rsp + 8], 3   ; saved CS.RPL (+16 if CPU pushed an error code)
    jz   .from_kernel         ; ring 0 -> ring 0: DO NOT swapgs!
    swapgs                    ; ring 3 -> ring 0: switch to kernel per-CPU GS base
.from_kernel:
    ...
```

```matum
// SMP-safe producer: Release/Acquire orders payload before ready across cores (ADR-0063)
unsafe function producer_ok(payload: pointer(u64), ready: pointer(u64)): void {
    atomic_store(payload, 42, Ordering::Relaxed);
    atomic_store(ready, 1, Ordering::Release);
}
```

#### Negative Examples (Rejected or Incorrect)

```matum
// 1. Missing unsafe
#[interrupt]
function bad_safe_isr(): void {}
// error: '#[interrupt]' function must be declared 'unsafe function'

// 2. Parameter forbidden (reads arbitrary interrupted register)
#[interrupt]
unsafe function bad_param_isr(code: u64): void {}
// error: '#[interrupt]' function must take no parameters and return void, (), or never

// 3. Non-void/unit/never return forbidden
#[interrupt]
unsafe function bad_ret_isr(): i32 {
    return 0;
}
// error: '#[interrupt]' function must take no parameters and return void, (), or never

// 4. Non-asm statement inside #[naked] body (rejected on BOTH frontends)
#[naked]
unsafe function bad_naked_body(): void {
    let x: i32 = 1;
}
// error: naked function body may only contain asm blocks

// 5. WRONG (SMP race): volatile does NOT publish 'payload' before 'ready' across cores
unsafe function producer_bad(payload: pointer(u64), ready: pointer(u64)): void {
    volatile_write(payload, 42);
    volatile_write(ready, 1);  // Other CPU may observe ready==1 with stale payload!
}

// 6. WRONG (local-only): cli does NOT stop CPU 1 from entering the same critical section
unsafe function enqueue_bad(): void {
    asm { "cli" }
    // ... mutate shared_queue ...
    asm { "sti" }  // Also clobbers caller's IF if interrupts were already disabled!
}
// Conceptual kernel fix: pushfq; cli -> atomic SpinLock acquire -> mutate -> release -> popfq
```

## 12. CPU Feature Gating (`--target-feature`), Modern Scalar Ops, and SSA Auto-Vectorization (`ADR-0084`, `CM-16`)

### 12.1 Background and Problem

1. **Scalar floating-point ceiling (`benchmarks/pi`).** After `CM-19` (`TC-0317`), `l2_stage3 -O1` already keeps all 7 FP locals resident in `xmm6`–`xmm12` with zero stack-slot accesses inside the hot loop, yet still measures `959.98ms` compared with C `/O2` (`88.40ms`) and Rust `-O3` (`89.77ms`). Closing the remaining ~10× gap requires breaking serial FP dependency chains and utilizing packed SIMD / FMA instructions (`vaddpd`, `vdivpd`, `vfmadd213pd`).
2. **Kernel bit-manipulation ergonomics (`atalanta`).** Physical memory manager (PMM) bitmaps, scheduler runqueues, and capability masks routinely need `popcnt` (count set bits), `tzcnt` (find lowest set bit), and `lzcnt` (find highest set bit). Without compiler intrinsics, users fall back to branchy software loops or inline `asm { ... }`.
3. **Why new instructions cannot be enabled unconditionally:**
   - **Older CPUs and minimal VMs:** unconditionally emitting `popcnt` or AVX2 crashes on CPUs lacking those `CPUID` bits.
   - **Early-boot freestanding kernels (`--target=x64-freestanding`):** executing any VEX/AVX `v*` instruction before `CR4.OSXSAVE == 1` and `XCR0[2:1] == 0b11` triggers an immediate `#UD` (invalid opcode) trap.
   - **Build determinism (`I-05` / `NFR-01`):** host-sniffing `-march=native` / `+native` produces different binaries for the same source depending on the build machine, violating reproducible builds.
   - **Pre-BMI1 silent UB:** on older CPUs lacking BMI1/ABM, `tzcnt`/`lzcnt` decode as `rep bsf`/`rep bsr`, which return *undefined* values for input `0` instead of bit width `64`.
4. **Upstream assembler readiness (verified read-only).** Inspecting sibling `tatum` confirms `src/lang_cpu_tables.c` already defines `popcnt`, `bmi1`, `bmi2`, `fma`, and `avx2`, and `src/lang_insn_tables.c` already contains encoding entries for `popcnt`, `lzcnt`, `tzcnt` (r16/r32/r64), `vmovupd`, `vaddpd`, and `vfmadd132pd`/`vfmadd213pd` (AVX/AVX2 and AVX-512). No upstream assembler blocker is known for `CM-16`.

### 12.2 Quadrant Trade-Off Views

#### Quadrant 1 — Compatibility / Determinism vs Performance / Hardware Instruction Use

Vertical axis = **Compatibility & Safety** (older CPUs, early-boot kernels, reproducible builds); horizontal axis = **Performance & Modern Instruction Utilization**.

| | Lower Performance / Conservative | Higher Performance / Modern Instructions |
| --- | --- | --- |
| **High Compatibility / Deterministic** | **Quadrant II (prior status quo):** always emit baseline SSE2 only and write bit-manipulation loops by hand. Safe everywhere, but leaves hardware instructions unused. | **Quadrant I (baseline + opt-in + compile-time fallback):** keep default `x86-64` (`sse2`) safe; gate newer instructions explicitly with `--target-feature` and `#[cfg(target_feature = "...")]`; emit hardware `popcnt`/`tzcnt`/`lzcnt` when enabled and deterministic software fallback when disabled (**zero runtime `cpuid` dispatch**). |
| **Low Compatibility / Fragile** | **Quadrant IV (Option 2B):** calling `popcnt`/`tzcnt`/`lzcnt` without the feature flag is a hard compile error with no fallback. Forces `#[cfg]` boilerplate everywhere without speeding up defaults. | **Quadrant III (Option 1C):** default to `x86-64-v3` or allow `native` host sniffing. Fast on developer laptops, but `#UD`-crashes older CPUs / early-boot kernels and breaks `I-05` determinism. |

#### Quadrant 2 — Benefit / Expressiveness vs Implementation Complexity / Risk

Vertical axis = **Benefit / Expressiveness**; horizontal axis = **Implementation Complexity & Risk**.

| | Lower Complexity / Lower Risk | Higher Complexity / Higher Risk |
| --- | --- | --- |
| **High Benefit / Expressiveness** | **Quadrant I (Option 3A):** explicit fixed-width vector types/intrinsics (`f64x4`/`f32x8`) gated behind `+avx2`/`+fma`. Predictable and tightly scoped, but users must rewrite loops explicitly. | **Quadrant III (Option 3C — user-selected):** **SSA automatic loop vectorization**. Accelerates existing scalar loops without source rewrites, at higher complexity (trip-count, reduction, alias safety, tail loop; L2 retains scalar codegen per `ADR-0073` Option A unless Option B is triggered). |
| **Lower Benefit / Narrow** | **Quadrant II (Option 3B):** library-only inline `asm { ... }` wrappers. Zero compiler changes, but invisible to register allocation / constant folding and fragile across Win64 vs SysV ABIs. | **Quadrant IV (Option 1B — user-selected):** fine-grained `--target-feature=+avx2,+fma,-bmi2` toggles. Maximum per-feature flexibility, requiring a closed table with implication/contradiction checks to contain the dual-frontend test matrix. |

### 12.3 All Alternatives Considered (Decisions 1–4)

#### Decision 1 — CLI & Feature-Gating Surface

| Option | Description | Pros | Cons | Verdict |
| --- | --- | --- | --- | --- |
| **1A** | Standard x86-64 psABI presets: `-march=x86-64` (default SSE2), `-march=x86-64-v2` (adds `POPCNT`/SSE4.2), `-march=x86-64-v3` (adds AVX/AVX2/FMA/BMI1/BMI2/`LZCNT`), rejecting `native`, plus `#[cfg(target_feature = "...")]` | Small state space (3 presets); easy to audit; aligns with GCC/Clang psABI levels; preserves `I-05` determinism | Cannot enable a single isolated feature (e.g. `+popcnt` without `sse4.2`) | Rejected |
| **1B** | Fine-grained LLVM-style `--target-feature=+feat,-feat` (repeatable, comma-separated, explicit implication & contradiction checks, rejecting `native`) + `#[cfg(target_feature = "...")]` | Maximum control per instruction family; enables exact flags like `+popcnt` or `+avx2,+fma` for kernels and benchmarks | Larger validation/test matrix across both frontends; invalid combinations must be rejected explicitly (mitigated by a closed 9-feature table) | **Accepted (user decision `1B`)** |
| **1C** | Upgrade default target to `x86-64-v3` or allow `-march=native` / `+native` host sniffing | Zero-flag speedups on modern development machines | Breaks older CPUs / minimal VMs; triggers `#UD` in early-boot freestanding kernels; breaks `I-05` reproducible builds | Rejected |

#### Decision 2 — Modern Scalar Operations (`cmov*`, `popcnt`, `tzcnt`, `lzcnt`)

(`cmov*` is baseline `x86-64` and requires no feature flag.)

| Option | Description | Pros | Cons | Verdict |
| --- | --- | --- | --- | --- |
| **2A** | Explicit built-in intrinsics (`popcnt`, `tzcnt`, `lzcnt`) with **compile-time-only** dispatch: single hardware instruction when the feature is enabled, deterministic branchless SWAR fallback when disabled (preserving `tzcnt(0) == 64` / `lzcnt(0) == 64`); **zero runtime `cpuid` probes or indirect dispatch overhead**; opportunistic baseline `cmov*` at `-O1` | Zero runtime overhead; portable across all `--target-feature` combinations; eliminates pre-BMI1 `rep bsf`/`rep bsr` zero-input UB | Software fallback is slower than hardware when the feature is disabled; fallback and hardware paths must both be tested | **Accepted (user decision `2A`, compile-time only)** |
| **2B** | Hard compile error when calling `popcnt`/`tzcnt`/`lzcnt` without the corresponding `--target-feature` flag | Simpler compiler backend (no fallback codegen to maintain) | Forces callers to wrap every call site in `#[cfg(target_feature = "...")]`, hurting ergonomics in portable `core` code | Rejected |

#### Decision 3 — SIMD / Vectorization Strategy

| Option | Description | Pros | Cons | Verdict |
| --- | --- | --- | --- | --- |
| **3A** | Explicit fixed-width vector types/intrinsics (`f64x4`, `f32x8` with load/store/splat/add/sub/mul/div/fma/hadd) gated behind `+avx2`/`+fma` | Predictable codegen, bounded scope, unblocks manual kernel tuning immediately | Users must rewrite loops explicitly using vector types | Rejected |
| **3B** | Library-only inline `asm { ... }` wrappers in `core` | Zero compiler IR/type changes | Cannot participate in register allocation or constant folding; fragile across Win64 vs SysV ABIs | Rejected |
| **3C** | **SSA automatic loop vectorization** (C11 `src/ir/ssa.c` + backend lowering behind `+avx2`, optional `+fma`) | Accelerates existing scalar loops (e.g., `benchmarks/pi` and numeric kernels) without source rewrites | High compiler complexity (trip-count, reductions, alias proof, scalar tail loop); L2 lacks SSA (`ADR-0073`), so L2 emits equivalent scalar code unless Option B is later triggered | **Accepted (user decision `3C`)** |

#### Decision 4 — Dual-Frontend Scope & Phasing

| Option | Description | Pros | Cons | Verdict |
| --- | --- | --- | --- | --- |
| **4A** | Keep `I-06` dual-frontend parity across three incremental slices: **S1** (`--target-feature` CLI + validation + `#[cfg(target_feature = "...")]`), **S2** (`popcnt`/`tzcnt`/`lzcnt` compile-time hardware/fallback + `-O1` `cmov*`), **S3** (C11 SSA loop auto-vectorization behind `+avx2`/`+fma`; L2 keeps semantically identical scalar output per `ADR-0073` Option A) | Independently testable, reviewable, and reversible slices; keeps C11 and `matumc` in lockstep for user-facing flags, predicates, and semantics | More effort than C11-only; S3 auto-vectorization speedup applies to C11 SSA backend first | **Accepted (user decision `4A`)** |
| **4B** | Implement in C11 frontend only | Faster initial prototype | Violates `I-06` dual-frontend parity | Rejected |

### 12.4 Choice Summary & Rationale

Selected combination: **`1B + 2A (compile-time only, zero runtime cost) + 3C + 4A`** (`ADR-0084` Accepted, 2027-01-02):
- **`1B`** gives fine-grained control over individual x86-64 features (such as enabling only `+popcnt` without pulling in `sse4.2`) while keeping a closed 9-feature table and rejecting `native` so builds remain deterministic (`I-05`).
- **`2A` (compile-time only)** ensures portable bit-manipulation code with zero runtime burden — no `cpuid`, no global feature cache, and no indirect jump tables are ever emitted.
- **`3C`** targets automatic acceleration of existing scalar loops via the C11 SSA pipeline rather than forcing manual vector rewrites.
- **`4A`** preserves dual-frontend parity and keeps each slice small, verifiable, and reversible.

Canonical 9-feature table and implication closure (`S1`, implemented in `TC-0374`):

| Feature | Implies | Notes |
| --- | --- | --- |
| `sse2` | — | Always enabled on `x86-64` baseline; `-sse2` on x64 is rejected |
| `sse4.2` | `sse2` | SSE4.2 |
| `popcnt` | — | `POPCNT` instruction (`CPUID.01H:ECX.POPCNT`) |
| `bmi1` | — | `TZCNT`, `ANDN`, `BLSI`, `BLSR`, `BLSMSK` |
| `bmi2` | `bmi1` | `PDEP`, `PEXT`, `SHLX`/`SARX`/`SHRX` |
| `lzcnt` | — | `LZCNT` instruction (`ABM`) |
| `avx` | `sse4.2` | 256-bit VEX baseline (requires OS `CR4.OSXSAVE` + `XCR0[AVX]`) |
| `avx2` | `avx` | 256-bit integer/float AVX2 |
| `fma` | `avx` | FMA3 (`vfmadd*`) |

### 12.5 Complete Positive and Negative Examples

```sh
# Default: baseline x86-64 (sse2 only), identical to prior behavior
matumc app.mtm -o app.exe

# Fine-grained opt-in: enable only POPCNT, BMI1, and LZCNT (no AVX/SSE4.2)
matumc --target-feature=+popcnt,+bmi1,+lzcnt kernel.mtm -o kernel.obj

# Enable AVX2 + FMA (implicitly enables avx -> sse4.2 -> sse2)
matumc --target-feature=+avx2,+fma bench.mtm -o bench.exe

# Repeatable override for the same feature (last flag wins: popcnt is disabled)
matumc --target-feature=+popcnt --target-feature=-popcnt app.mtm -o app.exe

# Negative: host sniffing forbidden (I-05 determinism)
matumc --target-feature=+native app.mtm
# error: unknown target feature 'native'

# Negative: missing +/- prefix
matumc --target-feature=avx2 app.mtm
# error: invalid target feature specifier 'avx2' (expected +<feature> or -<feature>)

# Negative: contradictory implication
matumc --target-feature=+avx2,-avx app.mtm
# error: conflicting target feature flags: 'avx' is required by 'avx2'

# Negative: disabling baseline x86-64 feature
matumc --target-feature=-sse2 app.mtm
# error: cannot disable baseline target feature 'sse2' on x86-64
```

```matum
// Compile-time gating via #[cfg(target_feature = "...")] (S1, live after TC-0374)
#[cfg(target_feature = "popcnt")]
function has_hw_popcnt(): i32 {
    return 1;
}

#[cfg(not(target_feature = "popcnt"))]
function has_hw_popcnt(): i32 {
    return 0;
}

// Target behavior for S2 (compile-time only, zero runtime cpuid/dispatch):
//   Quadrant I (2A): single call site works everywhere; returns 64 when mask == 0.
//     --target-feature=+bmi1 -> emits single `tzcnt` instruction.
//     default flags          -> emits deterministic branchless SWAR fallback.
//   Quadrant III (1C): raw unguarded tzcnt on pre-BMI1 decodes as `rep bsf` (UB on 0).
//   Quadrant IV (2B): fails to compile without --target-feature=+bmi1.
function first_set_bit(mask: u64): u64 {
    return tzcnt(mask);
}

// Illustrative contrast for Decision 3 (saxpy4: a * x + y):
//   Quadrant I (3A, rejected): explicit f64x4_fma(va, vx, vy) behind +avx2/+fma.
//   Quadrant II (3B, rejected): hand-written inline asm across Win64/SysV ABIs.
//   Quadrant III (3C, accepted for S3): ordinary scalar loop auto-vectorized by C11 SSA
//     when compiled with -O1 --target-feature=+avx2 (and +fma if enabled).
```

### 12.6 Phasing & Current Status

- **S1 (`TC-0374`, Done — commit `5b60712`)**: `--target-feature=<list>` CLI parsing, implication closure, conflict/baseline/`native` validation, and `#[cfg(target_feature = "...")]` on both C11 and `matumc` frontends (`tests/cfg/test.py` `55/55` on both frontends).
- **S2 (Pending)**: `popcnt` / `tzcnt` / `lzcnt` compile-time-only hardware vs deterministic SWAR fallback, plus opportunistic `-O1` baseline `cmov*`.
- **S3 (Pending)**: C11 SSA automatic loop vectorization behind `+avx2` (optional `+fma`); L2 (`matumc`) preserves equivalent scalar semantics per `ADR-0073` Option A.
