---
title: Matum Change Control and Drift Prevention
doc_id: CHANGE-CONTROL
version: 0.4
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Change Control and Drift Prevention

## 1. Sources of Change

Language adjustments, technical discoveries, user feedback, bug fixes, design defects found during implementation, and toolchain/environment changes all follow the same process — never skip it because a change "looks small."

## 2. Classification Decision Tree

```
Modifies Charter §3.2 Non-goals / §5 invariants / target arch / module ABI / Gate criteria?
  -> Yes: L3 (ADR + funnyddq approval + full impact review)
  -> No:
Modifies language behavior (types, casts, literals, pointer semantics, String layout)?
  -> Yes: L2 (ADR required)
  -> No:
Modifies cross-module contracts (IR opcodes, Backend fields, calling conv, layout, mangling)?
  -> Yes: L2 (ADR required)
  -> No:
Adds/removes deps or changes gate/test/CLI semantics?
  -> Yes: L2 (ADR required)
  -> No:
Internal implementation / structure / wording?
  -> Yes: L1 (task card + doc sync + handoff)
  -> No:  L0 (optional card, post-hoc record)
```

When uncertain, round up.

## 3. Mandatory ADR Triggers

- Adding/replacing/removing dependencies or major upgrades
- Language behavior changes (types, casts, literals, operators, pointers, arrays, struct/class/enum)
- `String`/slice/container layout changes
- IR opcode or platform-boundary changes
- `Backend` interface, ABI, or calling convention changes
- Type layout (size, alignment, field offset) or mangling changes
- Module semantics or library search order changes
- New target platform/architecture or dialect
- Built-in library injection or `src/lib` boundary changes
- Test runner, assertion model, gate criteria, or docs-only exemption changes
- Controlled doc scope, version bump step, or version lock changes
- Charter invariants `I-01`–`I-12` or Non-goal changes

## 4. Impact Checklist (L2/L3 ADR Drafting)

Check `charter.md` §5, `glossary.md`, `requirements.md`, `technology-selection.md` §5, `high-level-design.md`, `low-level-design.md`, `traceability.md`, `adr/README.md`, `plan/{roadmap,risks}.md`, `design/*.md`, `tests/**`, bootstrap fixed point (`ADR-0004`), external C ABI, `security-privacy.md`, `doc_version.py --bump`, and `notification-protocol.md`.

## 5. Doc Sync Order

```
0. python tools/doc_version.py --check (must be clean)
1. python tools/doc_version.py --bump <controlled docs in this batch>
2. ADR (Proposed -> human approval -> Accepted)
3. Charter / glossary (L3 or new terms)
4. Requirements -> 5. Tech selection -> 6. HLD -> LLD
7. Traceability -> 8. Plan / risks / status -> 9. Design & impl
10. Red test -> green impl -> python tools/verify.py
11. Session handoff -> 12. git commit (pre-commit re-checks) -> 13. notify
```

Steps 0, 1, and 12 are never optional.

## 6. Deprecation & Rollback

Mark superseded docs `Deprecated` (ADRs `Superseded`) and point to the replacement — **never delete**. Never reuse IDs (`ADR`, `FR`, `NFR`, `T`, `RISK`, `BUG`, `TC`). Roll back traceability statuses whenever code is reverted.

## 7. Emergency Hotfixes

Fixes unblocking builds/tests may be committed first (`fix` + `BUG-xxx`), but task card, impact check, ADR (if L2/L3), docs, tests, and session note must be backfilled within **24 hours**.

## 8. Change Log

| Date | Change | Level | ADR | Approved By |
| --- | --- | --- | --- | --- |
| 2026-11-15 | Ported lucia docs & governance framework | L2 | ADR-0001, ADR-0010–0012 | funnyddq |
| 2026-11-15 | Demoted HTML copies to legacy; Markdown is single source | L2 | ADR-0011 | funnyddq |
