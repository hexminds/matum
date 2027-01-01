---
title: Matum Design, Review, Development & Testing Playbook
doc_id: DEV-TEST-PLAYBOOK
version: 0.11
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Design, Review, Development & Testing Playbook

End-to-end engineering workflow for **Design → Review → Develop → Tiered Testing → Closeout & Commit**, shared by human and AI collaborators.

> Role: `source_of_truth: false` (operational playbook). Invariants: [charter.md](../charter.md); TDD: [tdd-policy.md](./tdd-policy.md); AI workflow & DoD: [ai-workflow.md](./ai-workflow.md), [definition-of-done.md](./definition-of-done.md); measured numbers: [development-status.md](../development-status.md).

---

## 1. End-to-End Flow

```mermaid
flowchart LR
    S1["1. Design<br/>Level / ADR / 5-element card"] --> S2["2. Pre-Review<br/>ADR Accepted / Whitelist"]
    S2 --> S3["3. Implement (TDD)<br/>Red -> Code -> --category/--fast"]
    S3 --> S4["4. Verify<br/>python tools/verify.py [--bootstrap]"]
    S4 --> S5["5. Code Review<br/>Invariants / diff check"]
    S5 --> S6["6. Handoff & Gates<br/>sessions/INDEX + --gates-only"]
    S6 --> S7["7. Commit<br/>Approval + hooks"]
    S7 --> S8["8. Push<br/>tatum -> matum -> atalanta"]
```

Core principles: contract before code; **never** run full `test.py` and then full `verify.py` back-to-back (`.verify_stamp.json` caches passes); zero-setup auto-detection of MSVC/SDK/`tatum`/`matumc`; exit code `0` (0 Failed) is the sole verdict.

---

## 2. Design & Pre-Review

1. Restate requirement & assign L0–L3 (`AGENTS.md` §3 / §6).
2. Load minimal context (≤ 6 docs: `AGENTS.md`, `.ai/STATUS.md`, latest session, relevant ADR/design).
3. Draft `Proposed` ADR for L2/L3 (never self-approve).
4. Create `tracking/task-cards/TC-XXXX-<slug>.md` with the five-element design plan and file whitelist.
5. Cross-repo requests go only into the target repo's `.ai/inbox/` as five-section handoffs.

---

## 3. Code Review Checklist

1. Minimal diff strictly within whitelist.
2. `src/ir/` free of platform dialect (`I-02`); single semantic pass (`I-03`).
3. Allocation/path bounds checked with unified diagnostics.
4. Byte-identical deterministic output; clean `stdout`.
5. Dual-frontend parity and fixed point (`I-05`).
6. No deleted tests or weakened assertions; real red/green evidence.
7. Controlled docs bumped `+0.1` (`docs/zh-Hans/` exempt); `check_docs` 0 error.
8. C11 formatting (`tools/format.py --check --staged`) and anchored commit message (`tools/check_commit_msg.py`).

---

## 4. Development & L2 Guardrails

Follow TDD (red → green → refactor). When editing `compiler/src/*.mtm`, enforce [low-level-design.md](../low-level-design.md) §12:
- Copy byte slices by value before storing in global state (`diag`).
- Grep all readers when adding enum values/flags to shared tables.
- Filter merged cross-module template lookups with a visibility predicate.

---

## 5. Tiered Testing & Host Capabilities

| Tier | Command | Purpose |
| --- | --- | --- |
| **T0** | `python tools/verify.py --docs-only` | Doc gates only (aborts if code changed) |
| **T0+** | `python tools/verify.py --gates-only` | Doc/index/budget/site gates (allows code diffs; handoff check) |
| **T1** | `python tools/verify.py --category <suite>` | Single-suite TDD loop |
| **T2** | `python tools/verify.py --fast` | Gates + build + fast concurrent regression |
| **T3** | `python tools/verify.py` | Gates + build + full C11 concurrent suites (writes `.verify_stamp.json`) |
| **T4** | `python tools/verify.py --bootstrap` | T3 + `matumc` fixed point + `matumc` full 0-Fail |
| **Report** | `python tools/verify.py --report` | Adds AST/IR/SSA dumps + `results.json` + `report.html` |

### Host Capabilities (`MAC-03` / `TC-0190`)
Suites query host parameters through `detect_host_caps()` / `get_host_caps()` in [tests/scripts/test_runner.py](../../tests/scripts/test_runner.py), overridable via `MATUM_HOST_CAPS` or per-suite `meta.json` `"host_caps"`. Fields: `host_os`, `object_format`, `asm_syntax`, `obj_ext`, `asm_ext`, `exe_ext`, `default_abi`, `arg_regs_int`, `entry_symbol`, `path_list_sep`, `shell_argv`, `bochs_config_dialect`.

Assembly assertion helpers (`asm_has_public`, `asm_has_extern`, `asm_has_extern_fn`, `asm_func_label`, `asm_func_body`, `asm_mem`) match equivalent MASM and Tatum forms without relaxing assertion strength.

---

## 6. Two-Stage Closeout & Commit

1. **Stage 1 (code freeze)**: run **1×** `python tools/verify.py` (with `--bootstrap` if L2 changed); record measured numbers.
2. **Stage 2 (handoff & docs)**: update task card, write `.ai/sessions/SESSION-YYYYMMDD-XX.md`, log bugs, bump controlled docs (`+0.1`), run `python tools/gen_ai_index.py`, regenerate `docs/site/` if present, run `python tools/verify.py --gates-only`, and play `python tools/notify.py --type done`.
3. **Commit & push (only with explicit approval)**: `git add` + `git commit` (hooks run automatically; never `--no-verify`). Push multi-repo changes bottom-up: **`tatum → matum → atalanta`**.
