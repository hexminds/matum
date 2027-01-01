---
title: Matum Branching and Commit Strategy
doc_id: BRANCHING
version: 0.4
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Branching and Commit Strategy

> Authoritative references: `AGENTS.md` §10, `ai-workflow.md` §8, `document-versioning.md`.

## 1. Repository Facts

| Item | Current State |
| --- | --- |
| Remote | Configured (`origin`: `https://github.com/hexminds/matum.git`) |
| Default branch | `master` |
| CI | Enabled (`.github/workflows/ci.yml`; see `operations.md` §5) |
| Gates | Local: `python tools/verify.py` + `.githooks/pre-commit` + `.githooks/commit-msg`; Remote: GitHub Actions |
| Merge permission | Solo maintainer; branch/merge ops are Red-zone actions |

## 2. Branch Naming

- `feat/T-xx-slug` — features
- `fix/BUG-nnn-slug` — bug fixes
- `docs/TC-nnnn-slug` — documentation changes

Always branch from latest `master`, keep short-lived, one card per branch. Solo-maintainer exception: direct commits to `master` are allowed if each commit maps to one card, passes `verify.py`, never force-pushes, and never skips hooks.

## 3. PR Requirements (When Multi-Contributor)

Include task card and FR/ADR/T IDs, use `<type>(<scope>): <ANCHOR> <subject>` (English), pass `verify.py`, bump controlled docs once per PR (`+0.1`), and never force-push or delete `master`.

## 4. Commit Format & Granularity

```
feat(ir): TC-0005 add sret lowering for struct-by-value returns

- generate hidden sret pointer slot in irgen
- push buffer address before call in x64_ir
- add by-value-return test in tests/class
```

One task card per commit; whitelist files only; anchor required immediately after colon (enforced by `tools/check_commit_msg.py`); never use `--no-verify`.

## 5. Version Lock Across Branches

| Scenario | Handling |
| --- | --- |
| Rebase onto `master` | Reapply body changes onto `HEAD + 0.1`, bump once, re-verify |
| Cherry-pick | Recalculate `+0.1` from target branch `HEAD` |
| Parallel branches | Avoid bumping the same controlled doc concurrently |
| Conflict resolution | Keep body edits; recompute version against target `HEAD` |
| Revert | Use `git revert` so versions move forward cleanly |

## 6. Hotfix

See `change-control.md` §7. Use `fix/BUG-nnn-slug`; backfill task card, impact check, ADR (if needed), docs, tests, and session note within 24 hours.
