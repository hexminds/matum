---
title: Matum AI Collaboration Workflow
doc_id: AI-WORKFLOW
version: 0.8
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# AI Collaboration Workflow

## 0. What This Workflow Solves

The primary failure mode in AI collaboration is not bad code — it is **drift**: session N does not know why session 3 rejected a design, re-implements it, and forks docs from code. Matum treats **docs as contracts**: tests and fixed-point checks judge correctness; ADRs and the Charter judge direction.

## 1. Permission Tiers

| Tier | Meaning | Autonomous | Requires Human Approval |
| --- | --- | --- | --- |
| 🟢 Green | No contract impact | Formatting, comments, tests, verification, **draft** docs/ADRs | Post-hoc review |
| 🟡 Yellow | Implementation only | Approved requirements, internal refactors, optimizations, test cases | **Upfront task card approval** |
| 🔴 Red | Contract or direction | Drafts only | **Mandatory approval**: Charter/invariants/Non-goals, IR or ABI changes, accepting ADRs, gate changes, deleting docs, `--no-verify`, merging `master`, skipping tests, relaxing assertions |

**Hard rule**: AI must never self-approve an ADR it drafted, weaken assertions to turn red green, or alter `charter.md` §3.2 / §5 unprompted.

## 2. Change Levels

| Level | Definition | Examples | ADR Required |
| --- | --- | --- | --- |
| L0 | No contract impact | Bug fix matching spec, comments, formatting, tests, typos | No |
| L1 | Internal implementation | Stack slot layout tweaks, internal helper reorder, doc clarification | No (card optional) |
| L2 | Language/contract/deps/gates | Implicit conversion rules, IR opcodes, `Backend` interface, new deps | **Yes** |
| L3 | Invariants/Non-goals/ABI/Gates | GC, `String` layout, object format switch, Gate criteria | **Yes + `funnyddq` approval** |

When uncertain, round up. See `change-control.md` §3 for the full trigger list.

## 3. Task Lifecycle (8 Steps)

```
1. Intake -> 2. Classify -> 3. Load Context -> 4. Task Card -> 5. Human Approval
          -> 6. Implement (TDD) -> 7. Verify & Sync Docs -> 8. Session Handoff
```

L2/L3 tasks cannot pass Step 5 without an `Accepted` ADR.

## 4. Context Loading Matrix

| Task Type | Must Read | As Needed |
| --- | --- | --- |
| Any task | `AGENTS.md`, `index.md`, `development-status.md`, latest `.ai/sessions/` | — |
| Lexer / parser / literals | `design/keywords.md`, `design/architecture.md` §5–6, FR-01–FR-04 | `design/design.md` |
| Types / casts | `design/design.md`, `low-level-design.md` §4, FR-05–FR-07 | `ADR-0003` |
| Pointers / arrays / structs / classes | `design/design.md`, `design/architecture.md` §6.2, FR-08–FR-11 | `ADR-0008` |
| Lowering / codegen | `implementation/tac-ir-codegen.md`, `low-level-design.md` §2–3 | `design/architecture.md` §7 |
| Backends / platform | `low-level-design.md` §3, `design/architecture.md` §7.1, `ADR-0006`/`0007` | `operations.md` §4 |
| Modules / libpath | `design/architecture.md` §2.3–2.4, `ADR-0005`, FR-17/FR-18 | `design/module-design-deprecated.md` |
| Bootstrap | `ADR-0004`, `tests/bootstrap/test.py`, FR-23 | `design/architecture.md` §8 |
| Test framework | `low-level-design.md` §9, `ADR-0009`, FR-25 | `tests/scripts/test_runner.py` |
| Docs / gates | `process/document-versioning.md`, `ADR-0010`–`0012` | `tools/check_docs.py` |
| Drafting an ADR | `adr/README.md`, `adr/0000-template.md`, `charter.md` §5–6 | Superseded ADRs |

Keep initial reads to **≤ 6 docs**; split tasks if larger.

## 5. Task Card Rules

- No implementation code without a confirmed card (Green zone exempt).
- "Allowed Files" is a strict whitelist; edits outside it are drift.
- Quote FR acceptance criteria verbatim from `requirements.md`.
- One card = one logical module or contract change.

## 6. Implementation Constraints

1. **Test first**: red → green → refactor (`tdd-policy.md`).
2. **Contract first**: check `low-level-design.md` before changing IR/emission.
3. **Reuse glossary terms** (`glossary.md`).
4. **No layer violations** (`I-01`/`I-02`).
5. **Preserve determinism** (no timestamps, randomness, or path leaks).
6. **Do not swallow drift**: log pre-existing discrepancies in the handoff.
7. **Commit granularity**: one task card per commit; bump controlled docs by `+0.1` in the same commit.

## 7. Verification Commands

```sh
python tools/verify.py                     # T3: gates + build + C11 full concurrent tests (writes .verify_stamp.json)
python tools/verify.py --bootstrap         # T4: T3 + matumc fixed point + matumc full 0-Fail
python tools/verify.py --fast              # T2: gates + build + fast regression
python tools/verify.py --category <suite>  # T1: targeted single suite
python tools/verify.py --docs-only         # T0: docs-only gate (aborts if code changed)
python tools/verify.py --gates-only        # T0+: fast doc/index/budget/site gates (handoff check)
```

Do not repeat full test runs when code and tests are unchanged — use `--gates-only` or rely on `.verify_stamp.json` `[SKIP]`.

## 8. Commit & Doc Sync Order

```
<type>(<scope>): <ANCHOR> <subject>
```

Sync order: `ADR (Accepted) → charter/glossary → requirements → technology-selection → HLD → LLD → traceability → plan/risks → status → handoff → commit`.

## 9. Drift Defenses

1. Single source of truth table (`charter.md` §6)
2. Glossary
3. Task card whitelist
4. Mandatory ADR triggers
5. Traceability matrix & coverage checks (`check_docs.py`)
6. TDD + full suite + fixed-point checks
7. Document version lock (`doc_version.py` + `pre-commit`)

## 10. Anti-Patterns (Stop Immediately)

- Writing code before ADR/design on L2/L3 tasks.
- Weakening assertions or adding skips to pass tests.
- Using `--no-verify` to bypass hooks.
- Putting platform dialect into `src/ir/` (`I-02`).
- Skipping the session handoff note or notification cue (`notification-protocol.md`).

## 11. Prompt Templates

Use concise prompts referencing `ai-workflow.md` §3, `task-card.md`, `adr/0000-template.md`, or `ai-workflow.md` §9 for intake, card drafting, implementation, ADR drafting, and doc audits.

## 12. Process Metrics

Target **0** un-carded implementation commits, **0** L2/L3 changes without ADRs, **0** `check_docs.py` failures, **100%** traceability coverage, **100%** session handoffs, **0** untested code commits, and **0** double version bumps.
