---
card_id: TC-0366
title: Build-input constant injection (`build_const` / `--build-define`) and product version identity (`-V` / `--version`, `tools/version.py` gate)
level: L3
status: Draft
owner: funnyddq
created: 2027-01-02
related_fr: [FR-38, FR-26, FR-23]
related_adr: [ADR-0082]
related_task: []
---

# TC-0366 — Build-input constant injection and product version identity

## Goal

Implement [ADR-0082](../../docs/adr/0082-build-input-constants-and-version-identity.md) end-to-end in matum:

1. Both frontends accept repeatable `--build-define NAME=VALUE` and resolve `build_const("KEY")` to the injected string, lowered exactly like an equal string literal.
2. Both frontends print the same product identity for `-V` / `--version`: `matumc <X.Y.Z>[+g<rev12>][.dirty]` (one stdout line, exit 0, empty stderr); `--help` banners stop hardcoding `v0.0.1`.
3. `tools/version.py` computes the stamp (`MATUM_VERSION`, `MATUM_REVISION`, `MATUM_DIRTY`) from `CMakeLists.txt` + git, refreshes the stage0 header on every build, feeds every bootstrap stage the same triple, and provides the `--check` gate aligning `CMakeLists.txt`, `compiler/matum.toml`, and `CHANGELOG.md` (plus HEAD tag `vX.Y.Z` when present).
4. The three guardrails exist: gate wired into `tools/verify.py` + CI, release procedure in `docs/operations.md`, and (after green) five-section handoff notes under `../tatum/.ai/inbox/` and `../atalanta/.ai/inbox/` — whose own implementations are out of scope.

Done when `matumc-stage0 --version` and `bootstrap/matumc --version` agree, the new suites pass on both frontends, `verify.py --bootstrap` is green with the same identity in every stage, and the gates and docs are updated.

## Basis

- `ADR-0082` (Accepted 2027-01-02; Decisions 1A, 2-3, 3B). Normative contract: `docs/adr/0082-build-input-constants-and-version-identity.md`.
- `FR-38` (priority S) requirement, quoted verbatim from `docs/requirements.md`:

  > Build-input constants `build_const("KEY")` fed by repeatable `--build-define NAME=VALUE`, and product version identity `-V`/`--version` (`matumc <X.Y.Z>[+g<rev12>][.dirty]`) identical across both frontends

- `FR-38` acceptance criteria, quoted verbatim from `docs/requirements.md`:

  > `build_const("KEY")` accepts only a string-literal key, yields the injected UTF-8 value, and lowers exactly like an equal string literal (hosted `String`; `str`-expected or `x64-freestanding` zero-heap `.rdata`; injected bytes never re-lexed). `NAME` is `[A-Za-z_][A-Za-z0-9_]*` (≤64 bytes), `VALUE` is valid UTF-8 without control bytes (0–256 bytes), at most 64 defines, duplicates rejected. Unknown key, non-literal argument, malformed or invalid define produce verbatim-identical dual-frontend diagnostics. `-V` and `--version` exit 0 printing exactly one stdout line `matumc X.Y.Z` plus `+g<rev12>` when built from git and `.dirty` on a dirty tree, with empty stderr; `--help` banners carry the same identity and no hardcoded version literal. Identical source + identical defines + same compiler version yield byte-identical output; every bootstrap stage receives the same triple and keeps `stage2 == stage3`; package manifest versions stay pure `X.Y.Z`; `tools/version.py --check` aligns `CMakeLists.txt`, `compiler/matum.toml`, and `CHANGELOG.md` (and HEAD tag `vX.Y.Z` when present)

- Current-state evidence (measured 2027-01-02):
  - `CMakeLists.txt:5,68` `project(matumc VERSION 0.1.0)` → `MATUM_VERSION`; `src/main.c:1031-1035` prints `matumc 0.1.0` plus a hardcoded fallback; `compiler/matum.toml:4` also `0.1.0`.
  - Self-hosted compiler has no version flag: `bootstrap/matumc.exe --version` → `unknown option: --version` (exit 1); `compiler/src/driver.mtm` handles only `--help`/`-h` (`:2362-2363`).
  - Both `print_usage` banners hardcode `matum compiler v0.0.1` (`src/main.c:210`, `compiler/src/driver.mtm:2197`).
  - `git tag -l` empty; `CHANGELOG.md` has `[0.1.0] - 2026-12-26` (`cf02450`) + `[Unreleased]`; 299 commits to HEAD `027c9947049f`.
  - CI build jobs use shallow checkout (`fetch-depth` only set for `docs-and-governance` in `.github/workflows/ci.yml`), which Decision 1A tolerates.
  - `src/pkg/semver.c:19` rejects `+build` metadata; `compiler/matum.toml` version is package identity (`src/pkg/depclosure.c`).
  - `grep` confirms no `.mtm` source currently uses `build_const` as an identifier.
- Re-confirm the red baseline at card start: `python tools/test.py --compiler build/release/matumc-stage0.exe` (full baseline) and direct probes `matumc-stage0 --version` / `bootstrap/matumc --version`.

## Scope Notes

- The repository's own declared version stays as-is during implementation (`CMakeLists.txt` / `compiler/matum.toml` / `CHANGELOG.md`); bumping it is a release action under the `docs/operations.md` procedure, not part of this card. Therefore tests MUST derive the expected version prefix from `CMakeLists.txt` (or `version.py`) at runtime, never hardcode `0.1.0`.
- No `matum.toml` grammar change; no `#[cfg]` predicate extension; long option `--build-define` only (no `-D` alias).
- Cross-repo work is limited to creating new handoff notes under `../tatum/.ai/inbox/` and `../atalanta/.ai/inbox/` after green verification; never edit any other path in those repos.

## Design Plan (Five Elements)

1. **Changes & files**:
   - C11 frontend:
     - `src/tokens.h` / `src/lexer.c`: add `TOK_BUILD_CONST` keyword (`build_const`).
     - `src/ast.h` / `src/ast.c`: add `AST_BUILD_CONST` node carrying the key bytes and source line.
     - `src/parser.c`: primary-expression arm for `build_const` — require `(`, require a string literal token, validate the key syntax, store the key string.
     - `src/ir/irgen.c` (+ `src/ir/ir.h` if a setter declaration is needed): add `irgen_set_build_consts(names, values, count)` (copies strings by value); lower `AST_BUILD_CONST` by looking up the key (unknown → diagnostic with node line) and emitting the value through the existing string-literal lowering path so hosted `String` / `str` / freestanding `.rdata` behave identically to a literal; never store pointers into temporary buffers.
     - `src/main.c`: parse repeatable `--build-define NAME=VALUE` in the argv loop (validate syntax, name charset/length, value UTF-8/control bytes/length, duplicate rejection, max 64) into owned static tables; report CLI errors on stderr with non-zero exit and no stdout artifacts; install the table before IR lowering (same pattern as the `#[cfg]` target snapshot); update `print_usage` (drop `v0.0.1`, print identity from the header); make `--version`/`-V` print the full identity.
   - L2 self-hosted compiler:
     - `compiler/src/tokens.mtm`, `compiler/src/lexer.mtm`: keyword/token.
     - `compiler/src/ast.mtm`, `compiler/src/parser.mtm`: AST node + primary parsing + identical diagnostics.
     - `compiler/src/codegen_ctx.mtm` (+ `codegen_x64.mtm`): store build defines on the compile context; resolve `AST_BUILD_CONST` at lowering to a string constant via the existing literal emission paths (String hosted, `str`/freestanding `.rdata`); byte data copied by value (`BUG-043` guardrail).
     - `compiler/src/driver.mtm`: parse repeatable `--build-define` in the argv loop (growable arrays following existing driver CLI storage conventions; same validation and diagnostics), expose the table to codegen, add `-V`/`--version` branch printing `matumc ` + `build_const("MATUM_VERSION")` + optional `+g` + `build_const("MATUM_REVISION")` + optional `.dirty` when `build_const("MATUM_DIRTY")` is `"1"`, and replace the `v0.0.1` usage banner.
   - Build tooling:
     - `tools/version.py` (new, stdlib only): `compute_stamp()` (version parsed from `CMakeLists.txt` `project(matumc VERSION ...)`; revision = first 12 lowercase hex of `git rev-parse HEAD` via `git` or empty; dirty = non-empty `git status --porcelain`; identity string per ADR-0082; `.dirty` only when a revision exists); `--header PATH` writes `matum_version.h` with `MATUM_VERSION`, `MATUM_REVISION`, `MATUM_DIRTY` only when content changed; `--check` validates the three declared versions, rejects `+` in `compiler/matum.toml`, requires declared version == tag when HEAD carries a `vX.Y.Z` tag; `--print` prints the identity.
     - `CMakeLists.txt`: generate `matum_version.h` into the build directory at configure time (`tools/version.py --header`), add the generated include directory, make `src/main.c` include it (fail loudly if missing).
     - `tools/build.py`: refresh the header before every `cmake --build` (not only at configure — fixes the `build.py:275-280` staleness trap) and do not trigger rebuilds when content is unchanged.
     - `tools/bootstrap.py`: compute the stamp once per run, then pass `--build-define MATUM_VERSION=... --build-define MATUM_REVISION=<rev or empty> --build-define MATUM_DIRTY=<0|1>` to every stage compile invocation (stage0→1, stage1→2, stage2→3) on all platform paths (Windows native, Linux native, macOS native, `--no-build` path).
     - `tools/verify.py`: add the `version` gate (`tools/version.py --check`) to the doc gate block (covered by `--gates-only` as well).
     - `.github/workflows/ci.yml`: add `python tools/version.py --check` to the `docs-and-governance` job.
   - Tests:
     - `tests/build_const/` (new suite: `test.py`, `meta.json`, fixtures): positive cases (`String` hosted, `str` context, freestanding zero-heap `.rdata`, empty value, UTF-8/symbols value, unused define, repeated occurrences, **multi-module `--manifest` compile**) and negatives with verbatim diagnostics on both frontends (unknown key, invalid key, non-literal argument, malformed define, invalid define name, duplicate define, over-long value, too many defines).
     - `tests/version/` (new suite: `test.py`, `meta.json`): stage0 and self-hosted `-V`/`--version` both match `^matumc \d+\.\d+\.\d+(\+g[0-9a-f]{12}(\.dirty)?)?$`, print one stdout line, empty stderr, exit 0, and are equal to each other; prefix equals `CMakeLists.txt`/`compiler/matum.toml` version; `--help` contains no `v0.0.1` and carries a consistent identity; `tools/version.py --check` exits 0 on the clean tree; `tools/version.py --print` equals the compilers' output.
   - Docs / records:
     - `docs/low-level-design.md`: `--build-define`, `-V`/`--version`, `--help` banner, `build_const` grammar/semantics, new diagnostics.
     - `docs/high-level-design.md`: compile-input definition extended with the build-define map.
     - `docs/traceability.md`: `FR-38` implementation/test evidence/status after green.
     - `docs/operations.md`: release procedure (bump three literals + CHANGELOG → commit → tag `vX.Y.Z` → verify `--version`) and `version.py --check` gate mention.
     - `docs/process/document-versioning.md`: pointer distinguishing document revision lock from product SemVer and the `--version` identity contract.
     - `docs/development-status.md`: cite the delivered slices and fixed-point baseline once green.
     - `CHANGELOG.md`: update `[Unreleased]` entries.
     - `tracking/task-cards/TC-0366-*.md` (this card), `tracking/bug-log.md` (only if defects are found), `.ai/sessions/SESSION-*.md` + `.ai/sessions/INDEX.md`, and generated `tracking/task-cards/INDEX.md` / `.ai/STATUS.md` via `tools/gen_ai_index.py`.
     - Cross-repo handoff notes (new files only): `../tatum/.ai/inbox/TC-0366-matum-version-identity.md`, `../atalanta/.ai/inbox/TC-0366-matum-version-identity.md`.

2. **Technical approach**:
   - **Surface**: `build_const` is a lexer keyword and a primary expression whose only argument is a string literal token; the parser validates the key shape and stores the key bytes on the AST node; validation errors (`build_const requires a string literal key`, `invalid build_const key '<key>'`) are emitted at parse time with file:line and identical text on both frontends.
   - **Resolution/lowering**: the key table lives outside the parser (injected by the driver like the `#[cfg]` target snapshot) to keep the pipeline one-way (`I-01`) and resolution single-shot (`I-03`). IR lowering looks up the key once, diagnoses `unknown build_const key '<key>'` at the node line when absent, and otherwise emits the value through the ordinary string-literal path so typing/placement rules (hosted `String`; `str`-expected or `x64-freestanding` zero-heap `.rdata`; ADR-0008/0065/0079) need no new type rules and injected bytes can never be re-lexed.
   - **CLI**: both frontends share the same grammar and diagnostics: `malformed --build-define '<arg>' (expected NAME=VALUE)` (split at the first `=`), `invalid --build-define name '<name>'` (ASCII `[A-Za-z_][A-Za-z0-9_]*`, 1–64 bytes), `duplicate --build-define '<name>'`, `--build-define value for '<name>' exceeds 256 bytes`, `too many --build-define entries (max 64)`; invalid UTF-8/control bytes in the value are rejected with a dedicated diagnostic; CLI errors go to stderr with non-zero exit and leave stdout artifact-free.
   - **Compiler self-build**: `tools/version.py` is the only place that computes the triple. Stage0 consumes it via the generated header macros; the L2 compiler consumes it through `build_const("MATUM_VERSION")`, `build_const("MATUM_REVISION")`, `build_const("MATUM_DIRTY")` compiled in by the flags from `bootstrap.py`. Because every stage compiles the same `compiler/matum.toml` with the same triple, `matumc-stage2` and `matumc-stage3` remain byte-identical; `--version` prints the same string on stage0 and self-hosted binaries built from the same tree state.
   - **Formatting rule** (identical in C and L2): `matumc ` + `X.Y.Z`; if `MATUM_REVISION` is non-empty append `+g` + revision; if a revision exists and `MATUM_DIRTY` == `"1"` append `.dirty`; terminate with `\n`. `MATUM_REVISION` may be empty (no git); the compilers never invoke git themselves.

3. **Compatibility & impact**:
   - Dual-frontend parity is mandatory: new tests assert verbatim-identical diagnostics and identical `--version` output; existing `#[cfg]`/`comptime` semantics are untouched (no new cfg predicates, no new manifest fields).
   - `build_const` becomes a reserved word (pre-1.0 breaking change); no existing source uses it.
   - Adding a compile input changes the determinism equation to (source, target, define map) — `NFR-01`/`I-05` remain satisfied because the map is explicit; every bootstrap stage must be invoked with the same triple or compilation fails fast on `unknown build_const key`.
   - L2 changes alter the fixed-point SHA-256 (`compiler/src/*.mtm`); `verify.py --bootstrap` records the new baseline once (same rule as earlier L3 slices).
   - `compiler/matum.toml` version stays pure `X.Y.Z` (package SemVer parser rejects `+`).
   - `docs/high-level-design.md` / `docs/low-level-design.md` updated once; all touched controlled docs bump `+0.1` once.

4. **Rejected alternative**:
   - ADR-0082 Decision 2 Options 1/2: generating a gitignored `compiler/src/version.mtm` (dirty-loop risk, bare `--manifest` compiles fail, hand edits overwritten) and a sidecar JSON (identity lost when a binary is copied; `--version` cannot show a sha) were rejected in favour of language-level build-input injection.
   - ADR-0082 Decision 1 Option B (auto `X.Y.(Z+1)-dev.<n>`): requires tags/full history in every repo, yields environment-dependent strings across clone depths/tarballs, and guesses the PATCH digit; rejected in favour of Option A.

5. **Verification & expected results**:
   - Red baseline (per DoR, re-run at card start):
     - `build/release/matumc-stage0.exe --version` → `matumc 0.1.0` (no `+g<rev12>`);
     - `bootstrap/matumc.exe --version` → `unknown option: --version` (exit 1);
     - `matumc-stage0 --build-define` → unknown option;
     - new suites fail (files not present yet).
   - New suites: `python tools/test.py --compiler build/release/matumc-stage0.exe -c build_const` and `-c version` pass; the same suites pass with `--compiler bootstrap/matumc.exe` (expected counts recorded from actual output, e.g. all cases in both suites green on both frontends).
   - `python tools/verify.py --bootstrap` exits 0: gates pass (including `version`), stage0 tests pass, self-hosted tests pass, `matumc-stage2 == matumc-stage3` and `bootstrap/matumc` copied; record the measured fixed-point SHA-256 and test counts.
   - `python tools/version.py --check` exits 0 on the clean tree; `python tools/verify.py --gates-only` exits 0.
   - `python tools/gen_ai_index.py --check` exits 0 after refresh.
   - Cross-repo handoff notes exist under the two `.ai/inbox/` directories with the five required sections (Facts → Basis → Requested Action → Verification Suggestion → Receipt Method).

## Allowed Files (Whitelist)

- `src/tokens.h`, `src/lexer.c`, `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/ir/ir.h`, `src/ir/irgen.c`, `src/main.c`
- `compiler/src/tokens.mtm`, `compiler/src/lexer.mtm`, `compiler/src/ast.mtm`, `compiler/src/parser.mtm`, `compiler/src/codegen_ctx.mtm`, `compiler/src/codegen_x64.mtm`, `compiler/src/driver.mtm`
- `tools/version.py` (new), `tools/build.py`, `tools/bootstrap.py`, `tools/verify.py`
- `CMakeLists.txt`, `.github/workflows/ci.yml`
- `tests/build_const/**`, `tests/version/**`
- `docs/low-level-design.md`, `docs/high-level-design.md`, `docs/traceability.md`, `docs/operations.md`, `docs/process/document-versioning.md`, `docs/development-status.md`
- `CHANGELOG.md`
- `tracking/task-cards/TC-0366-build-input-constant-injection-and-version-identity.md`, `tracking/bug-log.md`
- `.ai/sessions/SESSION-*.md`, `.ai/sessions/INDEX.md`, `tracking/task-cards/INDEX.md`, `.ai/STATUS.md` (generated refresh)
- `../tatum/.ai/inbox/*.md` (new handoff note only), `../atalanta/.ai/inbox/*.md` (new handoff note only)

## Prohibitions

- No git commit, tag, branch, or push without explicit user authorization; no `--no-verify`; never hand-edit generated indexes or `results.json`.
- Never read environment variables, clock, cwd, or files as build inputs; git is called only from `tools/version.py`/build tooling, never from either compiler.
- Never put `+g...` or prerelease metadata into `compiler/matum.toml`; never use `git rev-parse --short`.
- Never write generated files into tracked source directories; generated header lives under gitignored `build/`.
- Do not change `#[cfg]` predicates, `comptime` rules, or `matum.toml` grammar in this card.
- Do not hardcode `0.1.0`, the current SHA, or an expected fixed-point hash in new tests absent a source (`version.py`/`CMakeLists.txt`).
- Do not weaken or skip existing tests; keep dual-frontend diagnostics verbatim identical; `src/ir/` stays dialect-free; L2 byte slices copied by value (`BUG-043`).
- Do not touch other repositories except creating the two new handoff notes under `.ai/inbox/` (append-only; no edits outside).
- Do not bump the repository's declared release version as part of implementation.

## Acceptance Criteria

- [ ] Red stage recorded (command + failures)
- [ ] Green stage recorded (command + pass counts for both frontends)
- [ ] `python tools/verify.py --bootstrap` exited `0` on Windows (and the Linux host path touched by `tools/bootstrap.py` reviewed; Linux run recorded if host available)
- [ ] `python tools/verify.py --gates-only` exited `0` (includes new `version` gate)
- [ ] `python tools/gen_ai_index.py` refreshed
- [ ] Controlled docs bumped `+0.1` once each
- [ ] Release procedure (guardrail 2) written into `docs/operations.md`; gate (guardrail 1) wired into `verify.py` + CI; handoff notes (guardrail 3) written to both `.ai/inbox/` dirs
- [ ] Task-level DoD checked

## Actual Changes / Deviations

Draft — no implementation performed yet.
