---
id: TC-0383
title: Emit SSA IR_LOAD for local arrays and forward array-param call args
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T22:08:00+08:00
---

# TC-0383: Local-Array SSA `IR_LOAD` & `array_param` Call-Arg Forwarding

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/irgen.c`:
     - In `lower_ident` (`L3754-L3765`), when `cx->ssa_on && v->is_array`, emit `IR_LOAD` with `ssa_value_local(g_ssa_prog, v->type, v->name, 1, v->is_param, v->is_string)` and result type `type_make_pointer(v->type)` (matching the existing `is_global_array` branch immediately below at `L3771-L3781`), and set `cx->ssa_last = res`. Otherwise when `!ssa_scalar_ok(v->type)`, explicitly clear `cx->ssa_last = ssa_invalid()`.
     - In `build_call_args` (`L3529-L3536`), forward `ssa_args[i] = cx->ssa_last;` on the `expr_is_array_argument` branch instead of unconditionally clearing `*ssa_ok = 0` (still clearing `*ssa_ok = 0` when `!ssa_value_valid(cx->ssa_last)`).
   - `src/backend/x64_ssa.c`:
     - In `ssa_val_operand_supported`, return `0` when `v->is_array` so `x64_ssa` cleanly delegates local-array `IR_LOAD` functions to `x64_ir`.
     - In `ssa_op_supported` (`IR_CALL`), also guard `!in->args[i].is_array`.
   - `tests/ir_ssa/test.py`:
     - Add `ir_ssa/test_tc0383_ssa_local_array_param` verifying that a function using a local array for pointer arithmetic and passing it to an array parameter stays complete in `--ssa-stats`, appears in `--ssa-lower`, and returns the expected runtime exit code under `-O1 --ssa-codegen`.
   - `tracking/ssa-fallback-audit.md`:
     - Record §12 full 28-module before/after impact for the remaining 4 functions (`driver_main`, `sema_mem__di_check_match`, `sema_mem__di_check_stmt`, `codegen_mono__mono_expand`).

2. **Technical approach**:
   - Runtime instrumentation of `compiler/matum.toml` (all 28 modules with `--build-define`) after `TC-0382` proved that all 4 remaining incomplete functions share the same root cause:
     - `codegen_mono__mono_expand`, `sema_mem__di_check_match`, and `sema_mem__di_check_stmt` all first hit `L4028` (`ptr_add l=0 r=1 lt=25 rt=25`), where `lt=25` is `AST_IDENT` for a local array because `lower_ident` skipped updating `cx->ssa_last` when `v->is_array == 1`.
     - `driver_main` first hit `L3668` (`callee=m27__sys_argv`, `ssa_ok=0`) because `build_call_args` unconditionally set `*ssa_ok = 0` for `array_param` arguments.
   - `ssa_value_local` and `ssa_val_to_ir` in `src/ir/ssa.c` already carry `is_array`, `is_param`, and `is_string`. Zero struct layout changes and IR remains platform-independent (`I-02`).

3. **Compatibility & impact**:
   - Pure C11 IR/frontend/backend guard change; no syntax, CLI, ABI, or L2 (`compiler/src/`) change.
   - `x64_ssa` refuses `v->is_array` operands, delegating machine code emission to `x64_ir` with identical semantics.

4. **Rejected alternative**:
   - Teaching `x64_ssa.c` to emit `lea` for local `is_array` `IR_LOAD` directly in this slice: rejected to keep the slice minimal and low-risk (matching `TC-0379`, `TC-0380`, and `TC-0382`, where `x64_ssa` cleanly delegates non-scalar/address-taking ops to `x64_ir`).

5. **Verification & expected value source**:
   - Baseline before change (`0e313db`): **4** remaining non-param incomplete functions (`driver_main`, `sema_mem__di_check_match`, `sema_mem__di_check_stmt`, `codegen_mono__mono_expand`), **155** total `incomplete = 1` hits (plus 2 `L11859` non-scalar-param hits: `m27__sys_argv`, `m29__read_line`).
   - Target after change: `ir_ssa` **81/81 PASS**, `format.py --check` OK, `verify.py --gates-only` OK, and full 28-module audit reports **0** `ssa_validate_program` errors and drops the 4 remaining functions toward **0**.

## Acceptance Criteria

- [x] `src/ir/irgen.c` emits SSA `IR_LOAD` for local `is_array` identifiers and forwards `array_param` call args.
- [x] `src/backend/x64_ssa.c` safely declines `v->is_array` operands/args to `x64_ir`.
- [x] `tests/ir_ssa/test.py` includes `ir_ssa/test_tc0383_ssa_local_array_param` and `ir_ssa` passes (**81/81**).
- [x] Full 28-module audit before/after is recorded in `tracking/ssa-fallback-audit.md` with **0** validation errors.
- [x] `python tools/format.py --check src/ir/irgen.c src/backend/x64_ssa.c` and `python tools/verify.py --gates-only` pass.

## Measured Impact

- `compiler/matum.toml` (all 28 modules, braced instrumentation with `--build-define`, **0** `ssa_validate_program` errors):
  - All 4 remaining body-incomplete functions cleared to **0** hits: `driver_main` (`93 -> 0`), `sema_mem__di_check_stmt` (`36 -> 0`), `sema_mem__di_check_match` (`14 -> 0`), `codegen_mono__mono_expand` (`12 -> 0`).
  - Total `incomplete = 1` hits: **`155 -> 2`** (only `L11877` non-scalar-param hits in `m27__sys_argv` and `m29__read_line`).
- Full report: [ssa-fallback-audit.md](../ssa-fallback-audit.md) §12.
