---
id: TC-0385
title: Close unconditional SSA fallbacks for cstr, str.len, packed bitfields, and dyn Trait copies
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T22:22:00+08:00
---

# TC-0385: Close Unconditional SSA Fallbacks (Batch A)

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/ssa.h`: declare `ssa_value_cstr(SsaProgram *p, int lit_index, const char *name)`.
   - `src/ir/ssa.c`: implement `ssa_value_cstr`; handle `IRV_CSTR` in `ssa_val_to_ir` and `ssa_li_use`.
   - `src/ir/irgen.c`:
     - Allow `TYPE_CSTR` in `ssa_scalar_ok`.
     - `L7026` (`AST_CSTRING`): emit `ssa_value_cstr` instead of setting `incomplete = 1`.
     - `L6009` (`TYPE_STR.len`): emit SSA `IR_STORE` -> `IR_LEA` -> `IR_ADD_IMM(+8)` -> `IR_LOAD_IND` instead of setting `incomplete = 1`.
     - `L6057` (packed bitfield read) & `L8508` (packed bitfield write): add SSA-emitting helper `emit_bf_binop_ssa` and emit `IR_LOAD_IND` / `IR_CAST` / shift / mask / `IR_STORE_IND` in SSA instead of setting `incomplete = 1`.
     - `L8254` (`dyn Trait` var decl copy) & `L8629` (`dyn Trait` array element copy): emit SSA `IR_STRUCT_COPY` (`imm = 16`) instead of setting `incomplete = 1`.
   - `tests/ir_ssa/test.py`: add regression tests verifying each construct compiles with **0** `incomplete` fallback and returns the exact expected runtime value under `-O1 --ssa-codegen`.

2. **Technical approach**:
   - Context from `TC-0384`: runtime `incomplete = 1` hits across the 28 modules of `compiler/matum.toml` are already `0` (`tracking/ssa-fallback-audit.md` §13), while `src/ir/irgen.c` still contains 62 static `incomplete = 1` lines. Six of those are unconditional source-level gaps exercised by OS/UEFI/kernel code (`c"..."`, `str.len`, packed bitfields, `dyn Trait` fat-pointer copies).
   - Lower each of the 6 sites into existing platform-independent SSA IR opcodes (`IRV_CSTR`, `IR_STORE`, `IR_LEA`, `IR_ADD_IMM`, `IR_LOAD_IND`, `IR_STORE_IND`, `IR_CAST`, `IR_BINOP`, `IR_ELEM_ADDR`, `IR_STRUCT_COPY`). Zero new IR opcodes and zero backend dialect leaks (`I-02`).

3. **Compatibility & impact**:
   - C11 IR/frontend only; no syntax, CLI, ABI, or L2 (`compiler/src/`) change.
   - `x64_ssa` either handles the lowered SSA ops directly or delegates cleanly to `x64_ir` with unchanged output semantics.

4. **Rejected alternative**:
   - Removing all 46 defensive cascading `else if (cx->ssa_on && cx->ssa_func)` branches: rejected because those guards preserve correctness when a sub-operand legitimately falls back (e.g., `i128`↔float casts or inline `asm`).

5. **Verification & expected value source**:
   - Baseline before change: `python tools/test.py -c ir_ssa` green (82/82 expected, confirmed before edits).
   - After change: new tests in `tests/ir_ssa/test.py` pass (confirming `--ssa-lower` emits SSA for `cstr`, `str.len`, packed bitfields R/W, and `dyn Trait` copies, with exact exit codes under `-O1 --ssa-codegen`); `python tools/format.py --check src/ir/ssa.h src/ir/ssa.c src/ir/irgen.c` OK; `python tools/verify.py` green.

## Acceptance Criteria

- [ ] `AST_CSTRING` (`L7026`) emits `ssa_value_cstr` with no unconditional `incomplete = 1`.
- [ ] `TYPE_STR.len` (`L6009`) emits SSA `store`/`lea`/`add_imm(+8)`/`load_ind` with no unconditional `incomplete = 1`.
- [ ] Packed bitfield read (`L6057`) and write (`L8508`) emit SSA instructions with no unconditional `incomplete = 1`.
- [ ] `dyn Trait` 16B copy on var decl (`L8254`) and array assign (`L8629`) emit SSA `struct_copy` (`imm = 16`) with no unconditional `incomplete = 1`.
- [ ] New `ir_ssa` tests fail before the change (red) and pass after (green).
- [ ] `python tools/format.py --check` and `python tools/verify.py` exit `0`.
