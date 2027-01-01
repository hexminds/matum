---
title: Matum Definition of Done (DoD)
doc_id: DOD
version: 0.7
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Definition of Done (DoD)

"Done" does not mean "code written." All three tiers must close before advancing.

## 1. Task-Level DoD

- [ ] Confirmed task card exists; **all modified files are in the whitelist**
- [ ] Change level accurate; L2/L3 has an `Accepted` ADR
- [ ] Related FR acceptance criteria quoted verbatim and met
- [ ] Correctness tasks wrote failing tests first and recorded red output
- [ ] **TDD red/green evidence recorded** (command + fail/pass counts)
- [ ] New language features have paired tests; `compile_error` asserts diagnostic text
- [ ] After code freeze, ran **1×** `python tools/verify.py` (with `--bootstrap` if L2 changed); handoff-only edits used `--gates-only` (or `.verify_stamp.json` `[SKIP]`); docs-only cards attached `--docs-only`
- [ ] Bootstrap fixed point verified when lowering/codegen/`compiler/src/` changed
- [ ] Controlled docs bumped exactly `+0.1` once and pass `pre-commit`
- [ ] Traceability matrix updated (`Covered` / `Partial` / etc.)
- [ ] Affected docs synced per `change-control.md` §5
- [ ] Commit message follows `<type>(<scope>): <ANCHOR> <subject>`
- [ ] Discovered defects logged in `tracking/bug-log.md`
- [ ] Session handoff note written under `.ai/sessions/`
- [ ] No excluded dependency from `technology-selection.md` §5 introduced
- [ ] No Red-zone items touched without approval

## 2. Iteration-Level DoD

- [ ] All task cards in the iteration are `Done` with zero out-of-scope edits
- [ ] Traceability matrix has no empty or dangling IDs
- [ ] `plan/risks.md` trigger signals reviewed
- [ ] Full `python tools/verify.py` passed
- [ ] Controlled doc versions match `HEAD` with no leftover pending bumps

## 3. Milestone-Level DoD (Gate)

- [ ] All Gate checklist items in `plan/roadmap.md` §4 passed
- [ ] 100% traceability coverage; milestone FRs verified
- [ ] ADR statuses valid and indexed; no dangling refs
- [ ] Risk register reviewed and updated
- [ ] `development-status.md` updated with measured command output
- [ ] Gate completion notification cue played

## 4. Doc Sync Table

| Change Type | Must Sync |
| --- | --- |
| New language feature | `requirements.md`, `design/keywords.md`, `traceability.md`, ADR |
| New ADR | `adr/README.md`, `traceability.md`, affected design sections |
| IR / ABI / layout change | `low-level-design.md`, `design/architecture.md`, `traceability.md`, ADR |
| Dependency / tool change | `technology-selection.md` §3–§5, `operations.md`, ADR (L2) |
| Test contract change | `low-level-design.md` §9, `process/tdd-policy.md`, ADR |
| Gate change | `tools/*`, `process/document-versioning.md`, `AGENTS.md` §9, ADR |
| Any controlled doc edit | `--bump` (`+0.1`), `last_reviewed`, same commit |

## 5. Human Review Checklist

Verify: whitelist compliance, `I-01`–`I-12`, glossary terms, no weakened assertions, zero dialect in `src/ir/`, HLD §3 parity, anchored commit message, honest deviation log, real red/green evidence, single `+0.1` doc bump, and notification cue played.
