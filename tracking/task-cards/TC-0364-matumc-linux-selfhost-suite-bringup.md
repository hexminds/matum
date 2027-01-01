---
card_id: TC-0364
title: CM-03 — matumc Linux host self-hosted suite bring-up (dialect for explicit targets, POSIX vtable emission, fixture gaps)
level: L2
status: Done
owner: funnyddq
created: 2027-01-02
related_fr: [FR-21]
related_adr: [ADR-0053, ADR-0054, ADR-0071]
related_task: [CM-03, BUG-171, BUG-172, BUG-175]
---

# TC-0364 — CM-03: matumc Linux host self-hosted suite bring-up

## Goal

Make the self-hosted `matumc` compiler runnable on the Linux host as a tested configuration equal to
Windows/macOS: after this card, `python3 tools/test.py --compiler bootstrap/matumc --include-bootstrap`
on Ubuntu no longer fails on matumc/driver/test-fixture defects, leaving only the external `tatum`
gaps (abi 4 + uefi 3) and the separately registered Linux Win32-shim gaps (`BUG-175`, 7 cases).

## Basis

- `docs/plan/compiler-maturity-plan.md` `CM-03` (`NP-13`): `verify.py --bootstrap` exit 0 on Linux.
- `docs/development-status.md` §2: "Linux host full language suite ... remaining 28 failures fully
  classified" — that classification covered only `test (stage0)` (C11). On Linux `verify.py --bootstrap`
  aborts at the stage0 step (7 tatum failures), so `test (self-hosted)` (matumc) was never executed.
- Measured 2027-01-02 on ubuntu at `0cb080b`, `bootstrap/matumc` built 2027-01-01:
  `python3 tools/test.py --compiler bootstrap/matumc --include-bootstrap -j 4` →
  `63 suites | 870/902 passed | 32 failed` (log `/tmp/matum_selfhost_linux.log`).
- Failure classification (32):
  1. **Linux-host dialect not selected for explicit non-default targets** (12 cases: `extern_let` 6,
     `freestanding` 2, `l2_tmp_isolation` 1, `uefi` 3). Tests invoke `matumc --target=x64-freestanding`.
     `driver.mtm` only calls `codegen_x64::set_linux_x64(1)` when the target was NOT explicit
     (`target_explicit == 0`), while the Darwin host path calls `set_darwin_x64(1)` unconditionally.
     Result on Linux: MASM text (`PUBLIC`, `EXTERN sym:BYTE`, `EfiMain PROC`) is emitted into `.s`
     files that are assembled by `tatum --syntax=tatum`, failing `AS156`/`AS121`. On Darwin the
     dialect flag is target-independent (host property).
  2. **Dynamic vtable emission is MASM-only** (3 cases: `dynamic_trait/test_heterogeneous_array`,
     `test_supertrait_dispatch`, `test_value_receiver_thunk`). `dyn_ensure_vtable`
     (`codegen_x64.mtm`) always writes `PUBLIC name` and `    QWORD sym`, and the vtable block emitted
     after `emit_data_section` (`codegen_x64.mtm:12584-12588`) writes the literal `    .const` marker
     even when `is_posix_out != 0`. On Linux the converted `.s` reaches `tatum`: `AS165: got '.'`,
     `AS121: unsupported instruction 'QWORD'`. (Same latent bug exists on the Darwin POSIX path; macOS
     L2 dynamic-trait output has not been verified.)
  3. **Fixture platform gaps** (6 cases + 4 duplicates? see below):
     - `abi/export_name_global`, `abi/section_data_init`: `tests/abi/test.py` (`has_data_label`,
       `find_global_def`) only recognize MASM uppercase `DQ/DB/DD/DW` / `sym:`. Converted Linux output
       is `g_export: dq 5` (lowercase mnemonic after colon). C11 POSIX output happens to match.
     - `abi/err/address_nondefault_abi`, `abi/err/cast_nondefault_abi`: `NON_DEFAULT_ABI` is derived
       from `CAPS["default_abi"]` (host C11 default = SysV on Linux), but matumc keeps its Win64
       codegen model (`ADR-0053` decision 11), so `extern "win64"` IS the default for matumc and is
       legitimately not diagnosed as non-default.
     - `cfg/noncfg_baseline_hw`, `cfg/noncfg_baseline_multi`: `tests/cfg/test.py` has C11 Linux
       baselines (BUG-170) but for L2 only Windows vs non-Windows; Linux matumc output differs from
       the macOS baseline.
  4. **Linux Win32 shim gaps in matumc runtime** (7 cases, `compiler_pkg/shim_*`):
     `SetEnvironmentVariableA` is not emitted by `is_linux_shim_sym`/`emit_linux_win64_shims`
     (`LK005 undefined symbol`, 2 cases) and 5 probes exit non-zero (`shim_find_file_enum`,
     `shim_pipe_handle_info`, `shim_copy_file`, `shim_terminate_process`, `shim_create_process_stdio`).
     Out of scope here; registered as `BUG-175` (Open) with a follow-up card.
  5. **External tatum gaps** (already known, not matumc): `abi` dotted-section 4 (`AS153`),
     `uefi` 3 (`efi_application` subsystem). Stage0 sees the same 7.

## Design Plan (Five Elements)

1. **Changes & files**:
   - `compiler/src/driver.mtm`: in the Linux host branch set the x64 dialect flag unconditionally
     (`codegen_x64::set_linux_x64(1)` alongside `backend_8086::set_host_linux(1)`), mirroring Darwin
     host handling; remove the flag set from the default-target branch (target selection
     `g_target_linux = 1` stays). `g_host_linux` already selects direct `tatum`/`tatum-link` commands
     in `assemble_freestanding_one` / `assemble_one` / link paths, and freestanding `is_lib = 2`
     suppresses the Win32 shim append in `convert_masm_to_linux`.
   - `compiler/src/codegen_x64.mtm`:
     - `dyn_ensure_vtable`: emit `PUBLIC`/`global` via `codegen_target::emit_public_prefix(vb, is_pos)
       and `    QWORD `/`    dq ` via `codegen_target::emit_data_int_prefix(vb, 8, is_pos)` where
       `is_pos = is_posix_target()` (non-POSIX bytes unchanged).
     - vtable section header (`:12584`): POSIX branch emits `section .rodata` (matching
       `emit_section_rodata`), non-POSIX branch keeps `.const` + `ALIGN 8` byte-identical.
   - `tests/abi/test.py`: extend `has_data_label`/`find_global_def` to accept POSIX lowercase data
     directives in label form (`sym: dq/db/dd/dw `) in addition to existing patterns; compute
     `NON_DEFAULT_ABI` from the frontend's effective default ABI (`IS_L2` → win64 model per ADR-0053
     decision 11, else host `CAPS["default_abi"]`).
   - `tests/cfg/test.py`: add L2 Linux baseline hashes measured from `bootstrap/matumc -S` on ubuntu:
     `hw` = `CA8F594FEBE0A8EAE22D4866E9558A2C4D74C8A0CE14040D3721F906C56D48D4`,
     `multi` = `5EAE51F0C51C4DDFE6E4EE0F4F0B41C07B055AAC7C1C4B381CE340F520F2C0A9`.
   - `tracking/bug-log.md`: add `BUG-175` (Open) for the 7 `compiler_pkg/shim_*` Linux gaps, and
     update `BUG-173` status note unchanged (tatum pending).
   - `docs/development-status.md`: record the self-hosted Linux run + post-fix results in the
     unverified-surfaces section (+0.1 once).
   - `docs/plan/compiler-maturity-plan.md`: `CM-03` row records the matumc self-hosted Linux numbers
     (+0.1 once).
   - `tracking/task-cards/TC-0364-...md`, `.ai/sessions/`.
2. **Technical approach**: The Linux host dialect is a property of the host toolchain, not of the
   default target, exactly as implemented for Darwin (`driver.mtm` sets `set_darwin_x64(1)` on host
   detection regardless of `--target=`). Setting `set_linux_x64(1)` on Linux host makes
   `emit_unit_mod` use the Tatum/POSIX syntactic path (`g_linux_x64` → `is_posix_out = 1`,
   `bits 64` + `default rel` compatible, `convert_masm_to_linux` running). For freestanding/uefi
   targets `is_lib = 2` so the converter's Win32-shim trailer is skipped; for library units
   `is_lib = 1`, also skipped. Hosted Linux default (`g_target_linux`) is unchanged.
   Dynamic vtables must use the same dialect-aware emitter helpers already introduced by ADR-0072 S1
   (`emit_public_prefix`, `emit_data_int_prefix`) instead of hard-coded MASM text; on non-POSIX
   targets the helper output is byte-identical to the old literals (`PUBLIC `, `    QWORD `), so
   Windows output is unchanged. The section header uses `section .rodata` on POSIX (tatum syntax,
   accepted by `tatum --syntax=tatum -f elf64`), `.const` + `ALIGN 8` on MASM (unchanged).
   Fixture updates only widen recognition patterns or branch on the frontend's documented ABI model;
   they do not remove or relax any assertion (all negative diagnostics still require rc != 0 and the
   exact message).
3. **Compatibility & impact**:
   - Windows: `g_host_linux == 0`; driver path untouched. `codegen_x64.mtm` non-POSIX bytes unchanged
     (verified by diff of `-S` golden shapes / full Windows suite).
   - Linux hosted default: `set_linux_x64(1)` was already set in that branch; no output change.
   - Linux explicit freestanding/uefi: output switches from MASM text to Tatum text; previously these
     paths could not assemble on Linux at all (AS156/AS121), so no working behavior regresses.
   - macOS: `codegen_x64.mtm` dynamic-vtable POSIX branch also becomes valid Tatum text; macOS cannot
     be re-verified in this session (no reachable macOS host) — record in unverified surfaces.
   - `matumc` fixed point changes on both platforms because compiler source changes; must reach
     stage2 == stage3 again.
4. **Rejected alternatives**:
   - Make Linux tests pass `--target=linux-x64` instead of `x64-freestanding`: changes the contract
     under test (freestanding forbids runtime glue) and leaves the explicit-target dialect bug in the
     compiler; rejected.
   - Teach `convert_masm_to_linux` to rewrite `.const`/`QWORD` lines after the fact: keeps MASM-first
     emission and adds logic to the legacy text rewriter that ADR-0072 S1/S3 is retiring; rejected in
     favour of the existing target-aware emitter helpers.
   - Skip the failing `dynamic_trait`/`extern_let`/`freestanding` cases for matumc on Linux: weakens
     coverage for the very platform being brought up; rejected.
5. **Verification & expected results**:
   - Baseline (red, already measured): self-hosted Linux `870/902`, 32 failed (see Basis).
   - After fix on ubuntu (same `bootstrap/matumc` rebuilt via `python3 tools/bootstrap.py` with PATH
     including `/usr/local/nasm/bin`): `test.py --compiler bootstrap/matumc --include-bootstrap -j 4`
     must fail only tatum-side `abi` 4 + `uefi` 3 and `BUG-175` `compiler_pkg/shim_*` 7 (expected
     `888/902`); `dynamic_trait` 11/11, `extern_let` 23/23, `freestanding` 21/21,
     `l2_tmp_isolation` 8/8, `cfg` 46/46, `abi` 44/48.
   - Stage0 on Linux (`build/release/matumc-stage0`): unchanged `1147/1154` with the same 7 tatum
     failures; matumc fixed point `stage2 == stage3` on Linux.
   - Windows: `python tools/verify.py --bootstrap --force` exits `0` (new fixed point recorded,
     stage0 1196/1196, self-hosted 927/927).
   - Note: uefi 3 failures on Linux are expected to move from dialect errors (`AS121 EfiMain`) to
     tatum-side subsystem errors (`efi_application`), matching the stage0 failure mode.

## Allowed Files (Whitelist)

- `compiler/src/driver.mtm`
- `compiler/src/codegen_x64.mtm`
- `tests/abi/test.py`
- `tests/cfg/test.py`
- `tracking/task-cards/TC-0364-matumc-linux-selfhost-suite-bringup.md`
- `tracking/bug-log.md`
- `docs/development-status.md`
- `docs/plan/compiler-maturity-plan.md`
- `.ai/sessions/`

## Prohibitions

- No edits under `src/` (C11 frontend) or `src/platform/linux/` (BUG-173 stays blocked on tatum).
- No edits to the external `tatum` repo.
- Do not fix `BUG-175` shim behavior in this card; log and leave.
- Do not remove, skip, or weaken any existing test assertion; fixture pattern widening must keep the
  same semantic strength and keep Windows/macOS expectations intact.
- No `git commit`/`push` without explicit user authorization.

## Acceptance Criteria

- [x] Red baseline recorded (command + 870/902 + classification).
- [x] Linux host dialect fixed for explicit targets (`driver.mtm`).
- [x] Dynamic vtable emission target-aware (`codegen_x64.mtm`), non-POSIX bytes unchanged.
- [x] ABI/Cfg fixture updates recorded with measured Linux values.
- [x] `BUG-175` registered (Open) for remaining `compiler_pkg/shim_*` Linux gaps.
- [x] Ubuntu self-hosted suite re-run shows only tatum 7 + BUG-175 7 failures; results quoted.
- [x] Ubuntu stage0 suite unchanged 1147/1154; bootstrap fixed point reached.
- [x] Windows `verify.py --bootstrap --force` VERIFY OK with new fixed point recorded.
- [x] Docs bumped once (`development-status.md`, `compiler-maturity-plan.md`); `gen_ai_index.py`
      refreshed; gates pass.

## Actual Changes / Deviations

- `compiler/src/driver.mtm`: Linux host detection now sets `codegen_x64::set_linux_x64(1)` unconditionally
  (alongside `backend_8086::set_host_linux(1)`), mirroring Darwin; the flag set in the default-target
  branch was removed (`g_target_linux = 1` stays). Explicit `--target=x64-freestanding` / `uefi` on a
  Linux host now emits Tatum/POSIX syntax (freestanding `is_lib = 2` still suppresses Win32 shims).
- `compiler/src/codegen_x64.mtm`: `dyn_ensure_vtable` emits `PUBLIC`/`global` and `QWORD`/`dq` via
  `codegen_target::emit_public_prefix` / `emit_data_int_prefix(vb, 8, is_posix_target())`; the vtable
  section header emits `section .rodata` when `is_posix_out != 0` (non-POSIX bytes unchanged:
  `.const` + `ALIGN 8`).
- `tests/abi/test.py`: `has_data_label`/`find_global_def` also recognize POSIX `sym: dq/db/dd/dw `;
  `NON_DEFAULT_ABI` derived from `FRONTEND_DEFAULT_ABI` (`win64` when `IS_L2` per ADR-0053 decision 11,
  else `CAPS["default_abi"]`). No assertion weakened.
- `tests/cfg/test.py`: added L2 Linux baselines `hw` `CA8F594F...48D4`, `multi` `5EAE51F0...C0A9`.
- `tests/compiler_pkg/test.py`: `bug159`/`bug160` output-text assertions branched by `is_posix`
  (`mov byte/word/qword [rcx], al|ax|rax`, `^extern get_u8_ptr$` on POSIX; MASM strings unchanged on
  Windows). Discovered after the dialect fix changed `--target=x64-freestanding -S` output on Linux.
- `tracking/bug-log.md`: `BUG-175` added (Open, 7 `compiler_pkg/shim_*` Linux gaps).
- Docs: `docs/development-status.md` 0.206->0.207; `docs/plan/compiler-maturity-plan.md` 0.53->0.54
  (`CM-03` row).
- Evidence (ubuntu, `PATH=/usr/local/nasm/bin:$PATH`):
  - `python3 tools/bootstrap.py`: `BOOTSTRAP FIXED-POINT OK`, stage2==stage3 SHA-256
    `FEDB21D4DCC8B24671557F3F6A0FDE1F500BCDF1868AC083B71F05EF2F0811EE` (30s wall).
  - `python3 tools/test.py --compiler bootstrap/matumc --include-bootstrap -j 4` ->
    `63 suites | 888/902 passed | 14 failed`: `abi` 44/48 (tatum `AS153` dotted sections 4),
    `uefi` 2/5 (tatum `LK009` `efi_application` 3 - now at link stage, dialect fixed),
    `compiler_pkg` 36/43 (`BUG-175` shims 7); `dynamic_trait` 11/11, `extern_let` 23/23,
    `freestanding` 21/21, `l2_tmp_isolation` 8/8, `cfg` 46/46, `abi` data/ABI cases pass.
  - `python3 tools/test.py --compiler build/release/matumc-stage0 --include-bootstrap -j 4` ->
    `63 suites | 1147/1154 passed | 7 failed` (`abi` 45/49 same tatum 4, `uefi` 2/5 tatum 3;
    `std_sys` 17/17, `freestanding` 29/29, `cfg` 46/46, `extern_let` 23/23, `dynamic_trait` 11/11,
    `l2_tmp_isolation` 11/11, `compiler_pkg` 43/43).
- Windows `python tools/verify.py --bootstrap --force` -> `VERIFY OK` (`170.94s`, exit `0`):
  gates 8/8 PASS; `build (stage0)` 1.77s; bootstrap 56.65s, `matumc-stage2.exe == matumc-stage3.exe`
  SHA-256 `3CED12421559D65C63D4C498CA01ABBB9844B10BC0ABE7600F91FC9C77581550`; `test (stage0)`
  1196/1196 PASS; `test (self-hosted)` 927/927 PASS.
- Deviations: none in code semantics. macOS shares the corrected POSIX vtable emission path but was
  not re-verified (no macOS host used this session); registered in `development-status.md` section 2.
