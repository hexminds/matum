---
title: Matum Document Versioning and Commit Lock
doc_id: DOC-VERSION
version: 0.9
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# Document Versioning and Commit Lock

**Authority**: `charter.md` I-08, `ADR-0010`. Single source of truth for version bumping rules.

> **One-line rule**: bump `version` once → edit body → `git commit` → only then may you bump again.

## 1. Scope

| Path | Version-Locked | Notes |
| --- | --- | --- |
| `docs/**/*.md` (incl. ADRs, plans, process, ref; excl. `docs/zh-Hans/`) | Yes | English is default source of truth |
| `docs/zh-Hans/**/*.md` (Chinese mirrors) | No | Exempt from version lock; match English `doc_id`/`adr_id`, `version`, and `last_reviewed` |
| `AGENTS.md` | Yes | Same rules as `docs/**` |
| `.ai/sessions/*`, `tracking/task-cards/*`, `tracking/bug-log.md` | No | Tracked by filename and git history |
| Root `README.md`, `CONTRIBUTING.md`, `CHANGELOG.md`, `docs/index.html` | No | Entry/derived files |
| `tools/*`, `src/*`, `tests/*` | No | Tracked by git and `development-status.md` |
| `docs/**/*.html` (legacy copies) | No | `Deprecated` (`ADR-0011`) |

New controlled documents start at `version: 0.1`.

## 2. Version Rules

- Format `major.minor` (`0.1 → 0.2`); `major` reserved for milestone rewrites.
- Every substantive edit bumps **exactly `+0.1`** and updates `last_reviewed` (automated by `--bump`).
- No downgrades, skipped numbers, or manual double bumps (`0.1 → 0.3`).
- **Distinct from product SemVer**: compiler release version lives in `CMakeLists.txt` (`project(matumc VERSION 0.1.0)`), `compiler/matum.toml`, and `CHANGELOG.md` (`MAJOR.MINOR.PATCH`). Product releases follow the procedure in `operations.md` §5; `python tools/version.py --check` (the `version` gate) keeps the three literals aligned, and the compiler identity is printed by `-V`/`--version` as `matumc <X.Y.Z>[+g<rev12>][.dirty]` (ADR-0082 / `FR-38`). Document revisions (`version:` frontmatter) never appear in compiler output.

## 3. State Machine & SOP

```
clean (working tree version == HEAD)
  --[python tools/doc_version.py --bump <files...>]--> pending (HEAD + 0.1)
  --[edit body -> verify.py --docs-only -> git commit]--> clean
```

```powershell
python tools/doc_version.py --check
python tools/doc_version.py --bump docs/requirements.md docs/traceability.md
python tools/verify.py --docs-only
git add -A && git commit -m "docs(req): TC-XXXX short summary"
```

## 4. Common Errors

- Uncommitted pending bump → commit the current round before bumping again.
- Double bump (HEAD `0.1`, working `0.3`) → commit intermediate version or restore from `HEAD` and re-bump once.
- Body edited without bump → run `--bump <file>` and re-stage.
- Version bumped without body edit → revert version or apply the body edit.
- New controlled doc not at `0.1` → set `version: 0.1`.

## 5. Boundaries

- Status transitions (`Draft → Accepted`) count as substantive edits and require `+0.1`.
- Rebase/merge conflicts: reapply body edits onto target `HEAD + 0.1`.
- Rollbacks use `git revert` so versions move forward monotonically.
- Docs-only changes skip build/tests (`tdd-policy.md` §5), never `check_docs.py` or `doc_version.py`.
