---
title: Matum Definition of Ready (DoR)
doc_id: DOR
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Definition of Ready (DoR)

> Authoritative references: `ai-workflow.md`, `task-card.md`, `AGENTS.md`. Tasks failing DoR **must not enter implementation** (Green zone exempt).

## 1. DoR vs. DoD

| Dimension | DoR (This File) | DoD (`definition-of-done.md`) |
| --- | --- | --- |
| Timing | **Before** implementation | **Before** closeout/commit |
| Question | Are we ready to start? | Is the work actually complete? |
| Blocks | Under-specified task cards | Unverified changes |

## 2. Preconditions Before Coding

| # | Check | Criterion | Evidence |
| --- | --- | --- | --- |
| 1 | Card confirmed & whitelist explicit | `status: Confirmed`; whitelist & prohibitions filled | `tracking/task-cards/` |
| 2 | FR criteria quoted verbatim | Copied from `requirements.md` | Card "Basis" |
| 3 | Level & ADR need classified | L0–L3 stated; round up if unsure | `AGENTS.md` §6 |
| 4 | ADR is `Accepted` | Required for L2/L3 | `ai-workflow.md` §3 |
| 5 | Context reads listed | ≤ 6 core docs actually read | Card "Context" |
| 6 | Red test plan included | Test name, expected failure, command | `tdd-policy.md` |
| 7 | Fixed-point impact assessed | Yes/No; if Yes, plan `bootstrap` run | `ADR-0004` |
| 8 | Environment ready | `build.py` & `check_docs.py` work | `operations.md` §1 |
| 9 | Human approval recorded | Yellow+ upfront; L3 requires `funnyddq` | Card & handoff |

## 3. Trimming by Level

- **L0**: 1, 2, 3, 6, 8, 9 required (4 & 7 may be trimmed).
- **L1**: 1–9 (5 may be brief).
- **L2**: All 1–9 + `Accepted` ADR + impact check.
- **L3**: All 1–9 + `Accepted` ADR + explicit approval + full impact check.

## 4. When DoR Fails

Stop before writing implementation code, keep the card `Draft`, list missing items, return to the blocking step (clarify, re-classify, draft ADR, add red test plan, or fix environment), and log the bounce in the session note. Never bypass by writing code first or downgrading L2 to L1.

## 5. Checklist Template

```markdown
## DoR Checklist
- Card: TC-xxxx     Level: L0 | L1 | L2 | L3
- Refs: FR-xx / ADR-NNNN / T-xx
- Approved by: ____   Date: YYYY-MM-DD   Result: Pass / Bounce (reason: ____)
- [ ] 1 Card Confirmed, whitelist & prohibitions filled
- [ ] 2 FR criteria quoted verbatim
- [ ] 3 Level & ADR need determined
- [ ] 4 L2/L3 ADR is Accepted (ID: ____)
- [ ] 5 Context recorded (<= 6 docs)
- [ ] 6 Red test: case ____ / command ____
- [ ] 7 Fixed-point impact: Yes / No
- [ ] 8 Build & check_docs ready
- [ ] 9 Human approval recorded
```
