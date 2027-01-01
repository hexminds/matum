---
title: Matum Build Environment Requirements by Platform
doc_id: BUILD-ENV
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Matum Build Environment Requirements by Platform

Single source of truth for **minimum external toolchain versions** required to build, test, and bootstrap Matum on Windows, Linux, and macOS. Other docs (`operations.md`, `technology-selection.md`, `AGENTS.md`, `tools/doctor.py`, `.githooks/*`) defer to this file.

> See [environment-reproducibility.md](./environment-reproducibility.md) and [operations.md](../operations.md) §1 for setup steps and environment sanitization.

---

## 1. Platform × Component Minimum Version Matrix

| Component | Windows 10/11 x64 | Linux x86_64 | macOS x86_64 | Notes |
| --- | --- | --- | --- | --- |
| **Python** | **≥ 3.10** (tested 3.13) | **≥ 3.10** | **≥ 3.10** (tested 3.10.0) | All `tools/*.py` entries use PEP 604 `X \| None` (§2) |
| CMake | ≥ 3.21 (tested 4.3.1) | ≥ 3.21 | ≥ 3.21 | See `operations.md` §1 |
| Ninja | Required | Required | Required | Default build generator |
| C compiler | MSVC VS 2022+ (tested VS 18 / 14.52) | GCC | Clang | See `operations.md` §1 |
| Windows SDK | 10.0.26100 tested | — | — | Windows host only |
| Node.js | ≥ 18 (tested 22) | ≥ 18 | ≥ 18 | Legacy HTML test report only |
| `tatum` / `tatum-link` | Required | Required | Required | Target assembler & linker |
| `nasm` | Optional (8086 only) | Optional | Optional | `rom8086` explicitly skips if absent |
| `bochs` | Optional (`rom8086`/`x64_os`) | Optional | Optional | Suites explicitly skip if absent |

---

## 2. Why Python ≥ 3.10 Is Required

All `tools/*.py` scripts use **PEP 604 union syntax** (`X | None`), introduced in Python 3.10. On Python 3.7–3.9, `py_compile` succeeds lazily, but importing fails immediately with `TypeError: unsupported operand type(s) for |: 'type' and 'NoneType'`. Both `tools/doctor.py` and `.githooks/*` enforce `>= (3, 10)`.

### Install Recommendations
- **Windows**: official python.org installer (3.10+); avoid relying on the Microsoft Store `python3.exe` alias (skipped by pre-commit).
- **Linux**: distro package manager (`apt install python3.10` / `dnf install python3.10`) or `pyenv`.
- **macOS**: `brew install python@3.10` (or newer). Note that macOS CLT `/usr/bin/python3` is 3.7.3 and does not meet the floor.

### Common Pitfalls
- `python` pointing to Python 2.7 → hooks filter for `>= 3.10`.
- `PYTHONPATH` pollution → `tools/env_config.py` strips `PYTHONPATH` and `PYTHONHOME`.
- Windows Store `python3.exe` App Execution Alias → silently fails in non-interactive shells; skipped by hooks.

---

## 3. Related Documents

`operations.md` §1, `technology-selection.md` §3, `AGENTS.md` §8.1, `environment-reproducibility.md`, `tools/doctor.py`, and `.githooks/{pre-commit,commit-msg}`.
