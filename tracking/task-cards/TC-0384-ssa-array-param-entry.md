---
id: TC-0384
title: Emit SSA entry block params for array parameters (clear final 2 L11877 hits)
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T22:11:00+08:00
---

# TC-0384: SSA Entry Block Params for Array Parameters

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/irgen.c`: in `lower_function` (`L11867-L11879`), allow `is_array` parameters when `ssa_scalar_ok(type_make_pointer(pt))` (or `ssa_scalar_ok(pt)`), adding the entry block param with `ssa_pt = type_make_pointer(pt)`, `pv.is_array = 1; pv.is_param = 1;`, and binding it in `ssa_env_set`.
   - `src/ir/ssa.c`: in `ssa_is_inlinable_leaf`, skip callees whose entry block params have `is_array == 1` or whose instructions reference `lhs.is_array` / `rhs.is_array`.
   - `tests/ir_ssa/test.py`: add `ir_ssa/test_tc0384_ssa_array_param_entry` verifying that `sum_arr(a: i32[], n: i32)` itself stays complete in `--ssa-stats`, appears in `--ssa-lower`, and returns exit code `42` under `-O1 --ssa-codegen`.
   - `tracking/ssa-fallback-audit.md`: record §13 showing **0** total `incomplete = 1` hits across all 28 modules of `compiler/matum.toml`.

2. **Technical approach**:
   - After `TC-0383` (`4242481`), only **2** `incomplete = 1` hits remained across all 28 modules of `compiler/matum.toml`: `m27__sys_argv` (`src/lib/sys.mtm:601`) and `m29__read_line` (`src/lib/stdio.mtm:286`), both hitting `L11877` solely for `char[]` array parameters (`is_array == 1`).
   - `x64_ssa_func_supported` (`src/backend/x64_ssa.c:188`) already declines any function with `fn->params[i].is_array == 1`, and `ssa_lower_to_ir_with_meta` preserves `fn->params[i].is_array` from `mf->params[k]`. Zero struct layout changes and IR remains platform-independent (`I-02`).

3. **Compatibility & impact**:
   - Pure C11 IR/frontend guard change; no syntax, CLI, ABI, or L2 (`compiler/src/`) change.
   - `x64_ssa` continues delegating functions with array parameters to `x64_ir`.

4. **Rejected alternative**:
   - Changing `sys_argv` / `read_line` signatures from `char[]` to `pointer(char)`: rejected because it changes public stdlib contracts and does not fix `L11877` for user code with array parameters.

5. **Verification & expected value source**:
   - Baseline before change (`4242481`): **2** `incomplete = 1` hits (`m27__sys_argv`, `m29__read_line` at `L11877`), **0** body-incomplete functions.
   - Target after change: **0** `incomplete = 1` hits and **0** `ssa_validate_program` errors across all 28 modules of `compiler/matum.toml`, `ir_ssa` **82/82 PASS**, `format.py --check` OK, `verify.py --gates-only` OK.

## Acceptance Criteria

- [x] `src/ir/irgen.c` emits SSA entry block params for `is_array` parameters.
- [x] `src/ir/ssa.c` skips inlining callees with `is_array` params or operands.
- [x] `tests/ir_ssa/test.py` includes `ir_ssa/test_tc0384_ssa_array_param_entry` and `ir_ssa` passes (**82/82**).
- [x] Full 28-module audit reports **0** `incomplete = 1` hits and **0** `ssa_validate_program` errors.
- [x] `python tools/format.py --check src/ir/irgen.c src/ir/ssa.c` and `python tools/verify.py --gates-only` pass.

## Measured Impact

- `compiler/matum.toml` (all 28 modules, braced instrumentation with `--build-define`):
  - `TOTAL [SSA_INC] lines: 0` (down from `2` after `TC-0383` and `244` after `TC-0378`, **-100.0%**)
  - `UNIQUE INCOMPLETE FUNCS: 0` (down from `38` after `TC-0378`, **-100.0%**)
  - `ssa_validate_program`: **0** errors
- Full report: [ssa-fallback-audit.md](../ssa-fallback-audit.md) §13.
