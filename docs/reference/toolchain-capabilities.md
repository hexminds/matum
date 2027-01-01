---
title: Matum Toolchain and Bootstrap Capabilities
doc_id: REF-TOOLCHAINS
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Toolchain and Bootstrap Capabilities

> Overview of **retained, default, and retired** multi-toolchain bootstrap paths. Companion to [bootstrap-guide.md](./bootstrap-guide.md); live runtime numbers live only in [development-status.md](../development-status.md).

## 1. History

| Stage | Milestone | Key Tools |
| --- | --- | --- |
| 1 | First Windows bootstrap (C → native → native) | `cl`, `ml64`, `link` |
| 2 | Windows `matumc` bootstrap via Tatum (`tatum --syntax=masm -f win64`) | `tatum`, `tatum-link` |
| 3 | First Linux bootstrap (GCC/CMake `stage0`) | `gcc`, `cmake` |
| 4 | Linux Tatum-native `matumc` bootstrap | `tatum --syntax=tatum -f elf64`, `tatum-link` |

## 2. Capability Retention Matrix

| Capability | Status | Switch | Section |
| --- | --- | --- | --- |
| Windows MSVC (`ml64`/`link`) bootstrap | Retained (non-default) | `python tools/bootstrap.py --toolchain msvc` | §3.1 |
| Windows Tatum (`masm`) `matumc` bootstrap | Retained (default) | `python tools/bootstrap.py --toolchain tatum` | §3.2 |
| Linux GCC `stage0` | Retained | `python tools/bootstrap.py` `stage0` (CMake) | §3.3 |
| Linux Tatum-native `matumc` bootstrap | Retained (default) | `python tools/bootstrap.py --asm-dialect tatum` | §3.4 |
| Linux NASM compatibility fallback | Retained | `python tools/bootstrap.py --asm-dialect nasm` | §3.4 |
| 8086 real-mode ROM (NASM `-f bin`) | Retained | `--target=8086-rom` | §3.5 |
| GNU `as` (GAS) assembly path | **Closed** | — | §4 |

## 3. Path Details

- **Windows MSVC**: `--toolchain msvc` routes through `ml64 /nologo /c` + `link.exe` (`src/platform/windows/win_masm.c` checks `MATUM_TOOLCHAIN=msvc`).
- **Windows Tatum**: default `--toolchain tatum` uses `tatum --syntax=masm -f win64` + `tatum-link` ([ADR-0021](../adr/0021-win64-crt-free-and-tatum-bootstrap.md); relies on COFF64 long-symbol fix `BUG-064`).
- **Linux GCC stage0**: builds only the C11 host compiler binary; all `.asm → .o → exe` steps go through `tatum`.
- **Linux Tatum-native + NASM fallback**: default `--asm-dialect tatum` uses `tatum --syntax=tatum -f elf64` + `tatum-link -e _start` ([ADR-0041](../adr/0041-linux-tatum-native-bootstrap.md)); `--asm-dialect nasm` remains as fallback.
- **8086 ROM**: `--target=8086-rom` emits flat 64 KB ROMs via `nasm -f bin` ([ADR-0014](../adr/0014-8086-real-mode-target.md)).

## 4. Closed Path: GNU `as` (GAS)

Early MSYS2 GNU `as` syntax probes are closed and not claimed as a delivery target (`src/backend/backend_gas.c` is a historical filename now emitting Tatum-native ELF64 syntax).

## 5. Default Pipelines

| Platform | Stage 0 | Assembler | Linker | Bootstrap |
| --- | --- | --- | --- | --- |
| Windows | CMake (MSVC `cl`) | `tatum --syntax=masm -f win64` | `tatum-link` | `stage0` + `matumc` |
| Linux | CMake (GCC) | `tatum --syntax=tatum -f elf64` | `tatum-link -e _start` | `stage0` + `matumc` |

## 6. Related Documents

- [bootstrap-guide.md](./bootstrap-guide.md)
- [roadmap.md](../plan/roadmap.md)
- [development-status.md](../development-status.md)
- [ADR-0021](../adr/0021-win64-crt-free-and-tatum-bootstrap.md), [ADR-0040](../adr/0040-linux-x64-freestanding.md), [ADR-0041](../adr/0041-linux-tatum-native-bootstrap.md)
