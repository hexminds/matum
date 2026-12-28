---
card_id: TC-0202
title: Eliminate redundant full test runs via --gates-only and .verify_stamp.json cache
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
completed: 2026-12-28
related_adr: []
related_task: [tatum TC-472, atalanta TC-059]
---

# TC-0202 Eliminate Redundant Full Test Runs (`--gates-only` + `.verify_stamp.json`)

## Goal

Eliminate the 2–4x redundant full test runs during feature closeout across the tri-repo workflow by decoupling fast document/index/budget gates from slow build/test/bootstrap runs, and adding a deterministic code-fingerprint stamp (`.verify_stamp.json`) to `tools/verify.py`.

## Design Proposal (5 Elements)

1. **Change points and files**:
   - `tools/verify.py`: add `--gates-only` (runs all fast doc/version/index/budget/site gates without rejecting mixed code+doc workspaces, dedicated to post-Handoff closeout) and `--force` (bypasses `.verify_stamp.json`); compute a deterministic SHA-256 code/test fingerprint (`HEAD` + non-doc modified/untracked files + resolved upstream `tatum`/`tatum-link` size/mtime); write `.verify_stamp.json` on T3/T4 pass and print an explicit `[SKIP]` banner when a subsequent T3/T4 call has an identical fingerprint covered by the stamped tier.
   - `.gitignore`: ignore `/.verify_stamp.json`.
   - `AGENTS.md`: document `--gates-only`, `--force`, and the two-phase closeout rule (freeze code → single T3/T4 run → Handoff docs → `--gates-only` or stamp `[SKIP]`, never re-run full tests for doc-only edits).
   - `docs/process/dev-test-playbook.md`: update §1, §5.1, and §6 to reflect the two-phase closeout workflow, `--gates-only`, `--force`, and `.verify_stamp.json`.
   - `docs/process/definition-of-done.md`: replace stale `verify.ps1` references with `python tools/verify.py` and align with the two-phase closeout rule.
   - `docs/plan/status.md`, `.ai/task-cards/INDEX.md`, `.ai/sessions/SESSION-20261228-14.md`, `.ai/sessions/INDEX.md`, `.ai/handoff-practices.md`, `docs/site/`: closeout status, handoff, generated indexes, and site sync.
2. **Approach**:
   - Keep `--docs-only` unchanged as the strict guard for pure-doc task cards (rejecting code edits).
   - Add `--gates-only` for post-Handoff verification in mixed code+doc workspaces.
   - Exclude only `.verify_stamp.json`, `.ai/**`, `docs/site/**`, and `*.md` from the code/test fingerprint; every source, test, script, CMake, and config file hashes into the fingerprint, alongside `HEAD`, `sys.platform`, and resolved upstream `tatum`/`tatum-link` metadata.
   - Always execute all document gates on every `verify.py` call; only build/test/bootstrap are eligible for stamp reuse when `tier_rank[stamped] >= tier_rank[requested]` and neither `--force`, `--report`, `--no-tests`, `--category`, nor `--fast` is passed.
3. **Compatibility and impact**:
   - Zero impact on compiler behavior, IR, backends, or test assertions.
   - Existing `--docs-only`, `--category`, `--fast`, default T3, `--bootstrap`, `--report`, and `--staged` flags retain backward-compatible behavior.
   - `.verify_stamp.json` is gitignored and never tracked.
4. **Rejected alternatives and why**:
   - **Relaxing `--docs-only` to allow code changes**: rejected because pure-doc task cards rely on `--docs-only` failing fast if a code file was accidentally modified.
   - **Relying only on prose rules in `AGENTS.md` without a stamp**: rejected because different AI clients still conservatively re-run `python tools/verify.py` before commit; machine-enforced `[SKIP]` guarantees zero wasted reruns while keeping skips visible.
   - **Tracking `.verify_stamp.json` in git**: rejected because stamps are machine-local build evidence and would pollute commits.
5. **Verification method**:
   - Run `python tools/verify.py --gates-only` on a mixed code+doc workspace → exit `0` (while `python tools/verify.py --docs-only` still exits `1` when code files are modified).
   - Run `python tools/verify.py` (T3) → builds and runs full C11 suite, writes `.verify_stamp.json`, exits `0`.
   - Modify a `.md` doc (Handoff), re-run `python tools/verify.py` → runs doc gates, prints `[SKIP]`, exits `0` in ~2s without re-running tests.
   - Run `python tools/verify.py --force` (or touch a non-doc file) → invalidates/bypasses stamp and runs full suite (verified via `--help` + unit check of fingerprint invalidation).

## Files Allowed to Change (Whitelist)

- `tools/verify.py`
- `.gitignore`
- `AGENTS.md`
- `docs/process/dev-test-playbook.md`
- `docs/process/definition-of-done.md`
- `docs/plan/status.md`
- `.ai/task-cards/TC-0202-verify-gates-only-and-stamp-cache.md`
- `.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-14.md`
- `.ai/sessions/INDEX.md`
- `.ai/handoff-practices.md`
- `docs/site/`

## Acceptance

- [x] `tools/verify.py` supports `--gates-only`, `--force`, and `.verify_stamp.json` caching with explicit `[SKIP]` output
- [x] `tools/verify.py --docs-only` still rejects code modifications (verified exit `1` on modified `tools/verify.py`)
- [x] `.gitignore` ignores `/.verify_stamp.json`
- [x] `AGENTS.md` (0.12→0.13), `docs/process/dev-test-playbook.md` (0.5→0.6), and `docs/process/definition-of-done.md` (0.2→0.3) updated and version-bumped `+0.1`
- [x] Unit-checked `_is_doc_only_path` (fixed `.lstrip("./")` -> `.removeprefix("./")` pitfall) and `_compute_code_fingerprint`
- [ ] T3 `python tools/verify.py` full pass blocked by pre-existing Windows baseline failures `compiler_pkg/self_compile_fixed_point` and `compiler_pkg/manifest_self_build` (811/813 PASS, 45/46 suites green; logged as `BUG-084`, unrelated to `TC-0202`; stamp correctly NOT written on failure)
- [x] `python tools/verify.py --gates-only` passes (exit `0`) after all Handoff edits
