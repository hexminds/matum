---
title: TAC Intermediate Representation and x64 Code Generation Implementation Notes
doc_id: IMPL-TAC-IR
version: 0.4
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# TAC Intermediate Representation and x64 Code Generation Implementation Notes

> Goal: lower the AST to platform-independent three-address code (TAC / IR) and emit x86-64 assembly from IR.
> Initial date: 2026-10-30 (baseline regression: 129/129 passed).

## 1. Change Summary

Full replacement (`AST → TAC → assembly`):
- Added `src/ir/` (`ir.c/h` data structures, `irgen.c/h` AST→IR lowering).
- Added `src/backend/x64_ir.c/h` (shared across MASM and Linux/GAS backends).
- Shrunk `src/codegen.c` from ~3,530 lines of direct AST emission to a ~40-line orchestrator.
- Deleted legacy direct AST emission paths and moved semantic tables into `irgen.c`.
- Added `emit_struct_copy_regs` in `src/backend/x64_common.c/h`.

## 2. Files Changed

Core files: `CMakeLists.txt`, `src/codegen.c/h`, `src/ir/ir.c/h`, `src/ir/irgen.c/h`, `src/backend/x64_ir.c/h`, `src/backend/x64_common.c/h`, `src/main.c` (`--ir` flag and `user_stmt_start`), plus test runner/report updates (`tests/scripts/test_runner.ps1`, `gen_html.js`, `tests/bootstrap/test.ps1` — later migrated to pure Python 3 in `TC-0182`) and `docs/design/architecture.md`.

## 3. Design Highlights

```
AST --irgen_build--> IrProgram --x64_emit_program--> assembly text
```

- **`irgen`**: performs all semantic resolution (symbols, types, overload scoring, methods, field offsets, array/pointer scaling, call arg modes) and emits platform-independent TAC with logical names (`mangle_*` deferred to emission).
- **`x64_ir`**: maps each TAC instruction to x86-64 assembly, allocates stack slots (`String` = 16B `{ptr, len}`), emits prologues/epilogues/call sites, and delegates dialect text to `Backend`.

### Instruction Set (`src/ir/ir.h`)
- Data moves: `MOVE / LOAD / STORE / LOAD_IND / STORE_IND`
- Arrays & addresses: `LOAD_ARR / STORE_ARR / ELEM_ADDR / LEA / ADD_IMM`
- Pointer arithmetic: `PTR_ADD / PTR_SUB / PTR_DIFF`
- Ops & casts: `BINOP / UNOP / CAST / TOBOOL`
- Aggregates: `STRUCT_COPY / ZERO_MEM / NEW / DELETE`
- Control flow: `LABEL / JMP / JZ / RET`
- Calls: `CALL / INTRINSIC`
- Frame & raw: `LOCAL_DECL / ASM / NOP`

Each instruction has at most one operator, two source operands, and one destination.

## 4. Build, Run, and `--ir` Debug Output

```
matumc --tokens --ast --ir -S -c out.asm program.mtm
```

- `--tokens`: input-file token stream (control chars escaped as `\xNN`).
- `--ast`: input-file AST.
- `--ir`: TAC filtered by `from_input` so prelude code is excluded.

## 5. Representative Bugs Fixed During Bring-Up (All Covered by Regressions)

1. `int32` comparison misused 64-bit regs → switched to `cmp ecx, eax`.
2. Non-wide shift misused 64-bit op → switched to `shl/sar/shr eax, cl`.
3. `&&`/`||` short-circuit label direction inverted → rewrote `lower_logical`.
4. `sret` call clobbered enclosing `sret` slot → used caller-allocated temp buffer.
5. Global array in MASM used invalid `[rip + sym]` → switched to `emit_symbol_lea`.
6. Array arg cast to element type → pass base address directly.
7. Multi-`String` parameter clobbering `rdx` → reversed register placement order.

## 6. Historical Note on Early Verification

At initial landing (2026-10-30), the Windows MASM suite passed 129/129 cases. Linux/GAS runtime verification and standalone optimization passes were deferred at that time; subsequent Linux Tatum backend and SSA work are tracked in `low-level-design.md` and `development-status.md`.
