---
title: Matum Build and Operations
doc_id: OPERATIONS
version: 0.38
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# Build and Operations

This document is the single source for "how to run things": environment, commands, artifacts, known limits, and rollback. Process rules live in `process/` and are not duplicated here.

## 1. Environment Requirements

| Component | Requirement | Check Command |
| --- | --- | --- |
| Windows 10/11 x64 | Windows build, bootstrap, and test platform | — |
| Linux x86_64 | GCC/CMake builds `matumc-stage0`; Tatum native syntax produces regular and freestanding ELF64; Tatum and `tatum-link` run `matumc` bootstrap | `gcc --version`, `cmake --version`, `tatum --help` |
| macOS x86_64 (Darwin) | Accepted as a first-class hosted target (ADR-0054, 2026-12-27; Tatum `macho64` + Darwin runtime), implemented across `MAC` slices in `docs/plan/macos-hosted-target-plan.md`: builds `matumc-stage0` and runs the full suite (including Bochs-executed `rom8086`), fixture portability and `matumc` fixed point are working, CI includes a macOS x86_64 job; `verify.py --bootstrap` closeout remains pending MAC-14 — **do not claim generally available until completed**; measured baseline lives in `development-status.md` §1, §2.1 | `uname -m`, `sw_vers` |
| Visual Studio 2022+ (C++ workload) | Provides `cl`, `ml64`, `link`; measured VS 18 Enterprise / MSVC **14.52.37025** (2026-12-10; previously 14.51.36231) | `python tools/doctor.py` |
| Windows SDK | Provides `rc`, `mt`, and link libraries; measured 10.0.26100 | `where rc` |
| CMake | ≥ 3.21 (measured 4.3.1-msvc1) | `cmake --version` |
| Ninja | Default generator; falling back to the VS generator may trigger MSBuild duplicate-env-key errors | `ninja --version` |
| PowerShell | On Windows used only by `tools/build.py` via `Launch-VsDevShell.ps1` to probe VS env; test framework and all 46 suites are pure Python 3 (`TC-0182`) with no `pwsh` dependency | — |
| Python | ≥ 3.10 (Win/Linux/macOS; build, test, bootstrap, and doc gates use pure Python 3 stdlib; per-platform minimum versions in [process/build-environment-requirements.md](./process/build-environment-requirements.md)) | `python --version` |
| Node.js | ≥ 18 (only needed for test reports) | `node --version` |

On Windows, `tools/build.py`, `tools/doctor.py`, `tools/test.py`, `tools/bootstrap.py`, and `tools/verify.py` auto-load MSVC and the Windows SDK across shells via `vswhere.exe` + `Launch-VsDevShell.ps1`, and append `<repo>/src/lib` to `MATUM_LIB_PATH` (legacy `.ps1` scripts were removed to match `tatum`).

## 2. Common Commands

| Purpose | Command |
| --- | --- |
| **Environment check (recommended first, ~1 s)** | `python tools/doctor.py` (supports `--json` / `--strict`) |
| **Unified verification (full / `matumc` bootstrap / fast / docs-only)** | `python tools/verify.py`, `python tools/verify.py --bootstrap`, `python tools/verify.py --fast`, `python tools/verify.py --docs-only` |
| **Parallel test run (default 6 workers)** | `python tools/test.py`, `python tools/test.py --fast`, `python tools/test.py -c basics,arrays` |
| **Bootstrap & fixed point** | `python tools/bootstrap.py` |
| Build Debug (recommended, auto-loads MSVC + Ninja preset) | `python tools/build.py` |
| Build Release | `python tools/build.py -c release` |
| Build Debug + Release | `python tools/build.py -c both` |
| Build and run tests (Windows) | `python tools/build.py -c release --test` |
| Clean target preset directory and rebuild | `python tools/build.py -c debug --clean` |
| Linux native & NASM compat integration regression | `python3 tests/bootstrap_linux/test.py` |
| Build Linux C11 stage0 | `cmake --build build/debug` |
| Linux regular target, freestanding ELF64 & SysV C ABI interop | `PATH="<Tatum bin>:$PATH" MATUM_COMPILER=build/debug/matumc python3 tests/freestanding/test_linux.py` |
| Documentation checks | `python tools/check_docs.py` (`--selftest` to test rules) |
| Documentation version lock | `python tools/doc_version.py --check` |
| Generate docs site | `python tools/gen_docs_site.py` (outputs to gitignored `docs/site/`) |
| Notification chime | `python tools/notify.py --type done` (`attention` / `fail`) |
| Fetch and verify dependency closure | `matumc --manifest <manifest.toml> --fetch` fetches and verifies the source tree cached under the root project; `matumc --manifest <manifest.toml> --verify-lock <matum.lock>` read-only verifies existing source trees and lockfiles. Both accept `--registry <dir>` |
| Dependency version resolution (read-only, does not write `matum.lock`) | `matumc --manifest <manifest.toml> --resolve` (ADR-0042 3-tier resolution and ADR-0043 declaration-order BFS closure; cross-tier conflicts error without backtracking, printing `resolved=<alias> id=... version=... source=... checksum=...`, see `low-level-design.md` §7) |

Build outputs: `python tools/build.py` (`CMakePresets.json`) always writes to `build/debug/matumc[.exe]` and `build/release/matumc[.exe]` (flat Ninja single-config layout across Windows/Linux/macOS). Test reports go to gitignored `tests/test_reports/{results.json,report.html}`.

Atalanta user objects can be built with `matumc --target=x64-freestanding --user-program -c user.asm -o user.obj user.mtm`.
Static images use `--format=kex --static --pie=no --no-relocations --entry=_start` (requires a Tatum linker supporting static KEX). Matum passes `--target=kex --image-base=0x8000000000 -e _start`, matching Atalanta's load range.

### 2.1 Build–Test Pairing Policy (Debug vs Release)

Core principle: **explicit build–test pairing; never guess implicitly.**

| Entry / Scenario | Build Config | Compiler Used for Tests | Purpose |
| --- | --- | --- | --- |
| `python tools/verify.py --bootstrap` (T4) | `release` (MSVC `/O2`) | Explicit `--compiler build/release/matumc-stage0[.exe]`, also used to build `matumc-stage1` | **Sole performance baseline & dual-frontend comparison**; never mixes with `build/debug/matumc-stage0[.exe]` |
| `python tools/verify.py` (T3) / `--fast` (T2) / `--category` (T1) | `debug` | Explicit `--compiler build/debug/matumc-stage0[.exe]` | Fastest incremental dev build with assertions & symbols; prevents accidentally testing stale `release` |
| Standalone `python tools/test.py` | Does not build | Auto-detect (`--compiler` > `MATUM_COMPILER` > `.matum.local.json` > `build/` artifact) | Useful while debugging `stage0`; pass `--compiler build/release/matumc-stage0[.exe]` explicitly for cross-frontend timing |
| `python tools/bootstrap.py` | Default `release` (`--debug` switches) | `matumc-stage{1,2,3}` have no Debug/Release split | Prints per-stage `[TIME] stage1/2/3`, verifies fixed point, emits `bootstrap/matumc[.exe]` |

- **Timing summary**: `tools/verify.py` prints timing summaries for `build (stage0)`, `bootstrap (stage1→2→3)`, `test (stage0)`, and `test (self-hosted)`.
- **Raw reports stay gitignored**: `tests/test_reports/{results.json,report.html}` are never committed; milestone-level aggregates are recorded in the uncontrolled board `tracking/perf-baseline.md`.

## 3. First-Time Setup

On the first CMake configure (e.g., `python tools/build.py`), `CMakeLists.txt` configures `git config --local core.hooksPath .githooks` (supports regular clones and `git worktree`; preserves custom `core.hooksPath`; skipped in `CI` or with `-DMATUM_INSTALL_GIT_HOOKS=OFF`).

If you only commit docs/scripts before configuring CMake, or want to check hook status, use the pure Python stdlib scripts or clone flag:

```powershell
python tools/doctor.py                # One-shot check of toolchain, SDK, hooks, and tatum capabilities
python tools/setup_hooks.py           # Configure core.hooksPath = .githooks (preserves custom values)
python tools/setup_hooks.py --check   # Check whether core.hooksPath is set to .githooks
# To override local tatum/nasm/bochs paths (gitignored, no global PATH edits):
Copy-Item .matum.local.example.json .matum.local.json
python tools/verify.py --fast         # Cross-platform build + fast regression
```

You can also enable hooks at clone time: `git clone -c core.hooksPath=.githooks <url>`.

## 4. Known Limits and Pitfalls

| Symptom | Cause | Fix |
| --- | --- | --- |
| `CMakeCache.txt is different than the directory ...` | Repo moved/renamed with stale absolute paths in `build/`, or generator changed | Clean and rebuild the preset dir (`python tools/build.py -c debug --clean`) |
| `The C compiler identification is unknown`, path pointing to deleted `...\MSVC\<old>\bin\Hostx64\x64\cl.exe` | **VS upgrade** replaced the MSVC directory (measured 14.51 → 14.52 on 2026-12-10), leaving a stale absolute path in `build/CMakeCache.txt` | Run `python tools/build.py -c debug --clean` and rebuild. Verify via `grep CMAKE_C_COMPILER build/debug/CMakeCache.txt`. Re-verify fixed point with `python tools/bootstrap.py` |
| `No CMAKE_C_COMPILER could be found` or `rc ... no such file` | `vcvars64.bat` relies on `reg.exe` to locate Windows SDK; when blocked, `INCLUDE`/`LIB` miss ucrt/um and `PATH` misses `rc` | Modern `tools/build.py` scans via `vswhere` + `Launch-VsDevShell.ps1`; install missing SDK components if prompted |
| `The C compiler identification is unknown` + MSBuild `MSB6001` (`HTTPS_PROXY` vs `https_proxy`) | Default VS generator invokes MSBuild (.NET), which throws on case-only duplicate env vars | `tools/build.py` uses **Ninja** by default (bypasses MSBuild). Install `ninja` if missing |
| Tests interrupted by host security policy blocking bulk deletes | Host guardrails on batch file deletion | **No longer aborts** (`TC-0004`): failed cleanups log one `[warn]` and continue; leftover dirs under `tests/_test_tmp` can be cleaned manually |
| `.\bootstrap.ps1` warns `Clean INCOMPLETE: tests\_test_tmp` and continues | Best-effort whitelist cleanup reports quota-blocked items; bootstrap warns and overwrites | Expected behavior (`BUG-008`); manually remove `tests/_test_tmp` or skip cleanup |
| `.\bootstrap.ps1` throws `Remove-Item: missing path operand` at `stage1` cleanup | Legacy comma-list positional args dropped in some wrappers (`BUG-005`) | Fixed using explicit `-LiteralPath`; verify you are running current scripts |
| Garbled non-ASCII output | Console encoding | Set UTF-8 console output; `--tokens` escapes control characters |
| On Windows, non-ASCII paths/argv/env depend on system ACP and may garble across locales | Legacy `*A` Win32 calls (ANSI code page, e.g. CP936) coexist with `SetConsoleOutputCP/SetConsoleCP(65001)` (ADR-0055) | ADR-0055 (Accepted): `std.sys` uses UTF-8 everywhere and `sys_win` converts strictly `UTF-8 ↔ UTF-16LE` at `*W` boundaries (returning `InvalidEncoding` on malformed input). Do not claim fixed until S4 completes and passes Windows `verify.py` |
| `bootstrap/matumc.exe` is missing when running self-hosted tests | `bootstrap/` is gitignored | Run `python tools/bootstrap.py` (or `python tools/verify.py --bootstrap`) first |
| `error: ml64/link exceeded 60000 ms and was terminated` | External toolchain step exceeded default 60 s timeout (`BUG-009`) | Raise via `$env:MATUM_MASM_TIMEOUT_MS = 180000`. If only a single case hits it while standalone rerun takes ~2 s, treat as transient (see next row) |
| Single case hits 60 s timeout in full run, passes standalone | Blocked `reg.exe` during `vcvars64.bat` leaves incomplete `LIB`/`PATH`, forcing `matumc` to fall back to per-compile `call vcvars64.bat` | Re-run the suite first. Root fix: ensure `ml64`/`link` are on `PATH` and `LIB` is non-empty so `matumc` logs `skipping vcvars64.bat` |
| `verify.ps1` printed `VERIFY OK` despite `FAILURE: N test(s) failed.` | Historical bug (`BUG-010`): `build.ps1` ignored `$LASTEXITCODE` | Fixed in `TC-0008` (now migrated to pure Python `tools/verify.py`) |
| Experimenting with tight second-level `MATUM_MASM_TIMEOUT_MS` fails spuriously | Budget covers the entire `cmd /c call build.bat` including fallback `vcvars64.bat` (~1.8–2.7 s, occasional >4 s spikes) | Use ≥30 s for experiments; default 60 s is adequate |
| Checking whether `vcvars` was skipped | With `--verbose`, skip prints `asm: ml64/link found in PATH, skipping vcvars64.bat`; fallback locates `vcvars` via `vswhere` absolute path | To test fallback: restrict `PATH` to `System32;Windows` and clear `LIB` |
| Compiled program exits immediately with `-1073741819` (`0xC0000005`) intermittently with no pointers/recursion | Windows demand-committed stack: prologue `sub rsp, N` skipped guard page into uncommitted memory (`BUG-011`, fixed in `TC-0010`) | Check `.asm` for `matum_sp<N>` probe loop when frame ≥4096 bytes |
| Test reports `[TIMEOUT after 60s]` and `FAIL` | Target program hung or blocked on stdin | Adjust with `MATUM_RUN_TIMEOUT_SEC`. Only `limits/test_runaway` (`TimeoutSec=2`) is expected to time out |
| `python tools/test.py` stalls on a case | Possible hang on older binaries/scripts | Check CPU ≈ 0 and missing `.obj` inside `tests/_test_tmp/<Suite>-<pid>/.matum_masm_*/`; kill only the PID you started |
| `tests/rom8086` flashes black console windows (`BUG-017`) | Parent without console spawns child consoles for NASM/matumc/Bochs | `tests/rom8086/test.py` `hidden_console()` passes `CREATE_NO_WINDOW` + `SW_HIDE` on Windows (no-op on POSIX) |
| Modal `WARNING: [CPU0] HLT instruction with IF=0!` blocks desktop (`BUG-018`) | Bochs 3.1 treats `cli` + `hlt` as a modal MessageBox regardless of `nogui` | `smoke_bios.asm` and `backend_8086.c` replace `hlt` with an equal-length `nop` + `jmp` spin |
| Bochs exits immediately with no port `0xE9` output (`port_e9_hack directive: wrong # args` or stops at `<bochs:N>`) | Bochs 2.7 accepts only `port_e9_hack: enabled=1`; debugger builds need `-rc <file>` containing `c` | `tests/scripts/bochs_caps.py` probes dialect and debugger mode at runtime (cached per process, `TC-0191`) |
| Windows Bochs pops modal `PANIC` / `WARNING` dialog (`BUG-089`) | Windows Bochs 3.1 `ask`/`fatal`/`warn` actions open MessageBoxes | Use `SAFE_LOG_LINES` in `tests/scripts/bochs_caps.py` (`panic/error: report`, `warn/info/debug: ignore`) |
| On POSIX, nonexistent `MATUM_GIT` reports `git command failed` instead of `git is not available` | POSIX `platform_run_capture()` collapsed `execvp` failure to `_exit(127)` | Fixed in `TC-0191` using an `FD_CLOEXEC` error pipe returning `-1` |
| On non-Windows hosts, `tests/x64_os` fails at `tatum-link` (`LK013 cannot mix COFF, ELF, Mach-O`) | `isr.asm` builds COFF64 while `x64-freestanding` defaults to host object format | Fixed in `TC-0192`: pass `--object-format=win64` on non-COFF64 hosts |
| macOS Homebrew Bochs cannot find BIOS/VGA ROMs | Homebrew stores ROMs in `<prefix>/share/bochs`, not next to `bin/bochs` | Fixed in `TC-0192`: `get_bochs_rom_dir(bochs)` probes `dirname(bochs)`, `<prefix>/share/bochs`, `/usr/local/share/bochs`, `/opt/homebrew/share/bochs` |
| Tatum Mach-O rejects `#[section(".data.ro_after_init")]` (`OB003` > 15 chars) | Mach-O section names are capped at 15 bytes | On non-COFF hosts use `DOTTED_DATA_SEC` (`.data.ro_init`, 13 bytes) in `tests/abi/test.py` (`TC-0193`) |
| Inline asm global access in Tatum outputs `mov qword [rel out1], r12` | Tatum forbids `ptr` and explicit `rip`; renderer adds `rel` on Tatum | Write `mov qword [out1], r12` in source; assert `mov qword \[(?:rel )?out1\], r12` (`TC-0193`) |
| On POSIX, `sys_exec("cmd /c exit 0")` returns 127 | No `cmd /c` on POSIX; shim runs `/bin/sh -c` | Fixture copies drop `cmd /c` and redirect missing-command stderr (`TC-0193`) |
| `#[naked]` probes hardcoding `rcx` crash on SysV (`exit=-11`/`-10`) | SysV first integer arg is `rdi`, not `rcx` | Non-Win64 hosts generate ABI-matched copies in `tests/defer/test.py`, `tests/stack_phase/test.py`, and `tests/abi/test.py` (`TC-0193`) |
| `matumc` bootstrap fails on macOS (`cmd /c` missing or `kernel32` undefined) | `matumc` previously hardcoded Win64 toolchain | Fixed in `TC-0194`: `--target=darwin-x64` (auto-selected via `host_is_darwin()`), `convert_masm_to_darwin`, Darwin shim, `tatum --syntax=tatum -f macho64`, `tatum-link -e _start -l system` |

> **Historical note**: Legacy `.ps1` scripts (`build.ps1`, `test.ps1`, `verify.ps1`, `bootstrap.ps1`, `setup_env.ps1`) were migrated to pure Python 3 and removed in `TC-0182`; references above are retained only for historical troubleshooting.

### 4.1 Historical Note: Syntax-Checking Legacy GAS Output on Windows (MSYS2 `as`)

This section records the 2026-11-15 GNU `as` syntax probe and does **not** represent the current Linux backend or delivery verification. The current Linux C11 backend uses Tatum native syntax (see §2 and `tests/freestanding/test_linux.py`).

Prerequisite: MSYS2 binutils `as.exe` (`<MSYS2>\usr\bin\as.exe`, target `x86_64-pc-cygwin`, syntax-only).

```powershell
. .\setup_env.ps1
$srcs = Get-ChildItem src -Recurse -Filter *.c |
    Where-Object { $_.FullName -notmatch '\\platform\\windows\\' -and $_.FullName -notmatch '\\string\\' } |
    ForEach-Object { $_.FullName }
New-Item -ItemType Directory -Force -Path tests\_test_tmp\gascheck\obj | Out-Null
cl /nologo /std:c11 /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isrc\platform /Isrc\platform\linux `
   /Fotests\_test_tmp\gascheck\obj\ /Fetests\_test_tmp\gascheck\matumc_gas.exe @srcs

.\tests\_test_tmp\gascheck\matumc_gas.exe -S -c tests\_test_tmp\gascheck\cf.s tests\control_flow\test_control_flow.mtm
& "$env:MSYS2_ROOT\usr\bin\as.exe" tests\_test_tmp\gascheck\cf.s -o tests\_test_tmp\gascheck\cf.o
```

2026-11-15 evidence: **113 compilable cases, zero assembler errors** (syntax only; linking/running requires Linux because `as` targets cygwin/PE).

### 4.2 Second-Compiler Verification with MSYS2 mingw64 GCC

MSVC is the sole required toolchain (`technology-selection.md` §3), while compiling and running with GCC demonstrates standard C11 conformance (verification only, **not** part of the build pipeline).

```powershell
$msys  = "C:\Users\<you>\Tools\msys64"
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$ninja = "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
$env:PATH = "$msys\mingw64\bin;" + $env:PATH

& $cmake -S . -B tests\_test_tmp\gccbuild -G Ninja -DCMAKE_MAKE_PROGRAM="$ninja" `
    -DCMAKE_C_COMPILER="$msys\mingw64\bin\gcc.exe" -DCMAKE_BUILD_TYPE=Release
& $cmake --build tests\_test_tmp\gccbuild
```

2026-11-15 baseline: **0 error / 22 warning, 15 suites exit 0, 130 PASS**; GCC binary 288,478 bytes (MSVC Release 178,176). Not cross-platform evidence (still targets Windows/PE + MASM).

## 5. Release

The remote repository is `https://github.com/hexminds/matum` with CI in `.github/workflows/ci.yml` (`docs-and-governance` + `build-windows` + `build-linux` + `build-macos`). There is no installer; releases are reproducible local artifacts:

1. `python3 tools/verify.py` all green (doc gates + build + full tests); add `--bootstrap` when `matumc` or dual-frontend code changed;
2. Record environment details (MSVC/CMake/Windows SDK or Darwin/Tatum versions) in `development-status.md`;
3. **Version bump (ADR-0082 / `FR-38`, `TC-0366`)**: declare the new product version in exactly three places — `CMakeLists.txt` (`project(matumc VERSION X.Y.Z)`), `compiler/matum.toml` (pure `X.Y.Z`; never `+` metadata), and `CHANGELOG.md` (`## [X.Y.Z] - YYYY-MM-DD`) — add the `[Unreleased]` entries to the new section, then commit and create the matching tag `vX.Y.Z`. `python tools/version.py --check` (the `version` gate in `verify.py` and the `docs-and-governance` CI job) fails when the three literals disagree, when the manifest carries `+` metadata, or when HEAD carries a `vX.Y.Z` tag different from the declared version;
4. **Verify the identity**: rebuild stage0 (`python tools/build.py -c release`) and run `matumc-stage0 --version` / `-V` and `bootstrap/matumc --version` (after `python tools/bootstrap.py`): both must print the same single stdout line `matumc X.Y.Z[+g<rev12>][.dirty]` and exit 0 with empty stderr; `python tools/version.py --print` matches too. `+g<rev12>` appears only when git HEAD is available and `.dirty` only when the tree has uncommitted changes, so a tagged release built from the tag commit prints `matumc X.Y.Z+g<rev12>` (clean tree) and a release tarball without git prints `matumc X.Y.Z`;
5. Artifacts: `build/matumc.exe` (Windows) or `build/debug/matumc` / `build/release/matumc` (POSIX) + `src/lib/`; generated `matum_version.h` lives only in the gitignored build directory and `tools/build.py` refreshes it before every build (unchanged content leaves the header and the object untouched);
6. No code signing (known gap, see `security-privacy.md` §3).

**Guardrails**: the `version` gate (`tools/version.py --check`) runs in `verify.py` and CI; every bootstrap stage receives the same `--build-define MATUM_VERSION/...` triple from `tools/bootstrap.py`; downstream repos that embed matumc's identity are notified through five-section handoff notes under their `.ai/inbox/`.

**CI and remote status**: CI landed in commit `9053079`, and the macOS x86_64 job is authorized by `ADR-0054` Decision 7 (`TC-0198` / `MAC-13`).

## 6. Rollback

| Scenario | Procedure |
| --- | --- |
| Regressed compiler output | Revert to the last known-good commit and rebuild; old `.exe` can coexist with no data migration |
| Language behavior change rejected | `git revert` in a new commit; revert the corresponding row in `traceability.md` to `Implemented` |
| Doc gate false positive (rule too strict) | Update `tools/check_docs.py` via an L2 change; **never** bypass with `--no-verify` |
| Wrong test expectation | Update the test per TDD policy and record red/green evidence on the task card; never weaken real correctness checks |

## 7. Backup and Recovery

- The repository is the sole source of truth; `build/`, `tests/_test_tmp/`, `tests/test_reports/`, and `docs/site/` are reproducible and **not backed up**.
- Both `compiler/` and `src/` must remain buildable; breaking either breaks dual-frontend consistency (`I-05`) and fixed-point reproducibility (`plan/risks.md` RISK-04).
- `.ai/` is **committed**: task cards, session handoffs, and the bug log are audit records and must not be gitignored.

## 8. Runtime Numbers

Case counts, suite counts, and pass rates live solely in `development-status.md` and must be measured by commands (`AGENTS.md` §9). This file records no runtime numbers.
