---
title: Matum Bootstrap Guide
doc_id: REF-BOOTSTRAP
version: 0.9
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Bootstrap Guide

This guide walks through bootstrapping **`matumc-stage0` → `matumc-stage1` → `matumc-stage2` → `matumc-stage3` → `bootstrap/matumc`**, fixed-point verification, building executables and 8086 ROM images, and running the full test suite on Windows x64.

> Unified stage naming (`matumc-stage{0,1,2,3}` → `bootstrap/matumc`) is defined in `ADR-0081`.

---

## 1. Prerequisites

See `docs/technology-selection.md` and `docs/operations.md` for version tables:
- **Visual Studio / MSVC (x64)** and **Windows SDK** (`cl`, `ml64`, `link`, `kernel32.lib`)
- **CMake** and **Ninja**
- **Tatum toolchain** (`tatum.exe`, `tatum-link.exe`; override via `MATUM_TATUM` / `MATUM_TATUM_LINK`)
- **NASM** and **Bochs** (only for `8086-rom` and `tests/rom8086`)
- **Python 3.10+** (pure Python 3 stdlib scripts)

```powershell
python tools/doctor.py
python tools/setup_hooks.py
```

---

## 2. One-Command Bootstrap (Recommended)

```powershell
# Multi-module bootstrap (binary fixed point; default toolchain: tatum)
python tools/bootstrap.py

# Switch to MSVC (ml64/link) explicitly:
python tools/bootstrap.py --toolchain msvc
```

Pass criteria: exit code `0`, `native bootstrap OK (binary fixed point)`, and `SHA256(matumc-stage2.exe) == SHA256(matumc-stage3.exe)`. Final output binary: `bootstrap\matumc.exe`.

---

## 3. Manual Step-by-Step Walkthrough

1. **Stage 0 (C11 seed compiler)**: `python tools/build.py -c release`
2. **Stage 0 → Stage 1**:
   ```powershell
   $env:MATUM_TOOLCHAIN = "tatum"
   New-Item -ItemType Directory -Force -Path bootstrap | Out-Null
   .\build\release\matumc-stage0.exe --manifest compiler/matum.toml -o bootstrap\matumc-stage1.exe
   ```
3. **Stage 1 → Stage 2**:
   ```powershell
   .\bootstrap\matumc-stage1.exe --manifest compiler/matum.toml -o bootstrap\matumc-stage2.exe
   ```
4. **Stage 2 → Stage 3**:
   ```powershell
   .\bootstrap\matumc-stage2.exe --manifest compiler/matum.toml -o bootstrap\matumc-stage3.exe
   ```
5. **Fixed-point SHA-256 check**:
   ```powershell
   $h2 = (Get-FileHash "bootstrap\matumc-stage2.exe" -Algorithm SHA256).Hash
   $h3 = (Get-FileHash "bootstrap\matumc-stage3.exe" -Algorithm SHA256).Hash
   if ($h2 -ne $h3) { throw "Fixed-point mismatch: $h2 != $h3" }
   Copy-Item "bootstrap\matumc-stage3.exe" "bootstrap\matumc.exe" -Force
   Write-Host "bootstrap OK: $h3"
   ```
6. **Compile programs with `bootstrap\matumc.exe`**:
   ```powershell
   .\bootstrap\matumc.exe tests\basics\HelloWorld.mtm -o bootstrap\hello.exe
   .\bootstrap\hello.exe
   .\bootstrap\matumc.exe --target=8086-rom tests\rom8086\emit_loop.mtm -o bootstrap\emit_loop.bin
   .\bootstrap\matumc.exe --manifest compiler/matum.toml
   ```

---

## 4. Full Testing and Verification Gate

```powershell
python tools/test.py --compiler bootstrap\matumc.exe
python tools/verify.py --bootstrap
```

---

## 5. Troubleshooting

| Symptom | Fix |
| --- | --- |
| `tatum.exe` / `tatum-link.exe` not found | Build `tatum` or set `MATUM_TATUM` / `MATUM_TATUM_LINK` |
| `CMakeCache.txt is different than the directory` | Run `python tools/build.py -c release --clean` |
| `Clean INCOMPLETE` / delete quota warning | Pass `-NoClean` to skip bulk cleanup |
| `nasm failed` on `8086-rom` | Add `nasm.exe` to `PATH` or set `MATUM_NASM` |
