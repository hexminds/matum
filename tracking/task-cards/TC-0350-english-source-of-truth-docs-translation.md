---
card_id: TC-0350
title: Translate key controlled documents to English source of truth with zh-Hans mirrors
level: L2
status: Done
owner: funnyddq
created: 2027-01-01
related_fr: [NFR-08]
related_adr: [ADR-0010, ADR-0011]
related_task: [TRI-REPO]
---

# TC-0350 Translate Key Controlled Documents to English Source of Truth

## Goal

Translate Matum's active controlled documents (including active `docs/process/*.md` such as `branching-strategy.md`) from Chinese into English as the single source of truth under `docs/` (and `AGENTS.md`), preserving the original Chinese text as read-only mirrors under `docs/zh-Hans/` at matching relative paths (with matching `doc_id` and no separate version bump). Past historical records (`.ai/sessions/`, `.ai/task-cards/`, `.ai/bug-log.md`, `docs/development-log.md`, `docs/design/module-design-deprecated.md`, and historical ADRs) remain untouched.

## Basis

- `AGENTS.md` §9.1: English is the default single source of truth for all new docs; `docs/zh-Hans/` holds optional Chinese mirrors (exempt from `doc_version.py`).
- `docs/process/document-versioning.md`: controlled doc edits bump `version` by `+0.1` per commit cycle via `python tools/doc_version.py --bump`.
- Commit `9a4d73b`: removed `00-`–`09-` numeric prefixes, moved `development-status.md` and `development-log.md` to `docs/` root, eliminated non-ASCII filenames, and split `docs/implementation/compiler-internals.md` out of `docs/design/architecture.md`.

## Change Level & Rationale

**L2** — Cross-document migration of controlled sources of truth (`docs/`, `AGENTS.md`, `docs/zh-Hans/`), affecting onboarding, governance, and specification readability across contributors. No compiler code or invariant (`I-01`–`I-12`) changes.

## Design Plan (Five Elements)

1. **Changes & files (batched)**:
   - **Batch 1 (highest value, core entry & contracts — 6 files)**:
     - `AGENTS.md` → translate to English (mirror optional; keep `<= 24 KB`).
     - `docs/index.md` → English source + `docs/zh-Hans/index.md` mirror (`<= 24 KB`).
     - `docs/charter.md` → English source + `docs/zh-Hans/charter.md` mirror.
     - `docs/glossary.md` → English source + `docs/zh-Hans/glossary.md` mirror.
     - `docs/security-privacy.md` → English source + `docs/zh-Hans/security-privacy.md` mirror.
     - `docs/development-status.md` → English source + `docs/zh-Hans/development-status.md` mirror (`<= 24 KB`).
   - **Batch 2 (core specs & language design — 8 files)**:
     - `docs/requirements.md`, `docs/high-level-design.md`, `docs/operations.md`, `docs/low-level-design.md`
     - `docs/design/keywords.md`, `docs/design/design.md`, `docs/design/architecture.md`, `docs/design/special-syntax.md`
   - **Batch 3 (traceability, tech selection, implementation, reference, active plans)**:
     - `docs/traceability.md`, `docs/technology-selection.md`, `docs/design/memory.md`, `docs/design/philosophy-and-evolution.md`
     - `docs/implementation/memory-implementation.md`, `docs/implementation/tac-ir-codegen.md`
     - `docs/reference/bootstrap-guide.md`, `docs/reference/toolchain-capabilities.md`, `docs/reference/sources.md`
     - Active `docs/plan/*.md` (`roadmap.md`, `milestones.md`, `risks.md`, etc.)
   - **Batch 4 (active governance & process docs — `docs/process/*.md`, 13 files)**:
     - Includes `branching-strategy.md`, `ai-workflow.md`, `change-control.md`, `document-versioning.md`, `definition-of-ready.md`, `definition-of-done.md`, `dev-test-playbook.md`, `environment-reproducibility.md`, `build-environment-requirements.md`, `tdd-policy.md`, `task-card.md`, `session-handoff.md`, `notification-protocol.md`.
   - **Out of scope (historical records preserved untouched)**:
     - `.ai/sessions/*`, `.ai/task-cards/*`, `.ai/bug-log.md` (historical records)
     - `docs/development-log.md` (append-only historical log)
     - `docs/design/module-design-deprecated.md` (deprecated)
     - Historical `docs/adr/0001..0079-*.md`
2. **Technical approach**: Move existing Chinese text to `docs/zh-Hans/<relpath>` with `source_of_truth: false` and matching `doc_id`/`version`/`last_reviewed`; write faithful, concise English translations at `docs/<relpath>` after a single `python tools/doc_version.py --bump <batch-files>`. Preserve all IDs (`I-xx`, `FR-xx`, `NFR-xx`, `ADR-xxxx`, `T-xx`, `RISK-xx`, `BUG-xxx`), code blocks, CLI flags, and relative links verbatim.
3. **Compatibility & impact**: Documentation only. Zero impact on C11/L2 compiler output, tests, or ABI. `check_docs.py` enforces matching `doc_id` between English sources and `docs/zh-Hans/` mirrors and validates all relative links.
4. **Rejected alternative**:
   - *Translate all ~37 files in a single massive commit*: rejected because reviewability suffers, context limits are easily hit, and a single version-lock or link error is harder to isolate. Batching keeps each commit focused, verifiable, and safe to revert.
5. **Verification & expected results**:
   - After each batch: `python tools/gen_docs_site.py && python tools/verify.py --gates-only`
   - Expected: `check_docs: 0 error / 0 warning`, `doc_version: 0 error`, `check_context_budget: ok` (specifically `AGENTS.md <= 24 KB`, `docs/index.md <= 24 KB`), `docs_site: 0 error`, `VERIFY OK (gates-only)`.

## Allowed Files (Whitelist)

- `AGENTS.md`
- `docs/*.md` (excluding `docs/development-log.md`)
- `docs/design/*.md` (excluding `docs/design/module-design-deprecated.md`)
- `docs/implementation/*.md`
- `docs/reference/*.md`
- `docs/plan/*.md`
- `docs/process/*.md` (Batch 4, in scope)
- `docs/zh-Hans/**`
- `docs/site/**` (generated, gitignored)

## Acceptance Criteria

- [x] Batch 1 core English sources exist with matching `docs/zh-Hans/` mirrors (`doc_id` identical, `source_of_truth: false` on mirrors).
- [x] Batch 2, Batch 3a, Batch 3b (`traceability.md`, `technology-selection.md`, `docs/plan/*.md`), and Batch 4 (`docs/process/*.md`) translated to English with matching `docs/zh-Hans/` mirrors.
- [x] All IDs, code blocks, CLI commands, and relative links remain valid and unchanged in meaning.
- [x] Every modified controlled doc is bumped exactly `+0.1` per batch.
- [x] `python tools/verify.py --gates-only` exits `0` with all 7 gates passing.
