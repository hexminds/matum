---
title: matum Development Protocol (AI and Human Collaborator Entry Point)
doc_id: AGENTS
version: 0.30
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# AGENTS.md — matum Development Protocol

> This file is the single entry protocol for AI and human collaborators working in this repository.
> It **does not duplicate** the body of controlled documents; it only defines "how to work" and "where to look."
> Controlled documents under `docs/` are the single source of truth (see §7). If this file conflicts with them, follow the controlled document and fix this file immediately.
> If `.local/AGENTS.local.md` exists on this machine (gitignored), read it first at session start.

---

## 0. Eleven Red Lines (TL;DR)

Violating any one of these marks the task as failed, regardless of whether the feature works.

1. **Never fabricate results.** Do not claim unexecuted tests "passed." Do not write numbers you did not observe into docs. Report failed commands and errors verbatim.
2. **Never weaken tests.** Do not delete cases, relax assertions, skip suites, or comment out checks to turn red into green. Tests are contracts, not obstacles.
3. **Never alter invariants.** I-01–I-12 in `docs/charter.md` are the architectural constitution. Changing any of them requires an `Accepted` ADR first; otherwise stop and ask.
4. **Never expand scope.** Only make changes authorized by the task card (`tracking/task-cards/`). Log incidental issues in `tracking/bug-log.md`; do not fix them inline.
5. **Never skip version steps.** Every body edit to a controlled document must bump `version` by `+0.1` in the same commit. Never bump two steps at once. Editing body without bumping fails the gate.
6. **Never leak dialect into IR.** `src/ir/` emits platform-independent three-address code only. Any `rax` / `xmm0` / `dword ptr` / `.intel_syntax` breaks the architecture. `tools/check_docs.py` scans for this.
7. **Never bypass gates.** Do not use `--no-verify`, hand-edit `results.json`, or circumvent `tools/verify.py`. Fix the root cause when a gate fails.
8. **Never kill processes by name.** Stop processes you launched by PID / task ID. Never use `taskkill /IM` or `pkill -f` (they can kill user applications).
9. **Never commit without authorization.** Obtain explicit user permission before `git commit` / `git push` / creating branches / creating repos. Edit the working tree only by default.
10. **Never leave dangling references.** Register every new doc in `docs/index.md`. Ensure every new ID (FR/NFR/RISK/T/ADR) appears in the traceability matrix. Update all references on delete or rename.
11. **Never edit other repos; use handoff notes.** All external repos (`platform`, `website`, `identity`, `lucia`, `fourpillars`, `admin`, `tatum`, etc.) are **read-only** for this session: you may read files and run read-only commands, but **must not** edit, create, delete, rename, or `git add` / `git commit` them. **Sole exception: creating a new handoff note under the target repo's `.ai/inbox/`** (explicitly authorized by the user on 2026-12-15, replacing `.workbuddy/inbox/`). Constraints: append-only, do not edit existing files, do not touch any path outside `.ai/inbox/`. Write handoffs in five sections: "Facts → Basis (path/line/commit) → Requested Action → Verification Suggestion → Receipt Method." The receiver deletes the note after handling. The same rule applies to concurrent workstreams in this repo: drop an inbox note first instead of editing their files.

---

## 1. Priority Chain

When sources conflict, the higher level wins:

```
Explicit current user instruction
  > Controlled documents (charter invariants > requirements > HLD/LLD contracts > others)
    > Process docs (docs/process/)
      > This file
        > Existing code conventions
```

"The code is already written that way" is **not** a reason. When code and docs conflict, follow §12.

---

## 2. Before Every Task (DoR)

Corresponds to `docs/process/definition-of-ready.md`. L0/L1 may be trimmed; L2/L3 must pass every item.

1. **Read context**: `docs/index.md` → relevant core docs → relevant ADRs → relevant source files and tests.
2. **Classify level**: Assign L0/L1/L2/L3 per §6. When uncertain, round up.
3. **Task card & design upfront**: Yellow zone and above (including L2/L3) require `tracking/task-cards/TC-XXXX-*.md` with a **five-element design plan before writing implementation code**: changes & files, technical approach, compatibility & impact, at least one rejected alternative with rationale, and verification method & expected value source. Missing any element means no plan and no implementation code (template: `docs/process/task-card.md`).
4. **List impact**: Source files, test files, doc files to modify; IDs to add or retire.
5. **Define acceptance**: Every criterion must be decidable—mapped to a concrete test case, command output, or doc entry. If you cannot write a decidable criterion, requirements are unclear; ask.
6. **Resolve ambiguities**: Ask before guessing on anything affecting architecture, invariants, or public contracts.
7. **Confirm baseline**: Run the relevant suite before editing so you know the pre-change state. Editing on a red baseline blames old bugs on your change.

---

## 3. Requirements Analysis

- Restate the request before acting: one sentence covering who, scenario, desired behavior, and done criteria.
- Enumerate edge cases explicitly: empty input, oversized input, invalid bytes, missing files, insufficient permissions, platform differences (MSVC / GAS).
- Align with FR/NFR: map new requirements to existing IDs or add new IDs in `docs/requirements.md` and `docs/traceability.md`.
- Do not change scope. If the user asks for A, implementing B is wrong even if B is better—put B in suggestions.
- If a requirement conflicts with an invariant, the conflict itself is the conclusion: stop, state "this requirement breaks I-xx," and let the user decide.
- **No backwards-compatibility guarantee before 1.0**: Prior to 1.0, the project is in active development and does not preserve historical compatibility or transitional feature parity.
- **Tech selection decisions**: background + examples + >=2 options' pros/cons (table), wait for user decision; record discussion, choice & rationale in `docs/technology-selection.md` + ADR.

---

## 4. Code Implementation

- **Follow conventions**: Naming, indentation, error handling, and diagnostics follow surrounding code. Do not introduce new styles.
- **Unidirectional pipeline**: `lexer → parser → module → irgen → x64_ir → platform`. No reverse dependencies or cross-layer callbacks. New stages require an ADR.
- **Resolve semantics once**: Type checking and symbol resolution finish at AST lowering; no semantic decisions occur after IR.
- **Platform independence**: `src/ir/` and `src/backend/` interfaces must not contain register names, assembly mnemonics, or object file formats. Platform differences belong only in `src/platform/`.
- **Determinism**: Identical input must produce byte-identical output. Never depend on hash iteration order, timestamps, absolute paths, or uninitialized memory.
- **Memory**: `String` is a `{ptr, len}` fat pointer, not a C string. Allocation failure must go through diagnostics—never silently return NULL and continue.
- **Error handling**: Compiler errors use the unified diagnostic exit (file, line, column, error code). Never `printf` to stdout and pollute the artifact channel (bootstrap pipes stdin/stdout; stdout carries artifacts only).
- **No new dependencies**: New dependencies require the evaluation matrix in `docs/technology-selection.md` plus an ADR. Use the standard library whenever possible.
- **No unrelated refactors**: Log messy code instead of fixing it unless explicitly authorized by the task card.
- **Keep it compiling**: Compile after each logical change rather than batching large uncompiled edits.
- **`matumc` extra guardrails** (BUG-043 / TC-0135; contract in `docs/low-level-design.md` §12):
  - Byte slices written into global state (e.g., `diag`) must be copied by value; never store pointers into temporary source buffers such as `cg.src`;
  - Adding an enum value/flag to a shared table (e.g., `sym_kind`) requires grepping all read sites repo-wide and filtering explicitly;
  - Merged cross-module template tables must not return the first bare-name match; lookups must carry a visibility predicate;
  - After changing `compiler/src/*.mtm`, final verification must run `python tools/verify.py --bootstrap` (docs/collab gates + `stage0` full + `matumc` fixed point + `matumc` full 0-Failed re-check; `python tools/verify.py` defaults to `stage0` only).

---

## 5. Testing Requirements

Corresponds to `docs/process/tdd-policy.md`. Default is TDD: write a failing test first, make it pass, then refactor.

- Every code change requires paired test changes unless the task card explicitly grants an exemption with rationale.
- Three case types: `run` (compare stdout/exit), `run_input` (feed stdin), `compile_error` (must fail with matching diagnostic). Configure in the suite's `meta.json`.
- Cover three paths: happy path, boundary conditions, and error paths. Happy path alone is insufficient.
- **Handling tests invalidated by upgrades**: When a language/semantic upgrade invalidates an existing positive test, do not silently delete or weaken assertions. If the old pattern is now explicitly forbidden, keep/migrate it as a `compile_error` asserting the exact new diagnostic, migrate the original positive case minimally to preserve its intent, and record the basis on the task card.
- Assertions must check **concrete values**—no vacuous `assert not null` checks.
- Exceptions: raw `asm { ... }` passthrough blocks and GAS backend without a Linux environment may be skipped, provided the task card records which case was not runtime-verified, why, and remaining risk, and logs it in `docs/plan/risks.md`.
- When a test cannot be run, state the exact command, error, and uncovered scope. Never conclude with "should be fine."

---

## 6. Three-Tier Permissions & Change Classification

### 6.1 Permissions (Green / Yellow / Red)

| Tier | Autonomous | Requires Prior Approval |
| --- | --- | --- |
| 🟢 **Green** | Read files, run health checks and tests, add tests, polish doc wording/formatting | — |
| 🟡 **Yellow** | Edit `src/` `compiler/` `tests/` `docs/` `tracking/` `.ai/` `tools/` and build/test within an approved task card whitelist | **Prior approval of the task card and five-element design plan**; scope or acceptance changes |
| 🔴 **Red** | Draft proposals only | Changing invariants or red lines in this file, public contracts/CLI/IR, deleting controlled docs, `git add/commit/branch/push` |

When uncertain, round up to the higher tier. Red-zone actions always require explicit user permission even if listed in a plan. Workspace write permission does not include deleting directories or editing license files under `platform/`.

### 6.2 Change Classification

| Level | Criteria | Required Artifacts |
| --- | --- | --- |
| **L0** | Comments, typos, formatting, doc wording | No card required; controlled doc edits still bump version |
| **L1** | Single-file implementation change; no public contract or behavior change | Card optional; test required or rationale why not |
| **L2** | Cross-module, public/IR/CLI contract changes, new stages, invariant implementation changes | **Task card + ADR (if architectural) + traceability update** |
| **L3** | Invariant changes, toolchain/language/license changes, breaking CLI changes | **Task card + Accepted ADR + explicit user approval + migration plan** |

When uncertain, round up. Acting on L2/L3 without a task card is a violation.

---

## 7. Single Source of Truth Quick Reference

To look up a fact, go only to its authoritative source:

| Question | Single Source of Truth |
| --- | --- |
| Doc map, what to read | `docs/index.md` |
| Vision, non-goals, invariants, principles | `docs/charter.md` |
| Exact term definitions | `docs/glossary.md` |
| Functional / non-functional requirements | `docs/requirements.md` |
| Toolchain / dependency rationale and versions | `docs/technology-selection.md` |
| Layering, module boundaries, dual-frontend matrix | `docs/high-level-design.md` |
| Stage/IR/ABI/layout/mangling/diagnostic/CLI contracts | `docs/low-level-design.md` |
| FR/NFR ↔ design ↔ test mapping | `docs/traceability.md` |
| Security boundaries, threat model | `docs/security-privacy.md` |
| Setup, commands, known pitfalls | `docs/operations.md` |
| Architectural decision rationale | `docs/adr/README.md` + specific ADR |
| Roadmap and current status | `docs/plan/roadmap.md`, `docs/development-status.md` |
| Risks and mitigations | `docs/plan/risks.md` |
| Workflows, gates, tiered testing, handoffs | `docs/process/dev-test-playbook.md`, `docs/process/*.md` |
| Current task whitelist & five-element plan | `tracking/task-cards/TC-XXXX-*.md` (index: `tracking/task-cards/INDEX.md`) |
| Historical bugs and resolutions | `tracking/bug-log.md` |
| Reusable cross-AI troubleshooting notes | `.ai/handoff-practices.md` |
| Latest session progress and next step | Latest `.ai/sessions/` note (index: `.ai/sessions/INDEX.md`) |
| External references | `docs/reference/sources.md` |

**Runtime numbers do not belong in general docs.** Case counts, pass rates, line counts, and timings are measured on demand; docs record only *how to run* and *pass criteria*.

---

## 8. Build & Verification (Pure Python Cross-Platform Entry Points)

### 8.1 Environment

No manual terminal environment setup is required: `python tools/build.py`, `python tools/bootstrap.py`, and `python tools/verify.py` auto-load MSVC and the Windows SDK via `vswhere.exe` + `Launch-VsDevShell.ps1`, and auto-detect sibling `tatum` / `tatum-link` and `MATUM_LIB_PATH` via `tools/env_config.py`. On a fresh clone:

```sh
python tools/setup_hooks.py
python tools/doctor.py
```

Requirements: MSVC 14.51 (VS 18), Windows SDK 10.0.26100, CMake 4.3.1, Ninja, Python ≥ 3.10 (tested on Win 3.13 / macOS 3.10.0; per-platform matrix in `docs/process/build-environment-requirements.md`). See `docs/operations.md` for version tables and pitfalls.

### 8.2 Build & Bootstrap

```sh
python tools/build.py                  # Debug incremental build (build/debug/matumc-stage0)
python tools/build.py -c release       # Release incremental build (build/release/matumc-stage0)
python tools/build.py --clean          # Clean target build dir and rebuild
python tools/bootstrap.py              # Multi-module bootstrap fixed-point check (matumc-stage2 == matumc-stage3 -> bootstrap/matumc)
```

### 8.3 Tests

```sh
python tools/test.py -c arrays         # T1: single-suite fast test
python tools/test.py --fast            # T2: fast regression (skips compiler_pkg/limits/rom8086/x64_os)
python tools/test.py                   # T3: parallel full run (excl. compiler_pkg, 6 workers)
python tools/test.py --include-bootstrap # T3+: includes compiler_pkg
python tools/test.py --report          # Full run with HTML/JSON report
```

Exit codes: `0` all passed, `1` any failure—never judge by searching for "PASS" in stdout. See `docs/process/tdd-policy.md` and `docs/process/dev-test-playbook.md`.

### 8.4 Unified Verification (`tools/verify.py`)

```sh
python tools/verify.py --docs-only            # T0: docs-only gate (aborts if code changed)
python tools/verify.py --gates-only           # T0+: docs/index/budget/site gates (allows code diffs)
python tools/verify.py --category arrays      # T1: gates + build + single suite
python tools/verify.py --fast                 # T2: gates + build + fast regression
python tools/verify.py                        # T3: gates + build + C11 parallel (writes .verify_stamp.json)
python tools/verify.py --bootstrap            # T4: T3(incl. compiler_pkg) + matumc fixed point + matumc full
python tools/verify.py --force                # Ignore .verify_stamp.json cache, force rebuild & full run
python tools/verify.py --report               # Full run plus results.json + report.html
python tools/verify.py --no-tests             # Gates + build only
python tools/verify.py --staged               # Check staged content only
```

This is the **sole** pre-delivery verdict (two-stage closeout: after code freeze, run T3/T4 **once**, record measured numbers in task card / `.ai/sessions/` and refresh indices; while code and tests stay unchanged, run only `--gates-only` or rely on `.verify_stamp.json` `[SKIP]`—**never** repeat full tests for docs-only updates):

```
check_docs.py → doc_version.py --check → gen_ai_index.py --check → check_context_budget.py → gen_docs_site.py --check → format.py --check (changed src/*.{c,h}) → build + test [→ bootstrap]
```

### 8.5 Utility Scripts

| Script | Purpose |
| --- | --- |
| `python tools/doctor.py` | Zero-side-effect env check and upstream `tatum` capability probe |
| `python tools/check_docs.py` | Doc rule validation; `--selftest` verifies rule effectiveness |
| `python tools/doc_version.py --check` | Version lock: body edits must bump `+0.1`, no double bumps, new docs start at `0.1` |
| `python tools/doc_version.py --bump <files>` | Batch bump (`+0.1`) |
| `python tools/gen_ai_index.py [--check]` | Generate/verify `.ai/sessions/INDEX.md`, `tracking/task-cards/INDEX.md`, and `.ai/STATUS.md` |
| `python tools/check_context_budget.py` | AI startup and record size budget gate |
| `python tools/gen_docs_site.py [--check]` | Render Markdown → `docs/site/` (gitignored) |
| `python tools/format.py [--check] [files]` | C11 `.clang-format` formatter/checker (required before closeout if `src/**/*.{c,h}` changed) |
| `python tools/notify.py --type <done\|attention\|fail>` | Notification sound; `--dry-run` previews without playing |

---

## 9. Documentation Conventions

### 9.1 Controlled Documents

Scope: `docs/*.md`, `docs/adr/*.md`, `docs/plan/*.md`, `docs/process/*.md`, `docs/reference/*.md`, `docs/design/*.md`, `docs/implementation/*.md`.

Required six frontmatter keys:

```yaml
---
title: Document Title
doc_id: DOC-05
version: 0.1
status: Accepted        # Draft | Accepted | Deprecated
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: true   # true | false (false = derived/reference/mirror)
---
```

ADRs use `adr_id: ADR-0001` instead of `doc_id`, and `status` also allows `Proposed | Superseded | Rejected`.

Rules:
- Substantive body edit → bump `version` by `+0.1` in the **same commit**. No double bumps.
- Formatting/typo-only edit → still bumps (L0 is not exempt from the version lock).
- New doc → starts at `0.1` and must be registered in `docs/index.md`.
- Status transitions (`Draft` → `Accepted`, etc.) follow `docs/process/document-versioning.md`.
- **English-first policy**: **English is the default single source of truth** for all new/translated docs, ADRs, task cards, handoffs, comments, and commits. Optional Chinese mirrors live under `docs/zh-Hans/` with matching `doc_id`/`adr_id`, `source_of_truth: false`, and are exempt from version bumps.
- See `docs/process/document-versioning.md` for SOPs and error fixes.
- **Tech selection & ADR four elements**: Include background & problem, alternatives comparison, decision & rationale, and complete positive/negative code examples (see top of `docs/technology-selection.md`).

### 9.2 Uncontrolled Documents

- This file (`AGENTS.md`) is special: it carries frontmatter and **participates in the version lock**, but is not listed in `docs/index.md`.
- `README.md`, `tracking/**` (task cards, bug log, perf baseline, development log), `.ai/**` (sessions, inbox, handoff practices, status board), and `docs/index.html` are outside the version lock.
- Markdown is the single source of truth; HTML is derived (`docs/design/*.html` and `docs/implementation/*.html` are legacy `Deprecated` copies per ADR-0011).

---

## 10. Commit Conventions

Format (enforced by `.githooks/commit-msg`; English with leading anchor across all three repos):

```
<type>(<scope>): <ANCHOR> <subject>

- detail 1
- detail 2
```

- `type`: `feat` `fix` `perf` `refactor` `test` `docs` `build` `ci` `chore` `style` `revert`
- `scope`: `ir` `backend` `parser` `lexer` `cli` `platform` `tests` `docs` `tools` `build` `plan`
- **Anchor**: First token after colon, no brackets (`TC-xxxx`/`ADR-xxxx`/`FR-xx`/`NFR-xx`/`RISK-xx`/`BUG-xxx`/`ENV-REPRO`/`TRI-REPO`). `fix(...)` must be a separate commit referencing a `BUG-xxx` registered in `tracking/bug-log.md` (enforced by `check_commit_msg.py`).
- Write commit messages in English by default.
- One commit per logical change. Version bumps travel with their doc edits; never mix unrelated edits.
- Before committing, pass 1 run of `python tools/verify.py` (with `--bootstrap` if `matumc` changed) and paste actual output into the delivery note. **Authorized commit fast-path**: When the user replies "提交" / "commit" and code/tests are unchanged since the green run (including docs-only handoffs), run `git add` + `git commit` directly (relying on `.githooks/pre-commit`)—**do not** re-run `verify.py` / `test.py` / `bootstrap.py`.
- Default branch is `master` (remote `origin` + `.github/workflows/ci.yml`); see `docs/process/branching-strategy.md`.

---

## 11. Strictly Forbidden

- Fabricating, guessing, or inventing test results, case counts, build output, or error messages.
- Deleting or weakening tests to pass; editing `tests/results.json` or `report.html` to hide failures.
- Using `--no-verify` to skip hooks; weakening `tools/check_docs.py` to bypass gates.
- Introducing platform dialect into `src/ir/`; using `#ifdef _WIN32` outside `src/platform/`.
- Writing non-artifact content to `stdout` (corrupts bootstrap pipes).
- Bulk-killing via `taskkill /IM` / `pkill -f`; running `rm -rf` on unverified paths.
- Running `git commit` / `push` / branch ops without authorization.
- Treating license/notice files under `platform/` as ordinary editable code.
- Putting ephemeral runtime numbers (case counts, timings, coverage %) in non-status docs.

---

## 12. When You Find an Inconsistency

Code/doc drift happens. Follow this fixed procedure:

1. **Stop**—do not fix it inline. Decide what is right: `charter.md` invariants → ADR rationale → existing test assertions.
2. **Log it** in `tracking/bug-log.md` (`BUG-xxx`) with symptom, location, verdict, and suggested fix.
3. **Classify**: doc wrong → L0/L1 (fix + bump if in whitelist); code breaks invariant → L2 (ADR or fix card); invariant itself wrong → L3 (user approval).
4. **Report** under a dedicated "Discovered Inconsistencies" section in the delivery note—fixed or pending, never silently swallowed.
5. **Do not expand scope** unless the inconsistency directly blocks the current task.

---

## 13. Pre-Delivery Checklist

- [ ] If `src/**/*.{c,h}` changed, ran `python tools/format.py <files>` before final verification (`verify.py` checks `format.py --check`)
- [ ] After code freeze, ran 1× `python tools/verify.py` (with `--bootstrap` for `matumc`) green (pasted actual output); after docs-only handoff, ran `python tools/verify.py --gates-only`
- [ ] Added/updated tests map 1:1 to requirement IDs
- [ ] Controlled docs bumped per §9.1; `doc_version.py --check` passed
- [ ] `.ai/sessions/INDEX.md`, `tracking/task-cards/INDEX.md`, and `.ai/STATUS.md` refreshed via `python tools/gen_ai_index.py`
- [ ] Reusable troubleshooting tips added to `.ai/handoff-practices.md` (or noted none)
- [ ] New docs registered in `docs/index.md`
- [ ] Architectural decisions backed by ADRs with correct status
- [ ] `docs/traceability.md` synced (if requirements/tests changed)
- [ ] Real pre-existing bugs found in committed code logged in `tracking/bug-log.md` (`Open` or `Fixed` with card/commit)
- [ ] Session handoff written under `.ai/sessions/`
- [ ] `git diff` contains no unrelated edits
- [ ] Delivery note covers: changes, verification evidence, remaining risks, incomplete items, discovered inconsistencies
- [ ] Explicit user approval obtained before committing

---

## 14. Notifications

Play notification tones at phase boundaries (protocol: `docs/process/notification-protocol.md`):

```powershell
python tools/notify.py --type done        # Task complete, all gates green
python tools/notify.py --type attention   # User decision needed
python tools/notify.py --type fail        # Failure or blocker
```

Only notify at real phase boundaries. Do **not** record notification outcomes in task cards, session notes, or other files.
