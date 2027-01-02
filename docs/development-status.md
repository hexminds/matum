---
title: Matum Current Status
doc_id: STATUS
version: 0.213
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# Current Status

This file is the **single source of truth for latest runtime numbers** (`charter.md` §6, RISK-07), capped at 24 KB. Historical runs and change logs are archived in [development-log.md](../tracking/development-log.md) (append-only).

## 1. Latest Verified Run (2027-01-02)

- **2027-01-02 `TC-0368`: C11 struct→pointer argument decay fixed (`BUG-178`), stage1 no longer miscompiles `str` parameters**:
  - Root cause: `src/ir/irgen.c` `build_call_args` lacked implicit aggregate-lvalue → `pointer(T)`/`ref(T)` address decay that the L2 frontend already implements (`emit_lvalue_addr`), so `compiler/src/codegen_x64.mtm` implicit `ab_str(fn_ab, ...)` calls were lowered as `IR_LOAD` of the struct's first field (`mov eax, dword ptr [rbp-40]` instead of `lea rax, [rbp-40]`), crashing freshly built `stage1` on any `str`/`i128` parameter program. Fix adds the decay branch (with nominal type check) plus matching `resolve_overload` allowance; no IR/ABI/CLI contract change.
  - Red/green: `tests/refs` 23/24 → 24/24 (`test_struct_arg_decay`, expects `13\n4\n3`), `tests/compiler_pkg` 43/44 → 44/44 (`bug178_stage1_str_param` `exit=3221225477` → `exit=0`), `sp_min.mtm` `rc=139` → `rc=0` on rebuilt stage1.
  - **Linux** (ubuntu): `python3 tools/verify.py --bootstrap --force` → `VERIFY OK` (`79.04s`), 10/10 gates PASS; fixed point SHA-256 `81E077FB35DB044E59EB1C7786299201BB991710D9D4338AEA7F2ED97043E71E`; stage0 **1196/1196**, self-hosted **943/943**.
  - **Windows** (PowerShell): `python tools/verify.py --bootstrap` → `VERIFY OK` (`185.80s`), 10/10 gates PASS; fixed point SHA-256 `864F85D45A86872236E19FB63518783A4456FDF99D5CCD767FED306072D24B30`; stage0 **1236/1236**, self-hosted **967/967**.
- **2027-01-02 `TC-0367` / `CM-03` / `NP-13`: Linux full language suite closed on both frontends (`BUG-179` fixed)**:
  - Upstream `tatum` `6144c789` (incl. `04f381bf` / BUG-093 for `BUG-174`, `8af10195` TC-454 dotted sections, `ab658883` TC-499 UEFI subsystem) rebuilt on ubuntu resolves all previously external 7 failures (`abi` 4 + `uefi` 3). L2 `compiler/src/driver.mtm` Linux `assemble_freestanding_one` now selects `-f win64` for `--target=uefi` / `--object-format=win64`, matching C11 `PLAT_BUILD_UEFI` (`BUG-179`).
  - **Linux** (ubuntu, `PATH=/usr/local/nasm/bin:/home/neo/src/hexminds/tatum/build/release/bin:$PATH`): `python3 tools/verify.py --bootstrap --force` → `VERIFY OK` (`79.36s`), gates 9/9 PASS; `bootstrap (stage1→2→3)` fixed point SHA-256 `246F64FD6BB96CB66BDF5A2DC657DFF6FB7DCEA2893FF914DCBBC0CFDF42503C` (stage2==stage3); `test (stage0)` **65 suites | 1193/1193** (`abi` 49/49, `uefi` 5/5, `extern_let` 23/23, `compiler_pkg` 43/43, `l2_tmp_isolation` 11/11, `build_const` 26/26, `version` 13/13); `test (self-hosted)` **65 suites | 941/941** (`uefi` 5/5, `compiler_pkg` 43/43, `build_const` 26/26, `version` 13/13).
  - **Windows** (PowerShell): `python tools/verify.py --bootstrap` → `VERIFY OK` (`213.21s`): gates 9/9 PASS; `bootstrap (stage1→2→3)` fixed point SHA-256 `D3788D30BF985B8B7287505686E03CDE240F09CDB9F0F7962EE45BDE13F77844` (stage2==stage3); `test (stage0)` **1234/1234**; `test (self-hosted)` **965/965**. (An intermediate run during a concurrent local `tatum` rebuild saw `tatum.exe` briefly absent; re-run after rebuild completed was clean.)
- **2027-01-02 `TC-0366` / `ADR-0082` / `FR-38`: build-input constants and product version identity (dual-frontend)**:
  - Both frontends accept repeatable `--build-define NAME=VALUE` and resolve `build_const("KEY")` once during lowering like an equal string literal (hosted `String`; zero-heap `.rdata` in `str`-expected contexts and on `x64-freestanding`; injected bytes never re-lexed), with verbatim-identical diagnostics for source and CLI errors. `-V`/`--version` prints one stdout line `matumc <X.Y.Z>[+g<rev12>][.dirty]` from both `matumc-stage0` and the self-hosted compiler; `--help` no longer hardcodes `v0.0.1`. `tools/version.py` computes the stamp (`--header` write-if-changed, `--check`, `--print`, `build_define_args`); CMake generates the stage0 header under `build/`, `tools/build.py` refreshes it, `tools/bootstrap.py` passes the same triple to every stage, `tools/verify.py` adds the `version` gate and CI `docs-and-governance` runs `version.py --check`. New suites `tests/build_const/` (25 cases) and `tests/version/` (13 cases).
  - **Windows** (`VERIFY OK`): `python tools/verify.py --bootstrap` → gates incl. `version` PASS; `bootstrap (stage1→2→3)` fixed point SHA-256 `AD304569527E3ECE867C3BFF7FB456057A5EA2A02C84931662E4B33AA311BE4D` (stage2==stage3); `test (stage0)` **1234/1234** (`build_const` 25/25, `version` 13/13, `compiler_pkg` 43/43); `test (self-hosted)` **965/965** (`build_const` 25/25, `version` 13/13). `python tools/version.py --check` → `OK version CMakeLists.txt=0.1.0 compiler/matum.toml=0.1.0 CHANGELOG.md=0.1.0 tag=none`; identity measured `matumc 0.1.0+g1c753a30b228.dirty`.
  - `BUG-178` registered (Open): `matumc-stage1` built by C11 stage0 segfaults compiling any program with a `str` parameter (pre-existing at HEAD; stage2/stage3 and self-hosted `matumc` unaffected).
- **2027-01-02 `TC-0365` / CM-12 S2: native SysV default ABI on `linux-x64` + BUG-175 shim port (dual-platform)**:
  - `compiler/src/driver.mtm` calls `codegen_x64::set_default_abi(ast::CALL_ABI_SYSV64())` at both `linux-x64` target resolution points (explicit `--target=linux-x64` and Linux host default). `codegen_target.mtm` `emit_linux_win64_shims` ported to SysV register mapping with `SetEnvironmentVariableA`, env override table, getdents64 directory enum, pipe/fcntl, `CopyFileA`, `TerminateProcess`, `CreateProcessA` `__matum_child_envp` + dup2 stdio, `GetLastError`/`Sleep`; `codegen_runtime.mtm` adds SysV runtime helper variants and Win64→SysV thunks; `codegen_x64.mtm` fixes SysV builtin/indirect-call/dynamic-trait/panic-path and `dynamic(T)` by-value arg passing. ADR-0053 Decision 11 deviation removed; `BUG-175` → Fixed.
  - **Linux** (ubuntu, `PATH=/usr/local/nasm/bin:/home/neo/src/hexminds/tatum/build-release/bin:$PATH`): `tools/bootstrap.py --no-build` fixed point OK, stage2==stage3 SHA-256 `A3B2374430C87ECD73B09B03690867080E10D98000C6EC38016F74B3EED6004E`; `python3 tools/test.py --compiler bootstrap/matumc --include-bootstrap -j 1` → `63 suites | 872/880 passed | 8 failed` (`abi` 44/48 dotted-section 4, `uefi` 2/5 `LK009` 3, `extern_let` 0/1 environment limit) — `compiler_pkg` 43/43 (BUG-175 7 shims green), `dynamic_trait` 11/11, `cfg` 46/46; `python3 tools/verify.py --bootstrap --force` stage0 `1122/1132` (same 8 + `freestanding/atalanta_kex_image` 1 + `tmp_isolation/kex_no_asm_left` 1, all external tatum / KEX environment limits).
  - **Windows** (`VERIFY OK`, from PowerShell): gates 8/8 PASS; `bootstrap (stage1→2→3)` fixed point SHA-256 `2BFABE970A201503D23CFEB7B009F8601FBF7FC0EABD489A1E88BCB442745055` (stage2==stage3); `test (stage0)` **1196/1196**; `test (self-hosted)` **927/927**. L2 `cfg` baselines re-measured (`hw` `338AF918…`, `multi` `90235DF3…`; Win64 thunk symbol renames change `-S` text, assertions unchanged).
- **2027-01-02 matumc Linux host self-hosted suite bring-up (`TC-0364` working tree, dual-platform)**:
  - Fixes Linux-host self-hosted matumc failures measured at `0cb080b`: `870/902` → **`888/902`** on ubuntu (remaining 14 = tatum cross-repo 7 (`abi` `AS153` 4 + `uefi` `LK009` 3) + `BUG-175` `compiler_pkg/shim_*` 7). Changes: Linux host dialect (`codegen_x64::set_linux_x64(1)`) set for all targets mirroring Darwin (`extern_let` 6, `freestanding` 2, `l2_tmp_isolation` 1, `uefi` now reaches tatum link); POSIX dynamic-vtable emission via target-aware emitter helpers (`dynamic_trait` 3); fixture platform gaps (`abi` 4, `cfg` 2, `compiler_pkg` bug159/160 2). macOS shares the corrected POSIX vtable path but was not re-verified.
  - **Linux** (ubuntu, `PATH=/usr/local/nasm/bin:$PATH`): `tools/bootstrap.py` fixed point OK, stage2==stage3 SHA-256 `FEDB21D4DCC8B24671557F3F6A0FDE1F500BCDF1868AC083B71F05EF2F0811EE`; `test.py --compiler bootstrap/matumc --include-bootstrap -j 4` → `63 suites | 888/902 passed | 14 failed` (`abi` 44/48, `uefi` 2/5, `compiler_pkg` 36/43); `test.py --compiler build/release/matumc-stage0 --include-bootstrap -j 4` → `63 suites | 1147/1154 passed | 7 failed` (same tatum 7).
  - **Windows** (`VERIFY OK`, `170.94s`, from PowerShell): gates 8/8 PASS; `build (stage0)` `1.77s`; `bootstrap (stage1→2→3)` 56.65s, `matumc-stage2.exe == matumc-stage3.exe` SHA-256 `3CED12421559D65C63D4C498CA01ABBB9844B10BC0ABE7600F91FC9C77581550` (stage2==stage3); `test (stage0)` **1196/1196**; `test (self-hosted)` **927/927**.
- **2027-01-01 matumc Linux host default-target wiring (`TC-0362` working tree, dual-platform `verify.py --bootstrap --force`)**:
  - Fixes `BUG-171` (20 cases): matumc now probes the Linux host (`/etc/os-release`, `/proc/version`), defaults to `linux-x64` without an explicit `--target=` (mirroring the Darwin-host `darwin-x64` default), invokes `tatum`/`tatum-link`/`nasm` directly (no `cmd /c`) on POSIX hosts, and names manifest intermediates `.s`. No code-generation logic changed — all existing target dispatch and Linux Win32 shim layers reused as-is.
  - **Windows** (`VERIFY OK`, `199.33s`, from PowerShell): gates all PASS; `build (stage0)` `1.79s`; `bootstrap (stage1→2→3)` binary fixed point SHA-256 `03DAFD27F00FDEF91CBC29A25F0DC4C33974BBA174390343064ECB027B605A29` (stage2==stage3; changed vs `TC-0360` baseline `053589E3...` — expected, compiler source changed); `test (stage0)` **1196/1196**; `test (self-hosted)` **927/927**.
  - **Linux** (ubuntu, `PATH=/usr/local/nasm/bin:$PATH`): gates + `build (stage0)` + `bootstrap` all PASS, fixed point SHA-256 `C568A638FBE1FF28D2F3E01E06DB3EEB1AD0011CD0CAEFBCABD1FDF106E2DFC2` (stage2==stage3); `test (stage0)`: **63 suites | 1147/1154 passed | 7 failed** — down from 28 after `TC-0360`: os_primitives_l2 5→0, compiler_pkg 15→0 (`BUG-172` fixture assertions re-branched: `name:` label extraction + measured Tatum-syntax patterns; SysV xmm all caller-saved so no callee-saved save/restore is asserted on Linux; Win64 assertions unchanged, `compiler_pkg` 43/43 both platforms).
  - Remaining 7 all tatum-side (cross-repo handoff delivered, receipt pending): abi 4 = elf64 section-attribute syntax (`AS153`) + branch relaxation (`AS205`); uefi 3 = `efi_application` subsystem (`LK009`).
  - Environment note: nasm 3.02 already exists on the ubuntu host at `/usr/local/nasm/bin` but is absent from non-interactive ssh PATH — prepend it for full-suite runs; no installation needed.
- **2027-01-01 Linux host first full-suite run (`TC-0360` working tree, ubuntu `/home/neo/src/hexminds/matum`, gcc 15.2.0 / cmake 4.2.3 / Python 3.14.4, `python3 tools/verify.py --bootstrap --force`)**:
  - Gates + `build (stage0)` + `bootstrap (stage1→2→3)` all PASS (fixed point 29.70s; stage0 build 4.49s). `docs/site` needed one-time local generation (192 pages, gitignored artifact).
  - `test (stage0)`: **63 suites | 1126/1154 passed | 28 failed** — down from 38 at baseline `89b4705` after `TC-0360` fixes (`BUG-169` missing `#include <errno.h>` blocked the Linux stage0 build; `BUG-170` fixture platform gaps: `freestanding` 29/29, `cfg` 46/46, `extern_let` 23/23 incl. `_start` ELF entry shim, `l2_tmp_isolation` 10/11).
  - All 28 remaining failures classified (no new unknowns): `BUG-171` L2 compiler Linux host branch (`cmd /c tatum` hardcoded + `extern sym:TYPE` dialect rejected by tatum elf64) — 20 cases, `CM-12` S2 scope; tatum elf64 section-attribute syntax (`AS153`) + branch relaxation (`AS205`) + `efi_application` subsystem — 7 cases, cross-repo handoff pending; host missing nasm — 1 case (`l2_tmp_isolation/rom8086_no_asm_left`).
  - Evidence: remote verify log `/tmp/matum_verify_cm03_final.log` (ubuntu), suite runs `freestanding 29/29`, `cfg 46/46`, `extern_let 23/23` via `python3 tools/test.py --compiler build/release/matumc-stage0`.
- **2027-01-01 Windows full baseline re-run (`TC-0360` working tree @ `89b4705` + card changes, `python tools/verify.py --bootstrap --force` from PowerShell)**:
  - exit code `0` (`VERIFY OK`, `174.66s`):
    - Gates: `check_docs` 0 error / 0 warning, `doc_version` 0 error (138 locked docs), `check_copyright` OK (144 files), `check_drift` OK, `gen_ai_index` 3 ok, `check_context_budget` ok, `docs_site_selftest` OK, `docs_site` 0 error, `clang_format` OK.
    - `build (stage0)`: `1.87s`; `bootstrap (stage1→2→3)`: 28 modules binary fixed point, SHA-256 `053589E3E8849953527627BBFB8B68AA17193333EA801D318F89E6856B14A295` (unchanged vs `TC-0359` baseline — no compiler-source change in this card), total `58.32s`.
    - `test (stage0)`: **63 suites | 1196/1196 passed | 0 failed** (`47.91s`).
    - `test (self-hosted)`: **63 suites | 927/927 passed | 0 failed** (`60.07s`).
  - Environment note: verify/tests on Windows must be launched from PowerShell. From a Git Bash parent session, git-for-windows `sh.exe` fatally fails (`NtCreateDirectoryObject ... 0xC0000022`, msys shared-memory collision) and the `git` suite drops to 1/8 — recorded in `docs/process/build-environment-requirements.md`.
- **2027-01-01 Windows local full baseline (`89b4705` incl. `TC-0359`, `python tools/verify.py --bootstrap --force`)**:
  - exit code `0` (`VERIFY OK`, `230.33s`):
    - Gates: `check_docs` 0 error / 0 warning, `doc_version` 0 error (138 locked docs), `check_copyright` OK (144 files, 0 errors), `check_drift` OK (2 files, version=0.1.0), `gen_ai_index` 3 ok, `check_context_budget` ok, `docs_site_selftest` OK, `docs_site` 0 error, `clang_format` OK (1 file).
    - `build (stage0)`: `build/release/matumc-stage0.exe` (`2.33s`).
    - `bootstrap (stage1→2→3)`: 28 modules, `matumc-stage2.exe == matumc-stage3.exe -> matumc.exe`, SHA-256 `053589E3E8849953527627BBFB8B68AA17193333EA801D318F89E6856B14A295` (stage1 38.57s, stage2 21.10s, stage3 20.21s, total 79.88s).
    - `test (stage0)`: **63 suites | 1196/1196 passed | 0 failed** (wall 60.2s; `freestanding` 29/29, `compiler_pkg` 43/43, `x64_os` 16/16).
    - `test (self-hosted)`: **63 suites | 927/927 passed | 0 failed** (wall 75.8s; `freestanding` 21/21, `compiler_pkg` 43/43, `x64_os` 8/8).
  - Covers landed changes through `3e1db8c` (`TC-0358` / `BUG-163`), `7bf6214` (`ADR-0081` active-doc naming sync), and `TC-0359` (`BUG-168` `#[interrupt]` GP register save/restore).
- **2026-12-30–2026-12-31 milestone summary (`TC-0284`–`TC-0289`)**:
  - `TC-0289` (`f1d0392`): ADR-0070 Route A S2 full TinyCC `0.9.28rc` loop (`matumc` + `tatum c8302c62` + `tatum-link`), SHA256 matches GCC 15.2 (`75e0bb40...`). `tatum` `TC-503` (`f8b47ca2`) later verified on Ubuntu `tcc 0.9.28rc`: `109/109`, 0 errors, 0 warnings (`SESSION-20270101-10`).
  - `TC-0288` (`de70957`): TinyCC `0.9.28rc` compiled `matum` stage0 (33/33, 0 errors, 0 warnings) with dual-host cross fixed-point verification.
  - `TC-0284`–`TC-0287`: `--target=uefi` (`NP-07`), `never` (`ADR-0067`), untagged `union` (`ADR-0068`), and `Range(T)`/`RangeInclusive(T)` (`ADR-0069`) landed on both frontends.
- **TC-0240 (NP-09 / ADR-0057 S3)** (2026-12-29, macOS baseline `374e9ae`): `silverfox` macOS 11.7.11 x86_64 49 suites C11 873/873, L2 689/689 green.

## 2. Unverified Surfaces & Open Items

- **Linux host full language suite (`RISK-02` / `NP-13`)**: **Closed (2027-01-02, `TC-0367`)** — both frontends 0 failed on ubuntu (`stage0` 1193/1193, self-hosted 941/941, `VERIFY OK` 79.36s; measured numbers and fixed point in §1). macOS dynamic-vtable POSIX emission and `CM-12` S2b macOS ABI flip remain unverified without a macOS host.
- **CM-10 Linux DWARF `.debug_line` / GDB source-line debugging Closed (2027-01-02 `TC-0363`, tatum `5e8939b8`, `gdb 17.1`, `readelf 2.46`)**: `BUG-174` fixed upstream (`04f381bf`); `src/platform/linux/linux_asm.c` forwards `-g` to `tatum-link` (`BUG-173` Fixed); upstream `e0585079` (`TC-533` / `BUG-094`) makes DWARF `DW_AT_name`/`file_names` follow `%line`'s file name; matum `src/backend/x64_ir.c` emits `%line 1 "<source>"` before the hosted `_start` prologue so tatum's single `file_names` entry resolves to `.mtm` (`BUG-180` Fixed). `ir_ssa/test_cm10_s3_linux_debug_sections` asserts both DWARF sections and `.mtm` CU name (`75/75` PASS); non-`-g` output SHA-256 `995bb1f0d2bbef33435902e31eca6b1d04028b85bb47d0c399abf00ca4da26b1` unchanged (I-05). GDB smoke on ubuntu: `-O0 -g` `break app.mtm:3` stops at `main () at app.mtm:3` with `.mtm` source listing and `bt`/`info line`; `-O1 -g` non-folded `break app_o1.mtm:3` stops at `calc () at app_o1.mtm:3` with `calc`→`main` frames. Residual (out of card): Windows `write_tatum_batch_many` still omits `-g` on `tatum-link`.
- **`matumc` macOS default ABI flip (ADR-0072 Part 2 S2b, deferred)**: `TC-0365` flipped `linux-x64` to SysV and closed ADR-0053 decision 11 deviation; `darwin-x64`/`macos-x64` stays on the Win64 model pending a real macOS host verification card (S2b).
- **SSA fallback paths**: `src/ir/irgen.c` retains 62 `ssa_func->incomplete = 1` sites on paths not expressible in SSA (e.g. 128-bit↔float casts), which fall back to non-SSA lowering. SSA register allocation is wired (`--ssa-regalloc-codegen`, default at `-O1`).
- **Post-push CI**: commits through `afb72ad` are pushed to `origin/master`; the GitHub Actions `build-macos` result on `macos-latest` for them has not been observed locally yet.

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
