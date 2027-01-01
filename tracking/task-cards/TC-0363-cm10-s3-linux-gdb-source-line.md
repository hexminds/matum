---
card_id: TC-0363
title: CM-10 S3 — forward -g to tatum-link on Linux and verify GDB source-line debugging
level: L1
status: Draft
owner: funnyddq
created: 2027-01-01
related_adr: [ADR-0071]
related: [CM-10, BUG-173, BUG-174, ADR-0071, TC-0336, TC-0337, CM-03]
blocked_by: BUG-174 (external tatum-link ELF64 .bss layout, handoff MATUM-20270101-tatum-link-elf64-bss-layout.md)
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

**Blocked**: the fix cannot be land-and-verified until external `tatum` fixes `BUG-174`
(`tatum-link -g` fails `error[LK011]: cannot build ELF image` on any object whose `.bss` follows a
non-8-aligned `.data`, which every matum hosted ELF hits). Handoff
`MATUM-20270101-tatum-link-elf64-bss-layout.md` was delivered to `tatum/.ai/inbox/` on 2027-01-01.
Card stays `Draft` until the tatum fix is available on ubuntu.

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

- [ ] Blocked-unblock check: tatum `BUG-174` fixed and `tatum`/`tatum-link` rebuilt on ubuntu; `tatum-link -g` links a matum hosted object without `LK011`.
- [ ] Red stage recorded (command + failure output).
- [ ] Green stage recorded (command + pass counts; `readelf` + `decodedline` output quoted).
- [ ] GDB batch smoke recorded: source-line breakpoint hit, `bt` frames, `info line`.
- [ ] Default (no `-g`) hosted binary sha256 unchanged before/after (I-05).
- [ ] `tracking/bug-log.md` `BUG-173` → `Fixed` with evidence.
- [ ] `docs/development-status.md` and `docs/plan/compiler-maturity-plan.md` bumped `+0.1` once; `CM-10` row → `Done`.
- [ ] `python tools/verify.py --bootstrap --force` exited `0` (Windows) and ubuntu stage0 suite has no new failures.
- [ ] `python tools/gen_ai_index.py` refreshed; task-level DoD checked.

## Actual Changes / Deviations

- None yet (card pre-created `Draft` 2027-01-01 before implementation, blocked on external tatum `BUG-174`).
