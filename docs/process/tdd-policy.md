---
title: Matum Test-Driven Development Policy
doc_id: TDD-POLICY
version: 0.7
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Test-Driven Development Policy (TDD)

**Authority**: `charter.md` I-06, `ADR-0009`, `requirements.md` FR-25.

## 1. Three Hard Rules

| # | Rule | Enforcement |
| --- | --- | --- |
| T-1 | Every language feature has at least one test; every new `compile_error` branch asserts diagnostic text | Review + traceability |
| T-2 | Write a failing test first (red), implement (green), then refactor | Red/green evidence on task card |
| T-3 | Run `python tools/verify.py` once before closing out code changes (`--docs-only` for pure Markdown) | `verify.py` + `pre-commit` |

Skipping tests, weakening assertions, or editing expected outputs to mask failures violates `AGENTS.md` Red Lines.

## 2. Red → Green → Refactor

```powershell
python tools/test.py -c basics   # 1. Red: expect FAIL or compile error
python tools/build.py            # 2. Green: implement minimal fix
python tools/test.py -c basics   #    expect PASS
python tools/verify.py           # 3. Refactor + full verification
```

## 3. Case Types & Assertions

| Type | Asserts | Expected-Value Source |
| --- | --- | --- |
| `run` | Exit code + exact stdout | Manual derivation / spec (never copy compiler output) |
| `run_input` | Same, with stdin | Manual derivation / spec |
| `compile_error` | Non-zero exit + stderr substring | Diagnostic contract (`low-level-design.md` §6) |

Rules: one semantic point per case; cover happy path, boundary, and error path; when a language upgrade invalidates an old positive test, convert/retain the forbidden pattern as a `compile_error` and minimally migrate the positive test to preserve intent.

## 4. Command Table

| Command | Purpose |
| --- | --- |
| `python tools/test.py -c <suite>` | Single-suite fast TDD loop |
| `python tools/test.py --fast` | Concurrent fast regression (skips slow suites) |
| `python tools/verify.py` | Gates + build + full C11 suite (no HTML report) |
| `python tools/verify.py --report` | Adds `results.json` + `report.html` + AST/IR/SSA dumps |
| `python tools/verify.py --docs-only` | Docs-only gate |
| `python tools/bootstrap.py --mode l2` | L2 12-module fixed-point check |

## 5. Docs-Only Exemption

`verify.py --docs-only` checks `git diff --name-only` and allows skipping build/tests only when all changed files are under `docs/**`, `AGENTS.md`, `README.md`, or `.ai/**`. Any `.c`/`.h`/`.mtm`/`.py`/`.js`/`.json`/`CMakeLists.txt` aborts `--docs-only`. `check_docs.py` and `doc_version.py` are never exempted.

## 6. Failure Triage Order

1. Isolate with `python tools/test.py -c <suite>`.
2. Inspect Token/AST/IR in `tests/test_reports/report.html`.
3. Dump assembly: `matumc -S -c out.asm x.mtm`.
4. Dump IR: `matumc --ir -S -c out.asm x.mtm`.
5. `git bisect` for regressions. Never start by weakening assertions or passing `--no-verify`.
