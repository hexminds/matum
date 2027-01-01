---
card_id: TC-0357
title: Move project tracking records out of .ai/ and docs/ into tracking/
level: L2
status: Done
owner: funnyddq
created: 2027-01-01
related_fr: []
related_adr: []
related_task: []
---

# TC-0357 Move project tracking records out of `.ai/` and `docs/` into `tracking/`

## Goal
Separate project-level, uncontrolled tracking/audit records (`task-cards/`, `bug-log.md`, `perf-baseline.md`, `development-log.md`) from AI collaboration runtime state (`.ai/`) and controlled specification docs (`docs/`) by relocating them under a new top-level `tracking/` directory.

## Basis
- Explicit user approval on 2027-01-01 choosing Option B (`tracking/`) and moving all four items together.
- Fixes existing drift between `AGENTS.md` §9.1 (which claimed `development-log.md` is excluded from controlled docs) and `tools/doc_version.py` (which scanned all `docs/**/*.md`).

## Design Plan (Five Elements)
1. **Changes & files**:
   - `git mv`: `.ai/task-cards` → `tracking/task-cards`, `.ai/bug-log.md` → `tracking/bug-log.md`, `.ai/perf-baseline.md` → `tracking/perf-baseline.md`, `docs/development-log.md` → `tracking/development-log.md`.
   - Tools: `tools/check_commit_msg.py`, `tools/check_docs.py`, `tools/check_context_budget.py`, `tools/gen_ai_index.py`, `tools/verify.py`, `tools/governance.json`.
   - Entry/protocol & active docs: `AGENTS.md`, `.ai/README.md`, `tracking/perf-baseline.md`, active `docs/` files referencing moved paths (with `+0.1` version bumps), and matching `docs/zh-Hans/` mirrors.
2. **Technical approach**: Keep `.ai/` strictly for AI collaboration runtime (`inbox/`, `sessions/`, `handoff-practices.md`, `STATUS.md`, `README.md`). Point tooling constants directly to `tracking/`. Leave historical `SESSION-*.md` and closed `TC-*.md` untouched.
3. **Compatibility & impact**: `.ai/inbox/` (Red Line #11 cross-repo convention) is unchanged. `docs/doc_version.py` and `docs/gen_docs_site.py` no longer need special exclusions for tracking logs or 350+ task cards.
4. **Rejected alternative**: Option A (moving `.ai/task-cards`, `.ai/bug-log.md`, `.ai/perf-baseline.md` into `docs/`). Rejected because `doc_version.py`, `gen_docs_site.py`, and `check_docs.py` assume everything under `docs/` is a controlled doc registered in `docs/index.md` and rendered into `docs/site/`.
5. **Verification & expected results**: Run `python tools/gen_ai_index.py`, `python tools/check_docs.py --selftest`, `python tools/check_commit_msg.py --selftest`, `python tools/check_context_budget.py --selftest`, and `python tools/verify.py --gates-only` — all exit `0`.

## Allowed Files (Whitelist)
- `tracking/**` (relocated from `.ai/` and `docs/`)
- `.ai/README.md`, `.ai/STATUS.md`
- `AGENTS.md`
- `tools/check_commit_msg.py`, `tools/check_docs.py`, `tools/check_context_budget.py`, `tools/gen_ai_index.py`, `tools/verify.py`, `tools/governance.json`
- Active `docs/**/*.md` referencing the moved paths (with version bump) and matching `docs/zh-Hans/**/*.md` mirrors

## Prohibitions
- Do not move or alter `.ai/inbox/`.
- Do not rewrite historical `TC-*.md`, `SESSION-*.md`, or `development-log.md` entries.
- Do not commit without explicit user approval.

## Acceptance Criteria
- [x] All four items relocated via `git mv` into `tracking/`
- [x] Tooling updated and selftests pass
- [x] `AGENTS.md`, `.ai/README.md`, and active docs updated and bumped once
- [x] `python tools/gen_ai_index.py` refreshed
- [x] `python tools/verify.py --gates-only` exited `0`

## Actual Changes / Deviations
- Relocated `.ai/task-cards`, `.ai/bug-log.md`, `.ai/perf-baseline.md`, and `docs/development-log.md` to `tracking/` via `git mv`.
- Updated `tools/check_commit_msg.py`, `tools/check_docs.py`, `tools/check_context_budget.py`, `tools/gen_ai_index.py`, `tools/verify.py`, and `tools/governance.json`.
- Updated `AGENTS.md`, `.ai/README.md`, `tracking/perf-baseline.md`, and active `docs/` + `docs/zh-Hans/` references (controlled English docs bumped `+0.1` via `doc_version.py --bump`).
- Fixed existing drift where `docs/development-log.md` was listed as excluded in `AGENTS.md` §9.1 but still scanned by `tools/doc_version.py` and `tools/gen_docs_site.py`.
- Normalized `docs/zh-Hans/index.md` line endings from CRLF to LF (24,599 B → 24,369 B) to satisfy the 24 KB context budget gate.
- `.ai/inbox/` unchanged (Red Line #11). Historical `TC-*.md`, `SESSION-*.md`, and `development-log.md` entries untouched.
