---
card_id: TC-0363
title: CM-10 S3 — forward -g to tatum-link on Linux and verify GDB source-line debugging
level: L1
status: Done
owner: funnyddq
created: 2027-01-01
related_adr: [ADR-0071]
related: [CM-10, BUG-173, BUG-174, BUG-180, ADR-0071, TC-0336, TC-0337, CM-03, TC-533]
---

# TC-0363 — CM-10 S3: forward `-g` to `tatum-link` on Linux and verify GDB source-line debugging

## Goal

Close the last gap of `CM-10` (`ADR-0071`): `matumc -g` on Linux must produce a hosted ELF64
executable that actually carries DWARF line information and can be debugged by source line in GDB.

Today `matumc-stage0 -O0 -g -o app app.mtm` on Linux is byte-identical to the run without `-g`
(measured 2027-01-01 on ubuntu, 4756 B both): `src/platform/linux/linux_asm.c` forwards `-g` to the
`tatum` assembler (`linux_assemble_tatum` argv at lines 93-94 / 128-129) but never to `tatum-link`
in `linux_assemble_link_many` (`link_cmd` built at line 75: `tatum-link -e _start -o <exe>`).
`tatum-link --help` documents `-g, --emit-symtab` as opt-in, so the `.debug_*` sections emitted by
`tatum -g` are silently dropped at link time (`BUG-173`).

**Blocker history (both resolved 2027-01-02)**: `BUG-174` (`tatum-link -g` ELF64 `.bss` layout /
`LK011`) was fixed upstream at tatum `04f381bf` (`6144c789`); the matum-side `-g` link forwarding
(`BUG-173`) landed under this card. A second gap (`BUG-180`) was found: tatum's `dwarf.c:emit_line`
wrote the assembler input path into DWARF `file_names` instead of `%line`'s file. Handoff
`tatum/.ai/inbox/2027-01-02-matum-dwarf-line-file-from-srcmark.md` (09:12:40+08:00) led to tatum
`TC-533` / `BUG-094` (`e0585079`), and this card's addendum added `%line 1 "<source>"` before the
hosted `_start` prologue so tatum's single `file_names` entry resolves to `.mtm`. GDB source-line
smoke is green for `-O0 -g` and `-O1 -g`; `BUG-180` Fixed and `CM-10` Done.

## Basis

- Plan item: `CM-10` P2-a (`docs/plan/compiler-maturity-plan.md`) — minimal DWARF `.debug_line`
  with `tatum`; no dedicated FR entry exists for debug info (tracked under `CM-10` / `ADR-0071`).
- Design / ADR: `ADR-0071` (Accepted, 2026-12-31) decision 4 — "when `-g` is set and the assembler
  backend is `tatum`, forward `-g` to the `tatum` invocation"; the existing S1/S2 cards (`TC-0336`,
  `TC-0337`) implemented the assembler-side forwarding and `%line` emission only.
- Measured evidence: `tracking/bug-log.md` `BUG-173` / `BUG-174` (2027-01-01T23:38+08:00).

## Design Plan (Five Elements)

1. **Changes & files**:
   - `src/platform/linux/linux_asm.c`: in `linux_assemble_link_many`, build the link command as
     `tatum-link -g -e _start -o <exe>` when `g_debug_info` is set (unchanged string when unset).
   - `tests/ir_ssa/test.py`: extend the `-g` hosted test (or add `test_cm10_s3_linux_debug_sections`)
     to assert that, on Linux host, the hosted ELF built with `-g` contains a `.debug_line` section
     (byte scan of section name table) and the same build without `-g` does not; runtime exit code
     assertions unchanged.
   - `tracking/bug-log.md`: set `BUG-173` status `Fixed`, add verification evidence.
   - `docs/development-status.md`: update the `CM-10` unverified-item entry with the measured GDB
     result (+0.1 once).
   - `docs/plan/compiler-maturity-plan.md`: `CM-10` row → `Done` (+0.1 once).
2. **Technical approach**: `g_debug_info` already exists in `linux_asm.c` and is set via
   `platform_set_debug_info`; only the `snprintf` format in `linux_assemble_link_many` needs the
   conditional `-g` token (mirroring the existing `g_debug_info` guard used for the `tatum` argv in
   the same function). No new state, no interface change. `tatum-link` accepts `-g` for static
   ELF64 output only; KEX/UEFI link paths (`platform_link_static_kex`, `platform_link_uefi`,
   `linux_build_from_asm` KEX/UEFI cases) are not touched.
3. **Compatibility & impact**:
   - Default (no `-g`): link command string is byte-identical to today; default outputs unchanged
     (`I-05`).
   - `-g` on Linux: output grows by the `.debug_*` + `.symtab/.strtab` sections; the embedded
     executable still runs identically (no code change).
   - Windows path untouched by this card; `compiler/src/` untouched (no `--bootstrap` required, but
     full `verify.py` still run before close-out).
   - Residual (out of scope, recorded here): Windows hosted link in
     `src/platform/windows/win_masm.c` (`write_tatum_batch_many`) also omits `-g` on the `tatum-link`
     command; there is no Windows CodeView verification harness yet, so it stays a follow-up rather
     than part of this card. macOS: `tatum-link --emit-symtab` does not support Mach-O (`BUG-173`
     note), unchanged.
4. **Rejected alternative**: build the link command with a shell conditional or post-process the
   ELF to inject sections in `matum` — rejected: post-processing duplicates debug-format logic in
   `matum` (violates `I-04`); the shell conditional is unnecessary because the code already tracks
   `g_debug_info` in the same translation unit.
5. **Verification & expected results** (all on ubuntu, after tatum `BUG-174` fix is rebuilt into
   `/tmp` or `tatum/build/release/bin`):
   - Red: new/extended `tests/ir_ssa` assertion fails before the change — hosted `-g` ELF lacks
     `.debug_line` (program still exits 42). Record command + failure text.
   - Green: same test passes; `readelf -S app` lists `.debug_info` / `.debug_abbrev` /
     `.debug_line` / `.debug_aranges`; `readelf --debug-dump=decodedline app` maps addresses to
     `app.mtm` source lines.
   - GDB smoke (`gdb 17.1`, batch): `break app.mtm:<line>` stops at the expected source line;
     `bt` shows the `main` → callee frame chain; `info line` resolves a callee body line;
     program still prints/exits with the expected code outside GDB.
   - Determinism / non-regression: sha256 of a hosted binary built without `-g` equals the
     pre-change binary; `tatum -g` object still 72600 B class; Windows `verify.py --bootstrap
     --force` stays `VERIFY OK` (no Windows path touched, full suite re-run for the record).
   - Expected value source: `ADR-0071` decision 4; measured `BUG-173`/`BUG-174` evidence.

## Addendum (2027-01-02T09:32:00+08:00): matum-side leading `%line` marker after upstream tatum `TC-533`

Upstream tatum landed `e0585079` (`TC-533` / `BUG-094`, receipt `.ai/inbox/TATUM-20270102-dwarf-line-file-from-srcmark-receipt.md`), making DWARF `DW_AT_name`/`file_names` follow `%line`. Re-verification on ubuntu showed matum's hosted binaries still report `/tmp/matum_<pid>_0.s`: tatum resolves the single `file_names` entry from the marker governing the **first byte-producing `.text` span** (`ADR-0099` D2/D3), and matum's hosted assembly emits the `_start` runtime prologue (`src/backend/backend_gas.c:170-189`) before the first `%line` marker. Controlled experiment: prepending `%line 1 "app.mtm"` to the generated `.asm` makes `readelf --debug-dump=decodedline` show `CU: app.mtm:` and GDB `break app.mtm:3` hit `main () at app.mtm:3` with source listing, `bt`, `info line`, exit 42.

1. **Changes & files**: `src/backend/x64_ir.c` — in `codegen_x64_emit_program`, right after `g_be->emit_file_header(&cb)`, when `g_debug_info && !g_freestanding && !g_is_library_unit && g_emit_path` (the hosted `emit_code_header` path emitting `_start`), call `x64_emit_debug_line(&cb, g_emit_path, 1, &lead_line)` (`lead_line = 0`) so the runtime `_start` span is attributed to line 1 of the normalized source path; `cx.last_debug_line` initialized to `1` on the IR path to avoid a duplicate `%line 1`. Extend whitelist with `src/backend/x64_ir.c`. `tests/ir_ssa/test.py` gains a Linux-hosted assertion that the `-O0 -g` ELF's decoded line table names the `.mtm` source (not the temp `.s`).
2. **Technical approach**: reuses existing `x64_emit_debug_line` normalization, does not introduce a second `%line` parser, and does not alter DWARF encoding (I-04). Scoped to hosted executables (`!g_freestanding && !g_is_library_unit`) so freestanding `-S -c` expectations (`%line [2, 3, 4]`) stay untouched and non-`-g` output is byte-identical (I-05).
3. **Compatibility & impact**: `-g` hosted ELF gains one `%line 1 "<source>"` marker before `_start`; runtime startup instructions map to source line 1; user statements keep their real `.mtm` lines. Windows/macOS `-g` Tatum-dialect assembly also gains the marker (harmless, code bytes unchanged), default builds unchanged. No IR dialect leak (marker is emitted in backend only).
4. **Rejected alternatives**: (a) change tatum to pick the first *marked* span instead of first span → rejected: external repo read-only (red line 11), would break ADR-0099 D2/D3 deterministic single-entry contract; (b) rename the temp `.s` file to `app.mtm` → rejected: semantic/path collision and determinism hazard; (c) relax/drop the GDB source-line assertion → rejected: red line 2, never weaken tests.
5. **Verification & expected value source**: ubuntu with rebuilt tatum `5e8939b8`: `matumc-stage0 -O0 -g -o app_g app.mtm` → `readelf --debug-dump=decodedline` shows `CU: app.mtm:` (or absolute `.mtm` path) and `gdb -q -batch -ex "break app.mtm:3" -ex run -ex bt -ex "info line" -ex list ./app_g` stops at `main () at app.mtm:3` with source text; same for `-O1 -g`; dual-platform `verify.py --bootstrap` green; expected values from the controlled experiment above and upstream receipt.

## Allowed Files (Whitelist)

- `src/platform/linux/linux_asm.c`
- `src/backend/x64_ir.c` (addendum)
- `tests/ir_ssa/test.py`
- `tracking/bug-log.md`
- `docs/development-status.md`
- `docs/plan/compiler-maturity-plan.md`

## Prohibitions

- No changes to `compiler/src/` or `src/ir/` / `src/backend/` (S1/S2 already landed).
- No changes to `src/platform/windows/` or `src/platform/macos/` (residual noted above).
- No edits to `tatum` repo (Red Line 11); tatum `BUG-174` must be fixed by tatum.
- Do not mark `CM-10` Done before the GDB smoke actually runs green on ubuntu.
- No weakening/removal of existing `cm10` test assertions to reach green.

## Acceptance Criteria

- [x] Blocked-unblock check: tatum `BUG-174` fixed at `04f381bf` / `6144c789`; rebuilt `tatum`/`tatum-link` on ubuntu links a matum hosted `-g` object with `tatum-link -g -e _start` → rc=0, debug sections present, run exit 42.
- [x] Red stage recorded: `MATUM_COMPILER=build/release/matumc-stage0 python3 tests/ir_ssa/test.py` → `74/75`, `ir_ssa/test_cm10_s3_linux_debug_sections` FAIL `hosted -g ELF lacks .debug_line/.symtab: ['', '.bss', '.data', '.shstrtab', '.text']`.
- [x] Green stage recorded: same command → `75/75` PASS (incl. `cm10_s1`, `cm10_s2`, `cm10_s3`); `readelf -S app_g` lists `.debug_abbrev/.debug_info/.debug_line/.debug_aranges/.symtab/.strtab`, and `readelf --debug-dump=decodedline app_g` maps `%line` numbers 2/3/4.
- [x] GDB batch smoke on `.mtm` source line (ubuntu, rebuilt tatum `5e8939b8`): `-O0 -g` `break app.mtm:3` → `Breakpoint 1, main () at app.mtm:3`, `3 let y: i32 = 2;`, `bt` `#0 main () at app.mtm:3`, `info line` `0x40013a..0x40013f`, `list` prints `app.mtm` source; `-O1 -g` non-folded `app_o1.mtm` `break app_o1.mtm:3` → `calc () at app_o1.mtm:3`, `bt` `#0 calc () at app_o1.mtm:3` / `#1 matum_L1214 () at app_o1.mtm:7`.
- [x] Default (no `-g`) hosted binary sha256 `995bb1f0d2bbef33435902e31eca6b1d04028b85bb47d0c399abf00ca4da26b1` unchanged before/after (I-05).
- [x] `tracking/bug-log.md` `BUG-173` → `Fixed`, `BUG-174` → `Fixed` (upstream), `BUG-180` → `Fixed`; upstream receipt `.ai/inbox/TATUM-20270102-dwarf-line-file-from-srcmark-receipt.md` handled and deleted.
- [x] `docs/development-status.md` (0.212) and `docs/plan/compiler-maturity-plan.md` (0.59) bumped `+0.1` once; `CM-10` row → **Done**.
- [x] `python tools/verify.py --bootstrap --force` exits `0` on ubuntu (`81.07s`; stage0 `1194/1194`, self-hosted `941/941`, fixed point `FCCEEEEDDA84F4CE95CACFA5233B36AFF42E20D6E2AE0CB189C9FDDBECAB3978`); Windows `python tools/verify.py --bootstrap` exits `0` (`181.49s`; `1234/1234` + `965/965`, fixed point `C8ECD2308B07DB04A55DE9C482C84446C8CA94C3E9BE51696BC9AF71D4DF302E`); both gates 10/10 PASS.
- [x] `python tools/gen_ai_index.py` refreshed; task-level DoD checked.

## Actual Changes / Deviations

- `src/platform/linux/linux_asm.c`: `linux_assemble_link_many` adds `-g` to `tatum-link` when `g_debug_info` is set; non-`-g` link command byte-identical.
- `tests/ir_ssa/test.py`: added Linux-only `ir_ssa/test_cm10_s3_linux_debug_sections` parsing the ELF64 section header string table to assert `.debug_line`/`.symtab` under `-g` and absence by default, plus runtime exit code 42.
- Addendum: upstream tatum `e0585079` (`TC-533` / `BUG-094`, receipt handled) plus `src/backend/x64_ir.c` leading `%line 1 "<source>"` on the hosted `!g_freestanding && !g_is_library_unit` path; extended `tests/ir_ssa/test_cm10_s3_linux_debug_sections` to assert the `.mtm` CU name in `readelf --debug-dump=decodedline` (red 74/75 `CU: /tmp/matum_583515_0.s:` → green 75/75); GDB source-line smoke green for `-O0 -g` and `-O1 -g`. `BUG-180` Fixed; `CM-10` Done.
- Residual (outside card): Windows `src/platform/windows/win_masm.c` `write_tatum_batch_many` still omits `-g` on its `tatum-link` line (no CodeView/PE debug harness). GDB still prints the pre-existing `.debug_aranges` version-3 warning, which does not block line resolution.
