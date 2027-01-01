---
title: Matum Current Status
doc_id: STATUS
version: 0.201
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Current Status

This file is the **single source of truth for latest runtime numbers** (`charter.md` §6, RISK-07), capped at 24 KB. Historical runs and change logs are archived in [development-log.md](../tracking/development-log.md) (append-only).

## 1. Latest Verified Run (2027-01-01)

- **2027-01-01 Windows local full baseline (`7bf6214` + `TC-0359` working tree, `python tools/verify.py --bootstrap --force`)**:
  - exit code `0` (`VERIFY OK`, `230.33s`):
    - Gates: `check_docs` 0 error / 0 warning, `doc_version` 0 error (138 locked docs), `check_copyright` OK (144 files, 0 errors), `check_drift` OK (2 files, version=0.1.0), `gen_ai_index` 3 ok, `check_context_budget` ok, `docs_site_selftest` OK, `docs_site` 0 error, `clang_format` OK (1 file).
    - `build (stage0)`: `build/release/matumc-stage0.exe` (`2.33s`).
    - `bootstrap (stage1→2→3)`: 28 modules, `matumc-stage2.exe == matumc-stage3.exe -> matumc.exe`, SHA-256 `053589E3E8849953527627BBFB8B68AA17193333EA801D318F89E6856B14A295` (stage1 38.57s, stage2 21.10s, stage3 20.21s, total 79.88s).
    - `test (stage0)`: **63 suites | 1196/1196 passed | 0 failed** (wall 60.2s; `freestanding` 29/29, `compiler_pkg` 43/43, `x64_os` 16/16).
    - `test (self-hosted)`: **63 suites | 927/927 passed | 0 failed** (wall 75.8s; `freestanding` 21/21, `compiler_pkg` 43/43, `x64_os` 8/8).
  - Covers landed changes through `3e1db8c` (`TC-0358` / `BUG-163`), `7bf6214` (`ADR-0081` active-doc naming sync), and `TC-0359` (`BUG-168` `#[interrupt]` GP register save/restore).
  - Previous same-day baseline at `7bf6214` before `TC-0359`: `227.20s`, fixed point `D0D109DD24B3B993F16328BC4C142F3718F425BEA9CEFD2DF2957179EA96C35A`, stage0 `1195/1195`, self-hosted `926/926`.
- **2026-12-30–2026-12-31 milestone summary (`TC-0284`–`TC-0289`)**:
  - `TC-0289` (`f1d0392`): ADR-0070 Route A S2 full TinyCC `0.9.28rc` loop (`matumc` + `tatum c8302c62` + `tatum-link`), SHA256 matches GCC 15.2 (`75e0bb40...`). `tatum` `TC-503` (`f8b47ca2`) later verified on Ubuntu `tcc 0.9.28rc`: `109/109`, 0 errors, 0 warnings (`SESSION-20270101-10`).
  - `TC-0288` (`de70957`): TinyCC `0.9.28rc` compiled `matum` stage0 (33/33, 0 errors, 0 warnings) with dual-host cross fixed-point verification.
  - `TC-0284`–`TC-0287`: `--target=uefi` (`NP-07`), `never` (`ADR-0067`), untagged `union` (`ADR-0068`), and `Range(T)`/`RangeInclusive(T)` (`ADR-0069`) landed on both frontends.
- **TC-0240 (NP-09 / ADR-0057 S3)** (2026-12-29, macOS baseline `374e9ae`): `silverfox` macOS 11.7.11 x86_64 49 suites C11 873/873, L2 689/689 green.

## 2. Unverified Surfaces & Open Items

- **Linux host full language suite (`RISK-02` / `NP-13`)**: C11/Tatum hosted targets, `x64-freestanding` ELF64 (TC-0129), and ADR-0070 TinyCC bootstrap (TC-0288/0289) are verified on Linux, but the full 63-suite run is not yet automated on Linux CI/host (`sys_linux.mtm`, `i128/u128` SysV ABI, Linux `panic`/`#[cfg]` branches pending).
- **`matumc` Linux default ABI drift (ADR-0053 decision 11)**: `matumc` `--target=linux-x64` still defaults to Win64 ABI via `convert_masm_to_linux`; native SysV runtime and default flip await an ADR slice.
- **SSA fallback paths**: `src/ir/irgen.c` retains 62 `ssa_func->incomplete = 1` sites on paths not expressible in SSA (e.g. 128-bit↔float casts), which fall back to non-SSA lowering. SSA register allocation is wired (`--ssa-regalloc-codegen`, default at `-O1`).
- **Local-only commits / working tree**: `master` is ahead of `origin/master` by 2 (`3e1db8c`, `7bf6214`) and the `TC-0359` + doc-sync working tree is uncommitted; GitHub Actions `build-macos` on `macos-latest` has not run for these yet.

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
