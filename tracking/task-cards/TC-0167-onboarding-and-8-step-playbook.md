---
card_id: TC-0167
title: Add Matum getting-started, tri-repo overview, and 8-step dev-test playbook
level: L0
status: Done
owner: funnyddq
created: 2026-12-26
related_fr: [NFR-04]
related_adr: [ADR-0010]
related_task: []
---

# TC-0167 Add Matum getting-started, tri-repo overview, and 8-step dev-test playbook

## Objective
Lower onboarding friction for human developers and new AI collaborators by adding bilingual `docs/getting-started.md` and `docs/reference/tri-repo-overview.md` (English source of truth + `docs/zh-Hans/` Chinese mirrors), and upgrading `docs/process/dev-test-playbook.md` to the full 8-step loop (`Design -> Pre-Review -> Implement -> Verify -> Code Review -> Handoff -> Commit -> Push`) with a Code Review checklist, tri-repo push ordering, and pure Python CLI commands.

## Design Proposal (5 Elements)
1. **Change points and files**:
   - `docs/getting-started.md` + `docs/zh-Hans/getting-started.md`: 15-minute quickstart and `src/` (L1) vs `compiler/src/` (L2) source map.
   - `docs/reference/tri-repo-overview.md` + `docs/zh-Hans/reference/tri-repo-overview.md`: one-page guide to the `tatum -> matum -> atalanta` directory layout, data flow, and cross-repo verification loop.
   - `docs/process/dev-test-playbook.md` (`0.2 -> 0.3`): update flowchart to 8 steps, add Code Review checklist and Push order, replace legacy `.ps1` commands with `python tools/*.py`.
   - `docs/00-index.md` (`0.54 -> 0.55`): register the two new English source-of-truth docs and add `getting-started.md` to §1 shortest reading paths.
2. **Approach**: follow the 2026-12-26 bilingual policy (English in `docs/` as single source of truth; Chinese mirror in `docs/zh-Hans/` sharing identical `doc_id` and `version`).
3. **Compatibility and impact**: docs-only change; zero compiler or test runtime impact.
4. **Rejected alternatives**: leaving onboarding buried inside `01-charter.md`/`05-high-level-design.md` was rejected because newcomers need a 15-minute runnable guide and a one-page source map.
5. **Verification method**: `python tools/gen_docs_site.py && python tools/verify.py --docs-only` (exit 0).

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0167-onboarding-and-8-step-playbook.md`
- `.ai/sessions/SESSION-20261226-38.md`
- `.ai/sessions/INDEX.md`
- `.ai/task-cards/INDEX.md`
- `docs/00-index.md`
- `docs/getting-started.md`
- `docs/zh-Hans/getting-started.md`
- `docs/reference/tri-repo-overview.md`
- `docs/zh-Hans/reference/tri-repo-overview.md`
- `docs/process/dev-test-playbook.md`

## Acceptance
- [x] `python tools/verify.py --docs-only` passes (exit 0)
- [x] `docs/zh-Hans/` mirrors pass `check_docs.py` `check_zh_mirrors()` with matching `doc_id`
- [x] `.githooks/pre-commit` and `.githooks/commit-msg` pass on commit
