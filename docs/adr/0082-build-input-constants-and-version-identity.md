---
title: Build-Input Constant Injection and Product Version Identity
adr_id: ADR-0082
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: false
---

# ADR-0082 Build-Input Constant Injection and Product Version Identity

## Status

`Accepted` (2027-01-02; user-approved three decisions: **Decision 1 Option A** — manual release bump with `+g<rev12>[.dirty]` on every git build; **Decision 2 Option 3** — formal language-level build-input injection; **Decision 3 Option B** — one three-repo format, landed in matum first, then five-section handoff notes to `tatum` and `atalanta`). Implementation is tracked by `TC-0366` and `FR-38`. Until `TC-0366` lands, `build_const(...)` and self-hosted `--version` are **not implemented** and must not be described as available (`I-07`).

## Background and Problem

1. **Product binaries cannot state which source revision they came from.**
   - The C11 seed compiler prints a hardcoded `matumc 0.1.0` (`src/main.c:1031-1035`; fallback literal duplicated outside `CMakeLists.txt:5,68` `project(matumc VERSION 0.1.0)`).
   - The self-hosted compiler has no `-V`/`--version` branch at all (`compiler/src/driver.mtm`; measured 2027-01-02: `bootstrap/matumc.exe --version` → `unknown option: --version`, exit 1).
   - Both `print_usage` banners still say `matum compiler v0.0.1` (`src/main.c:210`, `compiler/src/driver.mtm:2197`), contradicting `0.1.0`.
   - A third literal lives in `compiler/matum.toml:4` (`version = "0.1.0"`). `CHANGELOG.md` has `[0.1.0] - 2026-12-26` (`cf02450`) plus `[Unreleased]`; `git tag -l` is empty; `299` commits separate `cf02450` from HEAD `027c9947049f`.
   - Result: five unsynchronized literals and no commit-level identity; a copied binary or a cross-repo build log cannot be traced to source.

2. **Background knowledge that fixes the shape of the solution.**
   - **SemVer 2.0.0 format** is `MAJOR.MINOR.PATCH[-prerelease][+build]`. Build metadata is ignored in precedence (`0.2.0+gAAA` and `0.2.0+gBBB` compare equal); prerelease sorts below the same `X.Y.Z` (`0.2.1-dev.3 < 0.2.1`), and identifiers compare per dot segment with numeric segments compared numerically (`dev.2 < dev.10`). Under 0.x, anything may change.
   - **Matum's package SemVer parser rejects build metadata**: `src/pkg/semver.c:19` defines `ERR_BUILD = "build metadata ('+') is not supported"`, and `src/pkg/semver.h` documents strict `MAJOR.MINOR.PATCH[-prerelease]` parsing. Manifest `version` is package identity (`src/pkg/depclosure.c` D1/D4 compares manifest and resolved versions), so `compiler/matum.toml` must stay pure `X.Y.Z`.
   - **Release number and build identity are independent concepts**: the release number is a human semantic promise committed in source; build identity can only come from VCS state at build time, because a commit cannot contain its own hash (self-reference). Industry conventions: Rust `rustc 1.75.0 (82e1608df 2023-12-21)`, Go 1.18+ embeds `vcs.revision`/`vcs.modified`, the Linux kernel appends `+` for locally modified trees, container references pair `tag@sha256`. Hashing the binary itself is circular; embedding a timestamp, hostname, or path violates determinism (`NFR-01` / `I-05`).
   - **Hash inputs**: `git rev-parse HEAD` truncated to 12 lowercase hex characters by our own code (not `--short`, whose length follows `core.abbrev`); dirty from non-empty `git status --porcelain`; without `.git`, omit the `+g...` suffix instead of inventing one.
   - **No build-identity channel exists in the language**: `.mtm` source cannot read environment variables, files, or the clock (`ADR-0075` pure `comptime`); `ADR-0056` rejected custom `--cfg NAME` flags (its Option F) because "自定义旗标成为编译输入的一部分，需同步改包清单、构建缓存键与 `NFR-01` 输入定义"; `tools/build.py:275-280` re-runs CMake configure only when `CMakeCache.txt` is missing, so a configure-time-only stamp would go stale on incremental builds. A generated source file would be a second, easily dirtied mechanism.

3. **The defect is tri-repo, not matum-only.**
   - `tatum` and `atalanta` ship the same class of fixed version literals, and downstream diagnostics record tool paths rather than version strings. Cross-repo evidence (CI logs, doctor reports, issue reports) can only align binaries to commits if every tool prints the same format. Under `AGENTS.md` §0.11, other repos are read-only for this session; matum lands the format and emits handoff notes afterwards.

## Constraints

- `I-01` unidirectional pipeline; `I-02` `src/ir/` stays dialect-free; `I-03` semantic resolution once (key lookup completes before IR lowering, backends never inspect key names); `I-05` / `NFR-01` determinism; `I-06` tests with verbatim dual-frontend `compile_error`; `I-07` unimplemented features are not documented as existing; `I-08` one `+0.1` bump per edited controlled doc; `I-10` this `Accepted` ADR precedes implementation; `I-11` `FR-38` plus traceability row; `I-12` platform isolation (define parsing and formatting are platform-independent; git is called only by Python tooling).
- Package SemVer boundary: `compiler/matum.toml` `[package] version` stays `X.Y.Z`; `+g<rev12>` appears only in `--version` stdout.
- Bootstrap fixed point (`FR-23`, `ADR-0004`, `ADR-0081`): `matumc-stage2 == matumc-stage3` must hold. Every stage is compiled with the same injected triple; a stage invoked without the flags fails fast at `build_const` resolution instead of silently embedding a different identity.
- Zero third-party dependencies; Python tooling uses the stdlib only; the compilers never invoke git.
- Pre-1.0 permits a new reserved word (`build_const`); `grep` confirms no existing `.mtm` source uses it as an identifier (2027-01-02).
- v1 keeps `matum.toml` grammar unchanged; build defines are CLI-only.
- Dual-frontend parity: identical syntax, verbatim-identical diagnostics, identical `--version` string for the same injected triple.

## Alternatives Considered

### Decision 1 — how the release number advances

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: human bump at release; every git build carries `+g<rev12>[.dirty]` | Only needs HEAD and worktree state; works in shallow clones (`fetch-depth: 1` is what the CI build jobs use today); release number stable between releases; matches the documented source of truth (`docs/process/document-versioning.md:36` names `CMakeLists.txt` and `CHANGELOG.md`); SemVer precedence ignores `+g...`, so `>=` gates are not fooled by development commits; one format across three repos | The string alone cannot separate the release build from a later commit on the same release number (requires comparing the sha with the tag); depends on release discipline (gate + checklist); a forgotten bump is caught only by `--check` | **Accepted** |
| B: auto `X.Y.(Z+1)-dev.<n>+g<rev12>[.dirty]` from tag distance | Self-describing (prerelease marks unreleased builds; downstream can gate "release only" without tag lookup); meaningful ordering `0.1.1-dev.2 < 0.1.1-dev.10 < 0.1.1` | Needs tags and full history (no repo tags today; all three build jobs are shallow and would need `fetch-depth: 0`); the same commit yields different strings in a full clone versus a shallow clone or tarball, contradicting `NFR-01` expectations; the PATCH digit is a guess (current HEAD should release as `0.2.0` by the pre-1.0 MINOR rule yet would print `0.1.1-dev.299`); manifest and binary versions diverge without prefix containment; cost multiplies across three repos | Rejected |
| C: bump PATCH on every commit | Total order in the number itself; no tag or history needed | 299 commits would produce `0.1.299` and erase MINOR semantics; every commit edits three version literals, causing merge conflicts and duplicate numbers across branches; still needs the sha to identify the commit | Rejected |

### Decision 2 — how build identity reaches the self-hosted compiler

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| 1: `tools/version.py --stamp` generates `compiler/src/version.mtm` (gitignored) plus a C header | No language change; simple tooling | A generated file lives inside `compiler/src/`; a missed gitignore entry or interrupted stamp dirties the tree and flips `.dirty` on the next run; a bare `matumc --manifest compiler/matum.toml` needs a pre-existing file; hand edits are overwritten silently | Rejected |
| 2: source holds the release number; sha in a `bootstrap/matumc.build.json` sidecar | Zero generated source | Copying one binary loses its identity — the original pain returns for CI artifacts, installers, and hand-copied tools; `--version` cannot show the sha at all | Rejected |
| 3: formal language build-input injection (`--build-define NAME=VALUE` + `build_const("KEY")`) | One mechanism for all build-derived strings; nothing generated in the source tree; explicit and reproducible compile input; both frontends share one contract; user programs can embed their own build identity; removes the generated-file dirty loop | L3 language and CLI change in both frontends; extends the `NFR-01` input definition; adds a reserved word; every bootstrap stage must receive identical flags | **Accepted** |

### Decision 3 — single repo or shared format

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: matum only | Smallest scope | Logs from one build mix `matumc 0.2.0+g...` with `tatum 0.1.0`; no single parser; cross-repo triage stays ambiguous | Rejected |
| B: one format, matum lands first, then handoff notes to `tatum` and `atalanta` `.ai/inbox/` | Consistent `<tool> <X.Y.Z>[+g<rev12>][.dirty]` for every user-facing binary; other repos stay read-only here; they can adopt using the same rules and a tool-shaped `version.py` | Requires follow-through in two other repos, whose implementation and verification lie outside this repo | **Accepted** |

## Decision

### 1. Language: `build_const("KEY")` + `--build-define NAME=VALUE`

- **Surface**: a new builtin expression keyword `build_const` followed by exactly one string literal: `build_const("KEY")`. The argument must be a literal token; variables, concatenation, and computed keys are rejected. `build_const` becomes a reserved word (pre-1.0 breaking change).
- **Value semantics**: resolves at compile time to the injected UTF-8 string and lowers exactly like a string literal with the same bytes — hosted default `String`; `str`-expected or `x64-freestanding` zero-heap `.rdata` (`ADR-0008` / `ADR-0065` / `ADR-0079`); no heap allocation; injected bytes are never re-lexed or re-parsed, so they cannot alter syntax, attributes, or diagnostics.
- **CLI**: repeatable `--build-define NAME=VALUE` on both frontends, accepted in every compile mode (`-S`, `-c`, `-o`, `--manifest`). Defines apply to the whole compilation, including imported modules. Unused defines are allowed.
- **Limits** (single-line diagnostics, bounded buffers):
  - `NAME`: ASCII `[A-Za-z_][A-Za-z0-9_]*`, 1–64 bytes;
  - `VALUE`: valid UTF-8, 0–256 bytes, no control bytes (`< 0x20`, `0x7F`); an empty value is valid and distinct from an absent key;
  - at most 64 defines per invocation; a duplicate `NAME` is an error (no last-wins).
- **Diagnostics** (verbatim, identical on both frontends, each with file:line or CLI context, non-zero exit; CLI errors go to stderr only):
  - `build_const requires a string literal key`
  - `invalid build_const key '<key>'`
  - `unknown build_const key '<key>'`
  - `malformed --build-define '<arg>' (expected NAME=VALUE)`
  - `invalid --build-define name '<name>'`
  - `duplicate --build-define '<name>'`
  - `--build-define value for '<name>' exceeds 256 bytes`
  - `too many --build-define entries (max 64)`
- **No other build inputs in v1**: no manifest `[build]` section, no environment variables, files, clock, or cwd; `#[cfg]` predicates stay the closed set of `ADR-0056`; `comptime` stays pure per `ADR-0075`.

### 2. Product version identity (Decision 1A)

- **Format** (one stdout line, exit 0, empty stderr, `-V` ≡ `--version`):
  - built from a git worktree: `matumc <X.Y.Z>+g<rev12>` (clean) or `matumc <X.Y.Z>+g<rev12>.dirty` (dirty);
  - without git metadata: `matumc <X.Y.Z>`.
  - `<rev12>` is the first 12 lowercase hex characters of `git rev-parse HEAD`, truncated by our code; dirty means non-empty `git status --porcelain` (untracked files included, because untracked sources can enter a build; tool outputs live in gitignored `build/` and `bootstrap/`).
  - Both frontends format from the same three injected values `MATUM_VERSION`, `MATUM_REVISION`, `MATUM_DIRTY`; `MATUM_REVISION` may be empty (no git), in which case `+g...` is omitted; `.dirty` appears only when a revision exists and `MATUM_DIRTY` is `1`.
- **Compiler self-build**: `tools/version.py` computes the stamp (`version` from `CMakeLists.txt` `project(matumc VERSION ...)`, revision, dirty). `tools/build.py` refreshes a generated header under `build/` for `matumc-stage0` on every build (write-only-if-changed, not only at CMake configure); `tools/bootstrap.py` passes the same triple as `--build-define` flags to every stage compile (stage1 via stage0, stage2 via stage1, stage3 via stage2). Identical triple preserves the `matumc-stage2 == matumc-stage3` fixed point; an invocation missing the flags fails fast at `build_const` resolution rather than producing a silently different version.
- **`--help`**: both `print_usage` banners drop their hardcoded `v0.0.1` literals and print the same identity (or no version line) from the same source.
- **Release-number policy**:
  - Single source of truth is `CMakeLists.txt` `project(matumc VERSION X.Y.Z)`; `compiler/matum.toml` `[package] version` and the newest `CHANGELOG.md` section mirror it; all three change only in the release commit.
  - Pre-1.0 progression: language/CLI/package-contract additions or breaking changes bump MINOR; fixes, tests, tooling, and docs bump PATCH. No per-commit bump and no automatic `-dev.N` suffix.
  - A **release** is a clean tree at a commit tagged `vX.Y.Z` whose three declared versions equal `X.Y.Z` and whose `CHANGELOG.md` has the matching section. "Release versus development" is decided by the tag, never by the version string alone; git-built releases keep `+g<rev12>`.
  - Package manifest versions never carry `+build` metadata (`src/pkg/semver.c` rejects it). No retroactive tag is required for the format to work, since Decision 1A never reads tags; tagging starts with the next release.
- **Guardrail 1 — `tools/version.py --check` gate** (wired into `tools/verify.py` doc gates and the CI `docs-and-governance` job): declared versions in `CMakeLists.txt`, `compiler/matum.toml`, and `CHANGELOG.md` agree; the manifest version contains no `+`; if HEAD is exactly tagged `vX.Y.Z`, the declared version equals `X.Y.Z`.
- **Guardrail 2 — release procedure** in `docs/operations.md`: bump the three version literals, update `CHANGELOG.md`, commit, tag `vX.Y.Z`, build, and verify `--version` shows `X.Y.Z+g<rev12>` with a clean tree.
- **Guardrail 3 — three-repo contract**: every user-facing binary in matum, tatum, and atalanta supports `-V`/`--version` in the form `<tool> <X.Y.Z>[+g<rev12>][.dirty]`; doctor/diagnostic tools record that string rather than only a path; manifests keep `X.Y.Z`. After matum verification, five-section handoff notes go to `../tatum/.ai/inbox/` and `../atalanta/.ai/inbox/`; their implementation is outside `TC-0366`.

## Positive / Negative Examples

### Positive: user code reads an injected identity

```matum
// src/app.mtm — compiled with:
//   matumc --build-define APP_REV=027c9947049f --build-define APP_CHANNEL=nightly app.mtm -o app.exe
import "std";

function main(): i32 {
    println(build_const("APP_REV"));      // 027c9947049f
    println(build_const("APP_CHANNEL"));  // nightly
    return 0;
}
```

```matum
// zero-heap form: expected type str, or compiled with --target=x64-freestanding
let rev: str = build_const("APP_REV");
```

### Positive: version output across build environments (Decision 1A)

```text
clean git worktree at tag v0.2.0 (c330...)       -> matumc 0.2.0+g<c330 sha12>
clean worktree 3 commits after that tag           -> matumc 0.2.0+g<c333 sha12>
worktree with uncommitted edits                   -> matumc 0.2.0+g<c333 sha12>.dirty
tarball without .git                              -> matumc 0.2.0
python tools/bootstrap.py with one stamp           -> stage1/2/3 report the same identity; stage2 == stage3
```

### Negative: rejected forms (must be compile errors or CLI errors)

```matum
let k: String = "APP_REV";
let x = build_const(k);          // error: build_const requires a string literal key
let y = build_const("bad-key");  // error: invalid build_const key 'bad-key'
let z = build_const("NO_SUCH");  // error: unknown build_const key 'NO_SUCH'
```

```text
matumc --build-define APP_REV app.mtm                      -> error: malformed --build-define 'APP_REV' (expected NAME=VALUE)
matumc --build-define 1X=v app.mtm                         -> error: invalid --build-define name '1X'
matumc --build-define A=1 --build-define A=2 app.mtm       -> error: duplicate --build-define 'A'
matumc --version                                           -> one stdout line, nothing on stderr
```

## Negative Consequences

- A non-release build and the release with the same `X.Y.Z` differ only in build metadata; SemVer precedence treats them as equal, and matum's package parser rejects `+` outright, so consumers needing order must compare `X.Y.Z` and then the sha or tag explicitly.
- Release discipline remains human: a forgotten bump leaves commits under the old number. The `--check` gate and documented procedure mitigate but do not eliminate this.
- Every commit changes the embedded revision, so compiler binaries differ per commit by construction; fixed-point verification must build all stages within one invocation (already the case in `tools/bootstrap.py`).
- Untracked files mark the tree dirty; a developer with stray notes keeps seeing `.dirty` until cleaning up or ignoring them. This is deliberate (untracked sources can enter a build) but noisy.
- `build_const` becomes a reserved word; existing code using that identifier stops compiling (pre-1.0 accepted).
- The compile-input set grows to (source, target, build defines); future caches and build systems must include the define map in cache keys, and `NFR-01` wording is extended accordingly.
- Both frontends gain one more CLI surface that must stay byte-identical; the bootstrap chain is sensitive to flag propagation, so `tools/version.py` is the single place allowed to compute the triple.
- A source-tarball build reports `X.Y.Z` only and cannot be tied to a commit.
- Two sibling repositories still need their own adoption work; until then the unified format is only half realized.

## Invariant Compliance Check

- `I-01`: compliant — defines are parsed by the driver and consumed by the frontend before IR emission; no reverse dependency.
- `I-02`: compliant — `src/ir/` sees only ordinary string constants, no register or dialect text.
- `I-03`: compliant — `build_const` keys resolve once during AST lowering; backends never inspect key names.
- `I-04`: unchanged — emission still goes through external assemblers and linkers.
- `I-05`: compliant — inputs are fully explicit; same source + same flags + same stage inputs produce identical output; fixed point preserved because every stage receives the same triple.
- `I-06`: compliant — `TC-0366` requires full positive/negative suites on both frontends with verbatim diagnostics.
- `I-07`: compliant — until `TC-0366` lands, docs describe `build_const` and `--version` as target contract only.
- `I-08`: compliant — this ADR and every touched controlled document bump `+0.1` once.
- `I-09`: unchanged — the generated header lives under gitignored `build/` and is not a source of truth.
- `I-10`: satisfied — this `Accepted` ADR precedes implementation.
- `I-11`: compliant — `FR-38` added to `requirements.md` and `traceability.md`.
- `I-12`: compliant — define parsing and formatting are platform-independent; git is invoked only by Python tooling.

## Review Triggers

- A report or downstream gate needs to decide "official release versus development build" from `--version` output alone without git metadata → revisit Decision 1 (consider a prerelease development marker).
- `src/pkg/semver.c` starts accepting `+build`, or a manifest needs to pin toolchain builds by version constraint → extend the contract and the `ADR-0056` manifest boundary.
- A build needs conditional compilation driven by user-defined flags → open a new ADR superseding `ADR-0056` Option F instead of extending `build_const`.
- Official distribution starts from source archives or tarballs → define a no-git identity policy.
- `tatum` or `atalanta` adopts a different format or rejects this one → align through a new ADR rather than forking formats.
