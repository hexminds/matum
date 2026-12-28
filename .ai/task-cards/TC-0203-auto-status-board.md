---
card_id: TC-0203
title: Replace manual status.md closeout with auto-generated .ai/STATUS.md
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
completed: 2026-12-28
related_adr: []
related_task: [tatum TC-473, atalanta TC-060]
---

# TC-0203 Auto-Generated `.ai/STATUS.md` & Zero-Manual-Status Daily Closeout

## Goal

Eliminate the recurring time and token cost of manually rewriting and trimming `docs/plan/status.md` on every task closeout and reading it whole at every session start. Generate a deterministic, compact `.ai/STATUS.md` (<= 6 KB) inside `tools/gen_ai_index.py`, switch session startup to `.ai/STATUS.md` + latest `SESSION`, and demote `docs/plan/status.md` to milestone-only snapshots.

## Design Proposal (5 Elements)

1. **Change points and files**:
   - `tools/gen_ai_index.py`: generate `.ai/STATUS.md` alongside `.ai/sessions/INDEX.md` and `.ai/task-cards/INDEX.md` (and verify it under `--check`). Purely deterministic from repo files (task cards, sessions, `docs/adr/[0-9]*.md`, `.ai/bug-log.md` Open bugs) — no timestamps or git `HEAD` so `--check` never drifts across commits.
   - `tools/check_context_budget.py`: add `.ai/STATUS.md` (6 KB cap) to `RULES`; switch `boot_files()` from `docs/plan/status.md` to `.ai/STATUS.md` (fallback to `docs/plan/status.md` only if `.ai/STATUS.md` does not exist).
   - `AGENTS.md`: update startup reading and closeout checklist so daily L0/L1/L2 tasks no longer manually edit `docs/plan/status.md` or `docs/plan/development-log.md`; only milestone transitions update `docs/plan/status.md`.
   - `docs/process/dev-test-playbook.md`: update Stage 1 startup reading and Stage 5 closeout to use `.ai/STATUS.md` via `python tools/gen_ai_index.py`.
   - `.ai/STATUS.md`, `.ai/task-cards/INDEX.md`, `.ai/sessions/SESSION-20261228-15.md`, `.ai/sessions/INDEX.md`, `docs/site/`: generated outputs and handoff.
2. **Approach**:
   - Keep `.ai/STATUS.md` strictly bounded (counts + active non-Done cards + recent 5 cards + recent 5 sessions + Open bug IDs) so it stays ~2 KB forever and never needs manual trimming.
   - Keep `docs/plan/status.md` intact as a milestone-level snapshot (read on demand, updated only at milestone boundaries).
3. **Compatibility and impact**:
   - Zero impact on compiler code, IR, backends, or language tests.
   - Existing `python tools/gen_ai_index.py [--check]` and `python tools/check_context_budget.py [--boot]` CLI interfaces remain identical.
4. **Rejected alternatives and why**:
   - **Including `git log` / `HEAD` in `.ai/STATUS.md`**: rejected because committing changes `HEAD`, which would immediately make `gen_ai_index.py --check` fail on the next run.
   - **Keeping manual `docs/plan/status.md` in daily DoD with a higher cap**: rejected because it still wastes tokens reading and manually rewriting duplicate prose every commit.
5. **Verification method**:
   - Run `python tools/gen_ai_index.py` → generates `.ai/STATUS.md` (<= 3 KB) and updates both indexes.
   - Run `python tools/gen_ai_index.py --check` → exit `0`.
   - Run `python tools/check_context_budget.py` and `--boot` → exit `0`, showing reduced boot tokens using `.ai/STATUS.md`.
   - Run `python tools/verify.py --gates-only` → exit `0`.

## Files Allowed to Change (Whitelist)

- `tools/gen_ai_index.py`
- `tools/check_context_budget.py`
- `AGENTS.md`
- `docs/process/dev-test-playbook.md`
- `.ai/STATUS.md`
- `.ai/task-cards/TC-0203-auto-status-board.md`
- `.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-15.md`
- `.ai/sessions/INDEX.md`
- `docs/site/`

## Acceptance

- [x] `tools/gen_ai_index.py` generates and checks `.ai/STATUS.md` deterministically (<= 6 KB)
- [x] `tools/check_context_budget.py --boot` uses `.ai/STATUS.md` instead of `docs/plan/status.md`
- [x] `AGENTS.md` (0.13→0.14) and `docs/process/dev-test-playbook.md` (0.6→0.7) updated and version-bumped `+0.1`
- [x] `python tools/verify.py --gates-only` passes (exit `0`)
