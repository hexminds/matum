---
title: macOS First-Class Hosted Target Plan (Route A)
doc_id: MACOS_HOSTED_PLAN
version: 0.6
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# macOS First-Class Hosted Target Plan (Route A)

This plan turns the 2026-12-27 macOS host failure analysis into an executable plan for **Route A: macOS as a first-class hosted target (Tatum Mach-O + Darwin runtime)**, gated by `ADR-0054` and sliced as `MAC-01`–`MAC-14`.

> Role: `source_of_truth: false` (derived execution plan). Authoritative phases & gates: [plan/roadmap.md](./roadmap.md); platform matrix: [operations.md](../operations.md) and [charter.md](../charter.md); measured numbers: [development-status.md](../development-status.md); defects: [tracking/bug-log.md](../../tracking/bug-log.md).

---

## 1. Goals, Scope, and Non-Goals

### 1.1 Goals
1. **Usable host**: on macOS x86_64 (Darwin), `matumc` compiles, assembles, and links **Mach-O executables** that run natively (stdio, argv, exit codes, file and process primitives).
2. **All suites green**: `python3 tools/test.py --compiler build/debug/matumc` passes with 0 failures and **no added skips or weakened assertions**.
3. **Dual-frontend parity**: C11 (`src/`) and L2 (`compiler/src/`) both support macOS; L2 fixed point and `tools/verify.py --bootstrap` pass on macOS (`I-05`).
4. **Zero regression**: Windows full baseline does not regress; Linux platform paths remain unchanged.

### 1.2 Scope
- macOS x86_64 hosted target (`-f macho64` objects + `tatum-link` executables).
- New `src/platform/macos/`; `CMakeLists.txt` `APPLE` branch; host capability detection in test framework.
- Darwin runtime: entry, exit, memory/I/O syscalls, and Win32-surface shims required by `compiler/`.
- Tool invocation flags, extensions, path-length caps, and error mappings per host.

### 1.3 Non-Goals
- **arm64 / Apple Silicon** native target (initial phase is x86_64 only; arm64 requires a separate ADR).
- Mach-O dynamic linking, `.dylib`, Frameworks, `.app` bundles.
- Notarization / Developer ID signing (local ad-hoc signing only if required by OS policy).
- macOS `x64-freestanding` / UEFI targets (separate plan).
- Editing sibling repos (`tatum`, `atalanta`, etc.) directly — use `.ai/inbox/` handoffs.
- Zero third-party dependencies (`docs/technology-selection.md`).

### 1.4 Invariants
Preserve `I-01`–`I-12`: no dialect in `src/ir/` (`I-02`), single semantic pass (`I-03`), external assembler/linker (`I-04`), dual-frontend parity (`I-05`), platform isolation in `src/platform/` (`I-12`).

---

## 2. Baseline Analysis (2026-12-27)

- `build.py` and pure-Python test runner work on macOS; `tatum --syntax=tatum -f macho64` + `tatum-link -e _start` produces runnable Mach-O binaries.
- Root causes of the initial failures:
  1. Non-Windows reused `src/platform/linux/` (emitting ELF64/Linux syscalls → `Exec format error`).
  2. Missing POSIX shims (e.g., `SetEnvironmentVariableA`) for `compiler/` package builds.
  3. Test fixtures hard-coded Windows COFF64/MASM/`cmd /c`/`.asm` assumptions.
  4. Bochs 2.7 dialect mismatch on `port_e9_hack` and `MATUM_GIT` missing-tool error mapping.
  5. Cross-platform `inline_asm.c` Tatum rendering bugs (`rip`/`lea`) and `outpath` suffix/cap diagnostics.
  6. L2 frontend lacked a Darwin host target.

---

## 3. Target Architecture (Route A)

- **Platform layer (`src/platform/macos/`)**: `platform_macos.c`, `macos_asm.c`, `macos_asm.h`; `tatum --syntax=tatum -f macho64 -o <obj>` → `tatum-link -e <entry> -o <exe>`; temp dirs cleaned on all exit paths (`ADR-0052`); `platform_asm_ext()` returns `.s`.
- **Runtime & codegen**: Mach-O underscore symbols, Darwin syscalls (`0x2000000 + num`, carry-flag error), `src/lib/stdio_darwin.mtm`, and Darwin Win32-surface shims (including `SetEnvironmentVariableA`).
- **Dual-frontend & test platformization**: L2 Darwin host target in `compiler/src/main.mtm` and `codegen_x64.mtm`; host-capability queries in `tests/scripts/test_runner.py`.

---

## 4. Slice Table (`MAC-01`–`MAC-14`)

| Slice | Wave | Level | Precondition | Primary Scope | Acceptance |
| --- | --- | --- | --- | --- | --- |
| MAC-01 | P0 | L2 | — | `ADR-0054`; `charter.md`, `operations.md`, `development-status.md`, `plan/risks.md`, `index.md` | ADR-0054 `Accepted`; doc gates green |
| MAC-02 | P0 | L0/L1 | — | Lock reproducible macOS failure baseline & Windows baseline commands | No tests modified; baseline recorded |
| MAC-03 | P1 | L2 | MAC-01 | `tests/scripts/test_runner.py` host capabilities & `meta.json` | Host fields queryable; Windows unchanged |
| MAC-04 | P1 | L2 | MAC-03 | `tests/freestanding/`, `extern_let/`, `x64_os/` (`TC-0192`) | Green on both macOS & Windows without skips |
| MAC-04b | P1 | L2 | MAC-03 | `tests/abi/`, `os_primitives/`, `defer/`, `stack_phase/`, `sys_exec/`, `multimod/` (`TC-0193`) | Green on both macOS & Windows without skips |
| MAC-05 | P1 | L1 | MAC-03 | `tests/rom8086/` Bochs probing; `git` missing-tool diagnostic | Same assertion strength on both platforms |
| MAC-06 | P2 | L2 | MAC-01 | `src/platform/macos/*`, `CMakeLists.txt` `APPLE` branch, `tools/build.py` | Mach-O `matumc` builds & `--help` works |
| MAC-07 | P2 | L2 | MAC-06 | Target descriptor, Darwin syscalls/entry/exit, `src/lib/stdio_darwin.mtm` | `HelloWorld` runs on macOS; Windows asm unchanged |
| MAC-08 | P2 | L2 | MAC-07 | Darwin Win32-surface shims (incl. `SetEnvironmentVariableA`) | `matumc --manifest compiler/matum.toml` builds & runs |
| MAC-09 | P2 | L1/L2 | MAC-01 | `src/backend/inline_asm.c` (`rip`/`lea`), `src/main.c` outpath diagnostics | `asm` & `outpath` green on both platforms |
| MAC-10 | P3 | L2 | MAC-01, MAC-07 | L2 Darwin host target (`TC-0194`, Done) | L2 emits runnable Mach-O; Stage1→2→3 matches |
| MAC-11 | P3 | L2 | MAC-10 | `tools/{build,test,bootstrap}.py`, `tests/compiler_pkg/`, `l2_tmp_isolation/` | `compiler_pkg` & L2 suites green on macOS |
| MAC-12 | P4 | L1 | MAC-04–11 | `tests/hosted_smoke/` (Mach-O/PE32+/ELF64 header + run) | Green on all 3 platforms, zero skips |
| MAC-13 | P4 | L1 | MAC-12 | `.github/workflows/ci.yml` macOS x86_64 job + doc sync | CI parses; doc gates green |
| MAC-14 | P4 | L1 | MAC-12, MAC-13 | Closeout verification & `development-status.md` | `verify.py --bootstrap` prints `VERIFY OK` |

### 4.1 Dependency Graph

```mermaid
flowchart TD
    M01["MAC-01 ADR-0054 & docs"] --> M03["MAC-03 Host caps"]
    M01 --> M06["MAC-06 Platform macos"]
    M01 --> M09["MAC-09 Cross-platform bugs"]
    M02["MAC-02 Baseline"] --> M03
    M03 --> M04["MAC-04 Fixtures 1"]
    M03 --> M04B["MAC-04b Fixtures 2"]
    M03 --> M05["MAC-05 Bochs / git"]
    M06 --> M07["MAC-07 Darwin runtime"]
    M07 --> M08["MAC-08 Darwin shims"]
    M07 --> M10["MAC-10 L2 Darwin"]
    M08 --> M11["MAC-11 L2 drivers"]
    M10 --> M11
    M04 --> M12["MAC-12 Smoke"]
    M04B --> M12
    M05 --> M12
    M09 --> M12
    M11 --> M12
    M12 --> M13["MAC-13 CI & docs"]
    M13 --> M14["MAC-14 Closeout"]
```

---

## 5. Final Acceptance Criteria

1. macOS: `python3 tools/test.py --compiler build/debug/matumc` passes with 0 failures and no added skips.
2. macOS: `python3 tools/verify.py --bootstrap` outputs `VERIFY OK`.
3. macOS: `HelloWorld` and a multi-module/file-I/O test emit Mach-O binaries that execute with expected stdout and exit codes.
4. Windows baseline unchanged; Linux builds and key suites do not regress.
5. `check_docs.py` and `doc_version.py --check` both green; `development-status.md` records measured results.

---

## 6. Risks & Mitigations

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Scope/governance changes before ADR | Rule violation | `MAC-01` accepts `ADR-0054` first; per-slice task cards |
| Darwin syscall differences (carry bit, `mmap`, `fork/exec`) | Silent runtime failure | Red→green tests per primitive including error paths |
| Mach-O symbol/relocation gaps in Tatum | Link/run failures | Minimal probes in `MAC-06`; file `.ai/inbox/` handoffs to `tatum` |
| Shared platform code regressing Linux/Windows | Regressions | Hash/result comparisons before & after extraction |
| Weakening assertions during fixture platformization | Lost coverage | Enforce equivalent assertions on both platforms; ban new skips |
| L2 Darwin drift | Broken fixed point | Isolated cards `MAC-10`/`MAC-11` verified by `verify.py --bootstrap` |
| Code signing policy | Exec refused | Ad-hoc sign (`codesign --force --sign -`) only if needed |
| Bochs version differences | Spurious fails | Capability probe with minimal fallback config |

---

## 7. Maintenance

Registered in `docs/index.md` §3.2. Do not record ephemeral test counts here — use `development-status.md`. Substantive edits bump `version` by `+0.1`.
