---
title: Matum Next-Phase Development Plan (AI Handoff Playbook)
doc_id: NEXT_PHASE_PLAN
version: 0.23
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Next-Phase Development Plan (AI Handoff Playbook)

This document summarizes completed items, active work, and upcoming slices (`NP-01`–`NP-15` plus `T-25` memory model `M1`–`M4`) as of **2026-12-30 (`master` @ `8f6ba6e` / `TC-0240`)**.

> **Archive note (2026-12-31, `CM-04` / `ADR-0074`)**: This document snapshots the `2026-12-30` (`8f6ba6e` / `TC-0240`) plan. Most listed items (`T-25` M1–M4, `NP-07`, `NP-10`, `NP-11`, `NP-14`, `NP-15`) have since landed. **See [compiler-maturity-plan.md](./compiler-maturity-plan.md) for the live cross-session progress board.**

> Role: `source_of_truth: false` (derived execution plan). Authoritative phases & gates: [plan/roadmap.md](./roadmap.md); measured numbers: [development-status.md](../development-status.md); defects: [tracking/bug-log.md](../../tracking/bug-log.md).

---

## 1. Non-Negotiable Red Lines

Read [AGENTS.md](../../AGENTS.md) and [charter.md](../charter.md) before starting:
1. **Invariants `I-01`–`I-12`**: no dialect in `src/ir/` (`I-02`), single semantic pass (`I-03`), dual-frontend parity and fixed point (`I-05`), L2 bootstrap guardrails (`low-level-design.md` §12).
2. **ADR first (`I-10`)**: L2/L3 contract changes require an `Accepted` ADR before editing code.
3. **Strict scope**: one slice per task card with explicit file whitelist; log incidental bugs in `tracking/bug-log.md`.
4. **TDD & truthful evidence**: failing test first, never delete/weaken assertions, explicitly mark unverified surfaces.
5. **Git & cross-repo boundaries**: no `git commit`/`push`/branch ops without user approval; external repos are read-only except new notes in `.ai/inbox/`.

---

## 2. Starting Snapshot (2026-12-30, `8f6ba6e` / `TC-0240`)

- **Wave 1 cleared**: `NP-01` (`BUG-064` cleaned), `NP-02` (`i128`/`u128`, `TC-0164`), `NP-03` (L2 `test_alloc_layer_vec` green).
- **Wave 2 4/5 done**: `NP-04` (`extern let immut` / `#[linker_symbol]`, `TC-0168`), `NP-05` (`panic`/`#[panic_handler]`, `TC-0172`/`0173`), `NP-06` (`#[section]`/`#[export_name]`/`extern "<abi>"`, `TC-0177`–`0179`), `NP-08` (`SL-08`, `TC-0235`). Only `NP-07` (`--target=uefi`) remained at this snapshot.
- **Cross-platform & primitives**: macOS hosted (`ADR-0054`), `std.sys` (`ADR-0055` + `TC-0239`), `#[cfg]` (`ADR-0056` / `TC-0214`), `T-16` closed.
- **Wave 3 2/4 done**: `NP-09` (`TypeId`/`TypeTable`, `TC-0236`/`TC-0240`), `NP-12` (C4 local escape, `TC-0181`).

---

## 3. Priority Waves (Performance > Safety > Control > Simplicity)

```mermaid
flowchart TD
    subgraph P1["P1 Performance: SSA & Regalloc"]
        NP11["NP-11: Block-Argument SSA (ADR-0029)"]
    end
    subgraph P2["P2 Safety: T-25 Memory Model"]
        M1["M1: Definite Init + errdefer"] --> M2["M2: linear"] --> L2SPLIT["sema_mem.mtm"] --> M3["M3: XOR/B1/V1/R1/G1-G3"] --> M4["M4: Alloc/Atomics/noalias"]
    end
    subgraph P3["P3 Control: OS/UEFI & Primitives"]
        NP07["NP-07: --target=uefi"]
        NP10["NP-10: str & rune"]
        NP14["NP-14: T4 remaining types"]
    end
    subgraph P4["P4 Stability & Synergy"]
        WINFIX["Windows regression cleanup"]
        NP13["NP-13: Linux full suite"]
        NP15["NP-15: L2 driver boundary"]
        M5["M5+: tatum+matum synergy"]
    end
    NP11 --> M4
    M4 --> M5
    NP11 --> NP13
```

---

## 4. Executable Slice Summary

- **P1**: `NP-11` (`ADR-0029` Block-Argument SSA lowering → const fold/DCE/inline → linear-scan regalloc).
- **P2**: `T-25` M1 (`ADR-0058`) → M2 (`ADR-0059`) → M3 (`ADR-0060`) → M4 (`ADR-0061`–`0064`).
- **P3**: `NP-07` (`--target=uefi`, `ADR-0031`), `NP-10` (zero-heap `str` and `rune`), `NP-14` (`()`, tuples, `!`, `union`, `Range(T)`), and §7.2 candidates (restricted `comptime`/`static_assert`, packed bitfields, zero-heap `dyn Trait`, minimal DWARF).
- **P4**: Windows local regression cleanup, `NP-13` (Linux full language suite closing `RISK-02`), `NP-15` (L2 driver boundary), and `M5+` (`tatum+matum` synergy).

---

## 5. Standard 8-Step Execution SOP

1. Pick one unblocked slice and read its ADR, LLD, and target code.
2. Confirm ADR is `Accepted` (otherwise draft and await approval).
3. Create `tracking/task-cards/TC-XXXX-<slug>.md` with whitelist and decidable acceptance.
4. Record pre-change baseline test result.
5. TDD red → green across both frontends where required.
6. Run verification once at closeout (`python tools/verify.py`, `--bootstrap`, or `--docs-only`).
7. Bump modified controlled docs (`+0.1`), update `development-status.md` if measured, log bugs, write `.ai/sessions/SESSION-*.md`.
8. Notify (`python tools/notify.py --type done`), report results and unverified surfaces, and wait for commit authorization.

---

## 6. Related Documents

- [plan/roadmap.md](./roadmap.md), [development-status.md](../development-status.md), [plan/risks.md](./risks.md)
- [plan/memory-model-plan.md](./memory-model-plan.md), [plan/type-system-and-utf8-plan.md](./type-system-and-utf8-plan.md), [plan/semver-lock-improvement-plan.md](./semver-lock-improvement-plan.md), [plan/os-language-plan.md](./os-language-plan.md), [plan/os-kernel-plan.md](./os-kernel-plan.md)
- Key ADRs: `ADR-0029`, `ADR-0031`, `ADR-0032`, `ADR-0042`, `ADR-0047`, `ADR-0049`, `ADR-0050`, `ADR-0057`, `ADR-0058`

---

## 7. Historical Shortcomings & Blind Spots (2026-12-30 Snapshot)

At the `8f6ba6e` / `TC-0240` snapshot, six gaps (unoptimized TAC, pending memory safety, missing low-level primitives, missing DWARF, monolithic L2 `codegen_x64.mtm`, and unverified UEFI/Linux surfaces) and four blind spots (restricted `comptime`/`static_assert`, packed bitfields, zero-heap `dyn Trait`, minimal DWARF `.debug_line`) were cataloged here. See [compiler-maturity-plan.md](./compiler-maturity-plan.md) for current completion status.
