---
title: Matum Bootstrap Guide
doc_id: REF-BOOTSTRAP
version: 0.8
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Bootstrap Guide

This guide walks through **three-stage bootstrapping (Stage 0 → Stage 1 → Stage 2 → Stage 3)**, fixed-point verification, building executables and 8086 ROM images, and running the full test suite on Windows x64.

> Two bootstrap modes exist:
> - **L2 multi-module bootstrap (recommended, full compiler)**: 12 Matum modules under `compiler/`, compiled via `--manifest compiler/matum.toml`.
> - **L1 single-file bootstrap (early kernel)**: `matumc.mtm` at repository root.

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
# L2 multi-module bootstrap (12-module fixed point; default toolchain: tatum)
python tools/bootstrap.py --mode l2

# Both L2 and L1 fixed-point checks
python tools/bootstrap.py --mode all

# Switch to MSVC (ml64/link) explicitly:
python tools/bootstrap.py --mode l2 --toolchain msvc
```

Pass criteria: exit code `0`, `native L2 bootstrap OK (12 modules)`, and `l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`. Output binary: `bootstrap\l2_stage3.exe`.

---

## 3. Manual Step-by-Step Walkthrough

1. **Stage 0 (C11 host compiler)**: `python tools/build.py -c release`
2. **Stage 0 → Stage 1**:
   ```powershell
   $env:MATUM_TOOLCHAIN = "tatum"
   New-Item -ItemType Directory -Force -Path bootstrap | Out-Null
   .\build\release\matumc.exe --manifest compiler/matum.toml -o bootstrap\l2_stage1.exe
   ```
3. **Stage 1 → Stage 2**:
   ```powershell
   .\bootstrap\l2_stage1.exe --manifest compiler/matum.toml -o bootstrap\l2_stage2.exe
   ```
4. **Stage 2 → Stage 3**:
   ```powershell
   .\bootstrap\l2_stage2.exe --manifest compiler/matum.toml -o bootstrap\l2_stage3.exe
   ```
5. **Fixed-point SHA-256 check**:
   ```powershell
   for ($i = 0; $i -lt 12; $i++) {
       $h2 = (Get-FileHash "bootstrap\l2_stage2.exe_$i.asm" -Algorithm SHA256).Hash
       $h3 = (Get-FileHash "bootstrap\l2_stage3.exe_$i.asm" -Algorithm SHA256).Hash
       if ($h2 -ne $h3) { throw "Module $i mismatch: $h2 != $h3" }
       Write-Host "module $i OK: $h2"
   }
   ```
6. **Compile programs with `l2_stage3.exe`**:
   ```powershell
   .\bootstrap\l2_stage3.exe tests\basics\HelloWorld.mtm -o bootstrap\hello.exe
   .\bootstrap\hello.exe
   .\bootstrap\l2_stage3.exe --target=8086-rom tests\rom8086\emit_loop.mtm -o bootstrap\emit_loop.bin
   .\bootstrap\l2_stage3.exe --manifest compiler/matum.toml
   ```

---

## 4. Full Testing and Verification Gate

```powershell
python tools/test.py --compiler bootstrap\l2_stage3.exe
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
