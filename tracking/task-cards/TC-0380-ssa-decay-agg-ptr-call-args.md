---
id: TC-0380
title: Keep aggregate-to-pointer decay call arguments in C11 SSA IR (BUG-178 parity)
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T21:53:00+08:00
---

# TC-0380: C11 SSA `decay_agg_ptr` Call Argument Forwarding (Next Slice after `TC-0379`)

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/irgen.c` — in `build_call_args` at the BUG-178 aggregate-to-`pointer(T)` decay branch (`L3468-L3472`), store `ssa_args[i] = cx->ssa_last` with `ssa_args[i].type = expected_type` instead of unconditionally clearing `*ssa_ok = 0`; only clear `*ssa_ok = 0` when `!ssa_value_valid(cx->ssa_last)`.
   - `tests/ir_ssa/test.py` — add `ir_ssa/test_tc0380_ssa_decay_agg_ptr_call_arg` verifying a caller passing a local struct lvalue to a `pointer(Pair)` callee stays in `--ssa-stats`, appears in `--ssa-lower`, and executes cleanly under `--ssa-codegen -o`.
   - `tracking/ssa-fallback-audit.md` — record before/after numbers for `TC-0380` on the full 28-module `compiler/matum.toml` audit.

2. **Technical approach**:
   - In the full 28-module audit after `TC-0379` (`54900be`), `decay_agg_ptr` fired **34 times** in `build_call_args` — the largest remaining named `ssa_ok = 0` branch.
   - `lower_struct_base(cx, arg)` (`src/ir/irgen.c:3152-3181`) already updates `cx->ssa_last` for local pointers, local aggregates (`ssa_emit_lea`), and global aggregates (`ssa_emit_lea`).
   - `ssa_lower_to_ir_with_meta` preserves `si->args[a].type` into `IrCallArg.{op.type, pass_type, mode = IR_ARG_GP}`, and `x64_ssa.c:119-125` safely declines non-scalar `pointer(T)` call args (delegating codegen to `x64_ir`).

3. **Compatibility & impact**:
   - Pure C11 IR/frontend change; no syntax, CLI, ABI, or L2 (`compiler/src/`) change.
   - `x64_ssa` continues to fall back cleanly to `x64_ir` for callers with `pointer(T)` call args while keeping SSA optimizations enabled on the caller.

4. **Rejected alternative**:
   - Combining `decay_agg_ptr` with `sret=1` or `x64_ssa` pointer-argument codegen in the same card: rejected to keep each L2 change small, reversible, and directly measurable.

5. **Verification & expected value source**:
   - Baseline before change (`54900be`): **217** total hits, **30** unique incomplete funcs, **91** `L3654` hits, **34** `decay_agg_ptr` `ssa_ok=0` triggers.
   - Target after change: `ir_ssa` **78/78 PASS**, `format.py --check` OK, `verify.py --gates-only` OK, and full-28-module audit measures exact `decay_agg_ptr` drop.

## Acceptance Criteria

- [x] `src/ir/irgen.c` forwards `decay_agg_ptr` call args into `ssa_args[i]` with `expected_type`.
- [x] `tests/ir_ssa/test.py` includes `ir_ssa/test_tc0380_ssa_decay_agg_ptr_call_arg` and `ir_ssa` passes (**78/78**).
- [x] Full 28-module audit before/after is recorded in `tracking/ssa-fallback-audit.md`.
- [x] `python tools/format.py --check src/ir/irgen.c` and `python tools/verify.py --gates-only` pass.

## Measured Impact

- `compiler/matum.toml` (all 28 modules, braced instrumentation with `--build-define`):
  - `decay_agg_ptr` `ssa_ok=0` triggers: **`34 -> 0` (`-100.0%`)**
  - Total `incomplete = 1` hits: **`217 -> 217`** (unique funcs **`30 -> 30`**) — the remaining callers hitting `decay_agg_ptr` in `compiler/src/` also hit `invalid_ssa_val` (**89** arg events) or `array_param` (**15** arg events) on another argument in the same call.
- Full report: [ssa-fallback-audit.md](../ssa-fallback-audit.md) §9.
