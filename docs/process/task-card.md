---
title: Matum Task Card Rules and Template
doc_id: TASK-CARD
version: 0.6
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Task Card Rules and Template

A task card defines the **authorization boundary** for an implementation task: what may change, on what basis, and what "done" means.

- Naming: `TC-<4-digit-id>-<slug>.md` under `tracking/task-cards/` (permanently retained).
- **Language policy**: new task cards default to **English**; historical Chinese cards remain untouched.

## 1. Rules

- Green-zone edits (formatting, comments, adding tests) may skip cards; **Yellow zone and above require a card with the five-element design plan before writing implementation code**:
  1. Changes & files (one line per file)
  2. Technical approach (data structures / interfaces / reuse)
  3. Compatibility & impact
  4. At least one rejected alternative with rationale
  5. Verification method & expected-value source
- One card = one logical module or contract.
- "Allowed Files" is a strict whitelist.
- Quote FR acceptance criteria verbatim from `requirements.md`.
- L2/L3 cards require an `Accepted` ADR.
- Record real TDD red/green evidence (command + fail/pass counts).
- Bump controlled docs once per card (`+0.1`) via `doc_version.py --bump`.

## 2. Template

```markdown
---
card_id: TC-0001
title: <one-line goal>
level: L0 | L1 | L2 | L3
status: Draft | Confirmed | Done | Abandoned
owner: funnyddq
created: YYYY-MM-DD
related_fr: [FR-xx]
related_adr: [ADR-NNNN]
related_task: [T-xx]
---

# TC-0001 <one-line goal>

## Goal
<clear to a reader with no prior context>

## Basis
- FR-xx acceptance: "<verbatim from requirements.md>"
- Design / ADR: <LLD §x, ADR-NNNN (Accepted for L2/L3)>

## Design Plan (Five Elements)
1. **Changes & files**: ...
2. **Technical approach**: ...
3. **Compatibility & impact**: ...
4. **Rejected alternative**: ...
5. **Verification & expected results**: ...

## Allowed Files (Whitelist)
- <path>

## Prohibitions
- <task-specific prohibitions + AGENTS.md Red Lines>

## Acceptance Criteria
- [ ] Red stage recorded (command + failures)
- [ ] Green stage recorded (command + passes)
- [ ] `python tools/verify.py` (`--bootstrap` / `--docs-only`) exited `0`
- [ ] `python tools/gen_ai_index.py` refreshed
- [ ] Controlled docs bumped `+0.1` once
- [ ] Task-level DoD checked

## Actual Changes / Deviations
<list files, evidence, bumps, deviations, or "None">
```

## 3. Relationship to Other Records

| Record | Captures | Timing |
| --- | --- | --- |
| Task card | Authorization | Before coding |
| Session handoff | Facts & deviations | After coding |
| Commit message | Traceable index | At commit |
| ADR | Rationale | At decision |
