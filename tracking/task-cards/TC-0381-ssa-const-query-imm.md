---
id: TC-0381
title: Emit SSA immediate values for AST_SIZEOF, AST_ALIGNOF, AST_OFFSETOF, and AST_COMPTIME_BLOCK
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T21:57:00+08:00
---

# TC-0381: C11 SSA Immediate Values for Compile-Time Layout Queries & `comptime` Blocks

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/irgen.c` — in `lower_expr` (`L7035-L7050`), set `cx->ssa_last = ssa_value_imm(...)` for `AST_SIZEOF`, `AST_ALIGNOF`, `AST_OFFSETOF` (`TYPE_USIZE`), and `AST_COMPTIME_BLOCK` (`TYPE_I64`).
   - `tests/ir_ssa/test.py` — add `ir_ssa/test_tc0381_ssa_const_queries` verifying functions using `size_of`, `align_of`, `offset_of`, and `comptime { ... }` stay complete in `--ssa-stats` and compute exact runtime results under `-O1 --ssa-codegen`.
   - `tracking/ssa-fallback-audit.md` — record full 28-module before/after impact of `TC-0381`.

2. **Technical approach**:
   - Tracing `invalid_ssa_val` (**89** `ssa_ok=0` triggers) in `compiler/src/` pointed directly to `malloc(cast(usize, size_of(T)))` (`lexer.mtm:38`) and `cast(usize, ncap) * size_of(pointer(byte))` (`pkg_meta.mtm:904`).
   - All four compile-time integer nodes returned `ir_imm(...)` without updating `cx->ssa_last`, leaving stale/invalid SSA values that cascaded into `lower_binary` (`L4253`), `lower_call` (`L3658`), and `lower_deref_assign` (`L8553`).

3. **Compatibility & impact**:
   - Pure C11 IR/frontend change; no syntax, CLI, ABI, or L2 (`compiler/src/`) change.
   - Emits ordinary `ssa_value_imm` constants (already handled everywhere in `ssa.c` and `x64_ssa.c`, `I-02` clean).

4. **Rejected alternative**:
   - Patching only `AST_SIZEOF`: rejected because `AST_ALIGNOF`, `AST_OFFSETOF`, and `AST_COMPTIME_BLOCK` are adjacent lines with the exact same omission and identical fix.

5. **Verification & expected value source**:
   - Baseline before change (`7154f09`): **217** total hits, **30** unique incomplete funcs, **91** `L3658` hits, **60** `L4253` hits, **89** `invalid_ssa_val` triggers.
   - Target after change: `ir_ssa` **79/79 PASS**, `format.py --check` OK, `verify.py --gates-only` OK, and sharp drop in `invalid_ssa_val` / `L4253` / total hits on the full 28-module audit.

## Acceptance Criteria

- [x] `src/ir/irgen.c` emits `ssa_value_imm` into `cx->ssa_last` for `AST_SIZEOF`, `AST_ALIGNOF`, `AST_OFFSETOF`, and `AST_COMPTIME_BLOCK`.
- [x] `tests/ir_ssa/test.py` includes `ir_ssa/test_tc0381_ssa_const_queries` and `ir_ssa` passes (**79/79**).
- [x] Full 28-module audit before/after is recorded in `tracking/ssa-fallback-audit.md`.
- [x] `python tools/format.py --check src/ir/irgen.c` and `python tools/verify.py --gates-only` pass.

## Measured Impact

- `compiler/matum.toml` (all 28 modules, braced instrumentation with `--build-define`):
  - Unique incomplete funcs: **`30 -> 16` (`-46.7%`)**
  - Total `incomplete = 1` hits: **`217 -> 183` (`-15.7%`)**
  - `L3658` call emission hits: **`91 -> 76` (`-16.5%`)** (`malloc`: `7 -> 0`, `realloc`: `6 -> 0`)
  - `L4253` `lower_binary`: **`60 -> 47` (`-21.7%`)**
  - `L4018` `lower_binary` ptr add: **`35 -> 30` (`-14.3%`)**
  - `invalid_ssa_val` triggers: **`89 -> 74` (`-16.9%`)**
- Full report: [ssa-fallback-audit.md](../ssa-fallback-audit.md) §10.
