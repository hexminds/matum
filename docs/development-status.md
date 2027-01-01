---
title: Matum Current Status
doc_id: STATUS
version: 0.200
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Current Status

This file is the **single source of truth for latest runtime numbers** (`charter.md` §6, RISK-07), capped at 24 KB. Historical runs and change logs are archived in [development-log.md](../tracking/development-log.md) (append-only).

## 1. Latest Verified Run (2026-12-31)

- **2026-12-31 Windows local full baseline (`f1d0392` + P0 check)**:
  - `python tools/verify.py --bootstrap` **exit code 0 (`VERIFY OK`, 163.39s)**:
    - Gates: `check_docs` 0 error / 0 warning, `doc_version` 0 error (125 locked docs), `gen_ai_index` 3 ok, `check_context_budget` ok, `docs_site` 0 error.
    - C11 Release full: **60 suites | 1115/1115 passed | 0 failed** (wall 45.3s; both `sys_exec/exec_and_io` and `compiler_pkg/self_compile_fixed_point` flagged in `TC-0240` pass).
    - L2 13-module binary fixed point: `l2_stage2.exe == l2_stage3.exe` SHA256 `9E367DEA56B93322EE2E83D2F95BA396C5DA0D8105D4BEAC514D80EA6D64F4A7` (bootstrap total 56.40s).
    - L2 full: **60 suites | 872/872 passed | 0 failed** (wall 50.0s).
- **2026-12-30–2026-12-31 milestone summary (`TC-0284`–`TC-0289`)**:
  - `TC-0289` (`f1d0392`): ADR-0070 Route A S2 full TinyCC `0.9.28rc` loop (`matumc` + `tatum c8302c62` + `tatum-link`), SHA256 matches GCC 15.2 (`75e0bb40...`). `tatum` `TC-503` fixed 2 TinyCC warnings; Linux re-verification pending.
  - `TC-0288` (`de70957`): TinyCC `0.9.28rc` compiled `matum` stage0 (33/33, 0 errors, 0 warnings) with dual-host cross fixed-point verification.
  - `TC-0284`–`TC-0287`: `--target=uefi` (`NP-07`), `never` (`ADR-0067`), untagged `union` (`ADR-0068`), and `Range(T)`/`RangeInclusive(T)` (`ADR-0069`) landed on both frontends.
- **TC-0240 (NP-09 / ADR-0057 S3)** (2026-12-29, macOS baseline `374e9ae`): `silverfox` macOS 11.7.11 x86_64 49 suites C11 873/873, L2 689/689 green.
- **Note**: Earlier `TC-0289`/2026-12-31 baseline numbers below reflect pre-`ADR-0081` naming (`l2_stage*`); run `python tools/verify.py --bootstrap` to refresh.

## 2. Unverified Surfaces & Open Items

- **Linux host full language suite (`RISK-02` / `NP-13`)**: C11/Tatum hosted targets, `x64-freestanding` ELF64 (TC-0129), and ADR-0070 TinyCC bootstrap (TC-0288/0289) are verified on Linux, but the full 60-suite run is not yet automated on Linux CI/host (`sys_linux.mtm`, `i128/u128` SysV ABI, Linux `panic`/`#[cfg]` branches pending).
- **`tatum` `TC-503` TinyCC zero-warning re-check**: Receipt `.ai/inbox/2026-12-31-tatum-to-matum-tinycc-s2-receipt.md` awaits re-verification under Ubuntu `tcc 0.9.28rc` (109/109, 0 errors, 0 warnings).
- **`matumc` Linux default ABI drift (ADR-0053 decision 11)**: `matumc` `--target=linux-x64` still defaults to Win64 ABI via `convert_masm_to_linux`; native SysV runtime and default flip await an ADR slice.
- **SSA backend default & regalloc (P1)**: `src/ir/irgen.c` still has 39 `ssa_func->incomplete = 1` sites; `src/backend/x64_ir.c` has not yet wired `ssa_regalloc`.
- **Cloud macOS CI runner (`T-10` / `MAC-13`)**: `build-macos` job in `.github/workflows/ci.yml` awaits remote GitHub runner execution after push.

## 3. Reproduction Commands

```sh
python tools/doctor.py               # Environment check and upstream tatum probe
python tools/verify.py --docs-only   # T0: docs and collaboration gates
python tools/verify.py --fast        # T2: fast regression
python tools/verify.py               # T3: C11 full parallel run
python tools/verify.py --bootstrap   # T4: stage0 full + matumc fixed point + matumc 0-Fail re-check
```

## 4. Maintenance Rules

1. Keep only the latest 1–3 verified snapshots here (≤ 24 KB); archive older entries to [development-log.md](../tracking/development-log.md).
2. Every runtime number must come from an actual command run with its date—never from memory.
