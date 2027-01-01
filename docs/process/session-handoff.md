---
title: Matum Session Handoff Protocol
doc_id: HANDOFF
version: 0.6
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Session Handoff Protocol

## 1. Purpose

AI session context is discontinuous: **code remains, rationale vanishes**. Session handoffs preserve decisions, deviations, test evidence, and next steps alongside code so rejected ideas aren't re-proposed (`RISK-05`).

## 2. When to Write

Required at the end of every session with edits, before context compaction, upon finishing task card(s), whenever deviations/blockers occur, and before Gates. Exempt for pure read-only Q&A.

- Naming: `SESSION-<YYYYMMDD>-<NN>.md` under `.ai/sessions/` (committed).
- **Language policy**: new session notes default to **English**; historical Chinese notes remain untouched.
- **Timestamps**: ISO 8601 with seconds and offset (`YYYY-MM-DDTHH:MM:SS+08:00`) for moments; `YYYY-MM-DD` for date-only frontmatter fields.

## 3. Template

```markdown
---
session_id: SESSION-YYYYMMDD-NN
date: YYYY-MM-DD
author: <human / AI>
milestone: M7
related_cards: [TC-xxxx]
related_adr: [ADR-NNNN]
status: Complete | Partial | Blocked
---

# SESSION-YYYYMMDD-NN

## Time
<YYYY-MM-DDTHH:MM:SS+08:00> ~ <YYYY-MM-DDTHH:MM:SS+08:00>

## Goal
<one sentence>

## Changes
| File | Change | Ref ID |
| --- | --- | --- |
| <path> | <summary> | FR-xx / T-xx |

## Decisions & Deviations
- <decision/deviation or "None">

## Unresolved / Blocked
- <item or "None">

## Verification Evidence
- Red / Green commands and counts
- `python tools/verify.py` result (or `--bootstrap` / `--docs-only` / `--gates-only`)

## Next Session Entry Point
1. `AGENTS.md`
2. Latest `.ai/sessions/` note
3. Specific next executable action
```

## 4. Opening Protocol

1. Read `AGENTS.md` and `.ai/STATUS.md`.
2. Read the latest `.ai/sessions/` note and its referenced docs.
3. Run `python tools/doc_version.py --check`.
4. Confirm current phase, active card, open questions, and deviations before editing.

## 5. Retention

Keep all notes from the last 30 days and any note containing unresolved deviations or temporary decisions until formally closed.
