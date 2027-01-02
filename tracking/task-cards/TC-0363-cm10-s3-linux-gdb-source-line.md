---
card_id: TC-0363
title: CM-10 S3 — forward -g to tatum-link on Linux and verify GDB source-line debugging
level: L1
status: In Progress
owner: funnyddq
created: 2027-01-01
related_adr: [ADR-0071]
related: [CM-10, BUG-173, BUG-174, BUG-180, ADR-0071, TC-0336, TC-0337, CM-03]
blocked_by: BUG-180 (external tatum DWARF .debug_line file name uses assembler input instead of %line file; handoff 2027-01-02-matum-dwarf-line-file-from-srcmark.md; upstream tatum TC-533 / BUG-094 Confirmed and in progress)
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

**Blocker history**: `BUG-174` (`tatum-link -g` ELF64 `.bss` layout / `LK011`) was fixed upstream
at tatum `04f381bf` (`6144c789`) and unblock checked on ubuntu 2027-01-02. The matum-side
`-g` link forwarding (`BUG-173`) landed under this card, but full `.mtm` GDB source-line debugging
remains blocked by newly identified `BUG-180`: tatum's `dwarf.c:emit_line` writes the assembler
input path into DWARF `file_names` rather than the file carried by `%line <n> "<file>"`, so GDB
reports `No source file named app.mtm.` even though `%line` line numbers map correctly. Handoff
`tatum/.ai/inbox/2027-01-02-matum-dwarf-line-file-from-srcmark.md` sent 2027-01-02T09:12:40+08:00.
Card stays `In Progress` until that upstream gap is closed and the `.mtm` GDB smoke passes.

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

## Allowed Files (Whitelist)

- `src/platform/linux/linux_asm.c`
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
- [ ] GDB batch smoke on `.mtm` source line: **not green** — `break app.mtm:3` fails `No source file named app.mtm.` (`BUG-180`). Line-number smoke on the DWARF file name does hit `%line 3` (`break /tmp/matum_564655_0.s:3` → `Breakpoint 1, main () at /tmp/matum_564655_0.s:3`, `bt` `#0 main ()`, `info line` resolves `0x40013a..0x40013f`), but source text is unavailable because the temp `.s` is deleted.
- [x] Default (no `-g`) hosted binary sha256 `995bb1f0d2bbef33435902e31eca6b1d04028b85bb47d0c399abf00ca4da26b1` unchanged before/after (I-05).
- [x] `tracking/bug-log.md` `BUG-173` → `Fixed`, `BUG-174` → `Fixed` (upstream), `BUG-180` registered Open with handoff.
- [ ] `docs/development-status.md` (0.211) and `docs/plan/compiler-maturity-plan.md` (0.58) bumped `+0.1` once; `CM-10` row stays **In Progress** pending `BUG-180` (not marked Done per prohibition).
- [x] `python tools/verify.py --bootstrap --force` exits `0` on ubuntu (`85.31s`; stage0 `1194/1194`, self-hosted `941/941`, fixed point `183608FEE00EF4AF19DA1D889EE6E90CEC3CA43583EE1699693AA56284E14857`); Windows `python tools/verify.py --bootstrap` exits `0` (`179.21s`; `1234/1234` + `965/965`, fixed point `9CCA243EAB771A397A5ACF09791258501233AEFBBC40A58B943DE4D4427C1F03`); both gates 10/10 PASS.
- [x] `python tools/gen_ai_index.py` refreshed; task-level DoD checked (except upstream-blocked `.mtm` GDB smoke).

## Actual Changes / Deviations

- `src/platform/linux/linux_asm.c`: `linux_assemble_link_many` adds `-g` to `tatum-link` when `g_debug_info` is set; non-`-g` link command byte-identical.
- `tests/ir_ssa/test.py`: added Linux-only `ir_ssa/test_cm10_s3_linux_debug_sections` parsing the ELF64 section header string table to assert `.debug_line`/`.symtab` under `-g` and absence by default, plus runtime exit code 42.
- Deviation from original card expectation: GDB source-line smoke against `app.mtm` cannot pass without an upstream tatum change (`BUG-180`), so `CM-10` remains In Progress and a five-section handoff note was sent to `tatum/.ai/inbox/` (red line 11). Windows `-g` link forwarding in `win_masm.c` remains an explicitly noted residual outside this card's whitelist.
