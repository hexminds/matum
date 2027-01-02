---
id: TC-0379
title: Keep str-to-pointer call arguments in C11 SSA IR (BUG-158 parity)
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T21:46:00+08:00
---

# TC-0379: C11 SSA `str_to_ptr` Call Argument Forwarding (Next Slice after `TC-0378`)

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/irgen.c` — in `build_call_args` at the BUG-158 string-to-`pointer(T)` branch (`L3506-L3515`), store `ssa_args[i] = cx->ssa_last` with `ssa_args[i].type = expected_type` instead of unconditionally setting `*ssa_ok = 0`; only clear `*ssa_ok = 0` when `!ssa_value_valid(cx->ssa_last)`.
   - `tests/ir_ssa/test.py` — add `ir_ssa/test_tc0379_ssa_str_to_ptr_call_arg` verifying that a caller passing a string literal to a `pointer(u8)` callee stays in `--ssa-stats`, lowers to a single-slot `pointer(u8)` call argument under `--ssa-lower`, and returns the expected runtime exit code.
   - `tracking/ssa-fallback-audit.md` — record the full 28-module `--build-define` audit baseline (with the corrected braced instrumentation — removing the earlier braceless-`if` `L5375` artifact) and the before/after impact of `TC-0379`.

2. **Technical approach**:
   - Full 28-module `compiler/matum.toml` braced audit after `TC-0378` (`33d481d`) measured:
     - **244** total `incomplete = 1` hits across **36** unique incomplete functions;
     - `L3650` (`lower_call`) is still the #1 hit site: **118 / 244 (48.4%)**, with **102 / 118 (86.4%)** caused by `ssa_ok == 0` (vs. 16 `sret=1`);
     - Inside `build_call_args`, `str_to_ptr` (BUG-158 single-slot string -> `pointer(T)`) fired **107** times — the single largest `ssa_ok = 0` trigger in `compiler/src/`.
   - `ssa_lower_to_ir_with_meta` (`src/ir/ssa.c:1304-1312`) and `ssa_val_to_ir` (`src/ir/ssa.c:859-865`) already preserve `IRV_STR`, `lit_index`, `is_string = 1`, and `v.type` into `IrCallArg.{op, pass_type, mode = IR_ARG_GP}`, producing the exact same IR as `irgen.c`.
   - `x64_ssa.c:119-125` already rejects non-scalar and `IRV_STR` call arguments cleanly (delegating codegen to `x64_ir.c`), and `ssa_is_inlinable_leaf` (`src/ir/ssa.c:2281`) already rejects `IR_CALL`.

3. **Compatibility & impact**:
   - Pure C11 IR/frontend change; no syntax, CLI, ABI, or L2 (`compiler/src/`) change.
   - `x64_ssa` behavior for callers with `str_to_ptr` remains a safe fallback to `x64_ir`, while SSA optimization passes stay enabled on the caller.
   - Note: `decay_agg_ptr` (34 hits) and `sret=1` (16 hits, 12 first-hit funcs) remain deferred to follow-up slices to keep this change minimal.

4. **Rejected alternative**:
   - Teaching `x64_ssa.c` to emit `IRV_STR` / `pointer(T)` operands directly in this same card: rejected to keep `TC-0379` scoped strictly to IR completeness and avoid mixing backend register-allocation changes with frontend SSA forwarding.

5. **Verification & expected value source**:
   - Baseline before change: braced full-28-module `compiler/matum.toml` audit measured **244** total hits / **36** unique incomplete funcs / **118** `L3650` hits / **107** `str_to_ptr` `ssa_ok=0` triggers.
   - Target after change:
     - New `ir_ssa/test_tc0379_ssa_str_to_ptr_call_arg` passes.
     - `python tools/test.py -c ir_ssa` passes 100%.
     - Re-running the braced full-28-module audit shows `str_to_ptr` drops from **107 -> 0** (or near-0 if any non-SSA `String` expressions fail `ssa_value_valid`) and measures exact `L3650` / total hit reduction.

## Acceptance Criteria

- [x] `src/ir/irgen.c` forwards `str_to_ptr` call args into `ssa_args[i]` with `expected_type`.
- [x] `tests/ir_ssa/test.py` includes `ir_ssa/test_tc0379_ssa_str_to_ptr_call_arg` and `ir_ssa` passes (**77/77**).
- [x] Braced full-28-module audit before/after is recorded in `tracking/ssa-fallback-audit.md`.
- [x] `python tools/format.py --check src/ir/irgen.c` and `python tools/verify.py --gates-only` pass.

## Measured Impact

- `compiler/matum.toml` (all 28 modules, braced instrumentation with `--build-define`):
  - `str_to_ptr` `ssa_ok=0` triggers: **`107 -> 0` (`-100.0%`)**
  - `L3650/L3654` call emission hits: **`118 -> 91` (`-22.9%`)**
  - Total `incomplete = 1` hits: **`244 -> 217` (`-11.1%`)**
  - Unique incomplete funcs: **`36 -> 30` (`-16.7%`)**
  - `codegen_mono__ab_str`: **`22 -> 0`**, `sema_mem__lin_report`: **`3 -> 0`**
- Full report: [ssa-fallback-audit.md](../ssa-fallback-audit.md).
