---
card_id: TC-0367
title: CM-03 S3: align Linux-host L2 UEFI freestanding object format to COFF64 (`-f win64`)
level: L3
status: Done
owner: funnyddq
created: 2027-01-02
related_fr: [FR-31]
related_adr: [ADR-0031, ADR-0072]
related_task: [T-25]
---

# TC-0367 — CM-03 S3: Linux-host L2 UEFI COFF64 object format

## Goal

Close the last 3 self-hosted `tests/uefi/` failures on Linux (`CM-03` / `NP-13`) by making the L2 compiler's Linux-host `assemble_freestanding_one` emit a Win64/COFF64 object for `--target=uefi`, matching the C11 frontend. Done when `python3 tools/verify.py --bootstrap --force` exits `0` on ubuntu and Windows `python tools/verify.py --bootstrap` remains green.

## Basis

- Measured red baseline on ubuntu (2027-01-02, tatum `6144c789` rebuilt, matum `e7748ad`, `PATH=/usr/local/nasm/bin:/home/neo/src/hexminds/tatum/build/release/bin:$PATH`):
  - `test (stage0)`: **65 suites | 1193/1193 passed | 0 failed** (`abi` 49/49, `uefi` 5/5, `extern_let` 23/23, `compiler_pkg` 43/43, `l2_tmp_isolation` 11/11).
  - `bootstrap (stage1→2→3)` fixed point SHA-256 `4632D6276BD42E1FB466A369DC0BCB06010B8F5E88D6CD5E264559BCAADE09E1`.
  - `test (self-hosted)`: **65 suites | 938/941 passed | 3 failed** — all in `uefi`: `basic_pe32plus`, `custom_entry`, `default_efi_ext`, each `tatum-link: error[LK009]: --reloc and --def are only valid for PE output` / `--subsystem is only valid for PE output`.
- Code evidence:
  - C11 `src/platform/linux/linux_asm.c:206-218` (`PLAT_BUILD_UEFI`): `tatum --syntax=tatum -f win64 -o tmp_obj tmp_asm` followed by `tatum-link --subsystem efi_application --reloc -e EfiMain -o out_path tmp_obj`.
  - L2 `compiler/src/driver.mtm:813-819` (`g_host_linux` branch of `assemble_freestanding_one`): `let fs_fmt: String = "elf64"; if (.bin) { fs_fmt = "bin"; }` — no `g_target_uefi` branch, so `uefi.obj` is assembled as ELF64.
  - L2 `compiler/src/driver.mtm:1422-1464` (`link_uefi_one`) passes `--subsystem efi_application --reloc -e <entry>`, identical to C11.
- Controlled experiment (2027-01-02, ubuntu, same `tests/uefi/efi_basic.s` emitted by C11 `-S`):
  - `tatum --syntax=tatum -f elf64` + `tatum-link --subsystem efi_application --reloc -e EfiMain` → `LK009`, exit 2.
  - `tatum --syntax=tatum -f win64` + same link → exit 0, 1024-byte PE32+ `.efi`.
- Upstream `tatum` `6144c789` includes `04f381bf` (TC-528 / BUG-093), `8af10195` (TC-454 dotted sections), `ab658883` (TC-499 UEFI subsystem), resolving all previously external 7 failures (`abi` 4 + `uefi` 3) on stage0.

## Design Plan (Five Elements)

1. **Changes & files**:
   - `compiler/src/driver.mtm`: in `assemble_freestanding_one`, `g_host_linux` branch, choose `fs_fmt = "win64"` when `g_target_uefi != 0` (and preserve `g_win64_tatum != 0` override), otherwise keep existing `.bin`→`bin` / `.o`→`elf64` derivation.
   - `tracking/bug-log.md`: register the L2 Linux UEFI object-format defect (`BUG-179`) with measured evidence and cross-reference.
   - `docs/development-status.md`, `docs/plan/compiler-maturity-plan.md`: record the new Linux `VERIFY OK` baseline (measured numbers only) and `CM-03` closeout once green; bump `+0.1` per controlled-doc edit.
   - `.ai/sessions/SESSION-20270102-*.md` + `.ai/sessions/INDEX.md`, regenerate `tracking/task-cards/INDEX.md` via `tools/gen_ai_index.py`.
2. **Technical approach**:
   - The UEFI target contract (`ADR-0031`, `tests/uefi/test.py`) requires a zero-import PE32+ `.efi` (MZ/PE, Machine `0x8664`, Magic `0x020B`, Subsystem `10`, `.reloc` present and `IMAGE_FILE_RELOCS_STRIPPED` clear). `tatum-link` rejects PE-only flags when the input object is ELF64. Selecting `-f win64` for the UEFI object aligns L2 with C11's `PLAT_BUILD_UEFI` path without touching `link_uefi_one`, codegen, or any shared lowering.
3. **Compatibility & impact**:
   - Scope limited to Linux-host `--target=uefi`; Windows-host paths (already `-f win64`) and non-UEFI freestanding `.o`/`.bin` paths are unchanged. Darwin-host UEFI remains on its existing `macho64`/`--object-format=win64` derivation with no macOS host available for verification (explicitly recorded as unverified).
   - L2 driver source changes alter the bootstrap fixed-point SHA-256; dual-platform `verify.py --bootstrap` re-measures and records it.
4. **Rejected alternatives**:
   - Drop `--subsystem`/`--reloc` in `link_uefi_one` or emit an ELF image for `uefi` → rejected: breaks `ADR-0031` PE32+ contract and `tests/uefi/test.py` assertions (red line 2, never weaken tests).
   - Skip/branch the 3 `uefi` cases on Linux self-hosted → rejected: turns red to green by weakening coverage.
   - Change `tatum-link` to accept PE flags for ELF input → rejected: external repo is read-only under red line 11, and ELF output cannot satisfy PE32+ `.efi` assertions.
5. **Verification method & expected value source**:
   - ubuntu: `PATH=/usr/local/nasm/bin:/home/neo/src/hexminds/tatum/build/release/bin:$PATH python3 tools/verify.py --bootstrap --force` → expect `VERIFY OK`, gates 9/9 PASS, stage0 `1193/1193`, self-hosted `941/941`, `bootstrap` fixed point stage2==stage3.
   - Windows PowerShell: `python tools/verify.py --bootstrap` → expect `VERIFY OK`, no regression (stage0 `1234/1234`, self-hosted `965/965` at `e7748ad` baseline).
   - Expected values sourced from the measured red baseline above and the executable assertions in `tests/uefi/test.py`, not from memory.

## Acceptance

- [x] Linux `verify.py --bootstrap --force` exits `0` with both frontends 0 failed (79.36s, 1193/1193 + 941/941, fixed point `246F64FD…`).
- [x] Windows `verify.py --bootstrap` exits `0` with both frontends 0 failed (213.21s, 1234/1234 + 965/965, fixed point `D3788D30…`).
- [x] `BUG-179` registered with measured before/after evidence; `CM-03` status and `RISK-02` follow-up updated from real runs.
- [x] No commit/tag/push made without separate user authorization.
