---
id: TC-0377
title: CM-16 S2 L2 parity — opportunistic -O1 cmovne in asm_peephole.mtm
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T21:14:00+08:00
adr: ADR-0084
---

# TC-0377: CM-16 S2 L2 Parity — `-O1` `cmovne`

## Five-Element Design Plan

1. **Changes & files**:
   - `compiler/src/asm_peephole.mtm` — add `ph_is_cmov_dst_reg`, `ph_is_safe_cmov_src`, and Rule 15 inside `ph_run_pass` matching `jz <L1>; mov rax, <src>; mov <dst>, rax; jmp <L2>; <L1>:; <L2>:` and emitting `mov rax, <src>; cmovne <dst>, rax; <L1>:; <L2>:`.
   - `tests/bit_ops/test.py` — remove the `if not is_l2:` guard on `cmov_o1_asm` so both frontends assert `cmovne` at `-O1` (12/12 on both stage0 and self-hosted `matumc`).
   - `docs/plan/compiler-maturity-plan.md` — note `TC-0377` under `CM-16` (bump version `+0.1`).

2. **Technical approach**:
   - Match the exact 6-line diamond-less conditional move sequence emitted by L2 after Phase 4 (`ph_opt_leaf_regs`) promotes scalar locals to GP registers (`r8..r11`, etc.):
     `jz <L1>; mov rax, <safe_src>; mov <dst_reg64>, rax; jmp <L2>; <L1>:; <L2>:`.
   - Replace with `mov rax, <safe_src>; cmovne <dst_reg64>, rax` while keeping both `<L1>:` and `<L2>:` labels so external jumps remain valid.
   - `mov` never modifies `RFLAGS`, so `ZF` tested by `jz` is preserved for `cmovne`.
   - Restrict `<dst>` to 64-bit GP registers excluding `rax`/`rsp`/`rbp`, and `<safe_src>` to GP registers, small decimal immediates, or `[rbp - ...]` local stack slots (never arbitrary pointer dereferences that could fault speculatively).
   - Works identically on Windows (`qword ptr [rbp - N]`) and POSIX (`qword [rbp - N]`).

3. **Compatibility & impact**:
   - `cmov*` is baseline x86-64 (requires no `--target-feature` flag, per `ADR-0084` Decision 2 `2A`).
   - Only fires at `-O1` (`g_opt_level >= 1`). `-O0` output is unchanged.
   - Brings `tests/bit_ops/` to full `12/12` dual-frontend parity.

4. **Rejected alternative**:
   - Rewriting `AST_IF` directly inside `compiler/src/codegen_x64.mtm`: would duplicate register-cache/type/shadow-space invariants and add branching risk to the 13k-line codegen module. Handling it as Rule 15 in `asm_peephole.mtm` naturally composes with Phase 4 leaf register promotion and works across Win64 and SysV/Darwin.

5. **Verification & expected value source**:
   - Baseline `tests/bit_ops/` on `bootstrap/matumc.exe` is `11/11` (missing `cmov_o1_asm`).
   - Target: `bit_ops` `12/12` on both `stage0` and `bootstrap/matumc.exe`, and `python tools/verify.py --bootstrap` exits `0` (fixed point + full self-hosted suite).

## Acceptance Criteria

- [x] `compiler/src/asm_peephole.mtm` Rule 15 emits `cmovne` on safe 6-line `jz <L1>; mov rax, <src>; mov <dst>, rax; jmp <L2>; <L1>:; <L2>:` patterns.
- [x] `tests/bit_ops/test.py` runs `cmov_o1_asm` on both C11 and L2 frontends (`12/12` each).
- [x] `python tools/verify.py --bootstrap` exits `0`.

## Verification Output

- `python tools/verify.py --bootstrap`: **`VERIFY OK`** (`225.57s`):
  - 9/9 gates PASS (`check_docs` 0/0, `doc_version` 141 locked docs, `version`, `check_copyright` 145 files, `check_drift`, `gen_ai_index`, `check_context_budget`, `docs_site_selftest`, `docs_site`).
  - `bootstrap (stage1→2→3)` PASS: `28 modules`, SHA256 `C20953E7BA563E4B1850ABA44CFC4BCCC0C95AB102E89311C3CEFB0EC75C6A9D` (`89.39s`).
  - `test (stage0)`: `67 suites | 1273/1273 passed | 0 failed` (`bit_ops 12/12`, `compiler_pkg 44/44`).
  - `test (self-hosted)`: `67 suites | 994/994 passed | 0 failed` (`bit_ops 12/12`, `compiler_pkg 44/44`).
