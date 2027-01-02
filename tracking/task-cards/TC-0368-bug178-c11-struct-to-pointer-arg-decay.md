---
card_id: TC-0368
title: Fix BUG-178: C11 implicit struct-to-pointer argument address decay
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T09:58:34+08:00
related_fr: [FR-13, FR-23]
related_adr: [ADR-0004, ADR-0065]
related_task: []
related: [BUG-178, BUG-158, TC-0366]
---

# TC-0368 — Fix BUG-178: C11 Struct-to-Pointer Argument Decay

## 1. Goal

Fix `BUG-178`: the C11 stage0 compiler miscompiles Matum self-hosted compiler source
`compiler/src/codegen_x64.mtm` so that the resulting `bootstrap/matumc-stage1` crashes/hangs
when compiling any user program with a `str` (or `i128`) parameter. Restore frontend parity
with the L2 self-hosted compiler for passing an aggregate lvalue to a pointer/reference
parameter.

## 2. Basis

- FR-13 acceptance: "`functions/` covers language calls; `tests/freestanding/test_linux.py` verifies SysV aggregate args/returns, stack fallback, and strings via a GCC C caller; `extern` struct return-by-value remains rejected by the IR frontend"
- FR-23 acceptance: "`python tools/bootstrap.py` (`matumc-stage2 == matumc-stage3 -> matumc` SHA-256 match; Linux defaults to Tatum native syntax with NASM compatibility path); `bootstrap/` covers stage1 fixture assertions and error diagnostics"
- Design: `docs/low-level-design.md` §2 IR / §3 Calling Convention; L2 reference semantics in `compiler/src/codegen_x64.mtm` `emit_call` (aggregates passed as source address, `emit_lvalue_addr`) and `emit_expr` (`is_pair_ty` for 16-byte `str`/`i128`).
- ADR-0004 (Accepted) bootstrap fixed point; ADR-0065 (Accepted) `str` 16-byte `{ptr, len}`.

## 3. Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/irgen.c`: `build_call_args` — decay aggregate lvalue argument to address when the declared parameter is a pointer/reference type; `resolve_overload` — allow the same decay during overload scoring.
   - `tests/refs/test_struct_arg_decay.mtm` + `tests/refs/test.py`: dual-frontend positive case covering struct lvalue → `pointer(S)` mutation plus `str` parameter.
   - `tests/compiler_pkg/test.py`: regression check compiling a `str`-parameter program with the freshly built stage1 (`out_exe`), directly guarding the BUG-178 symptom.
   - `tracking/bug-log.md`: `BUG-178` → `Fixed` with root cause and evidence.
   - `docs/development-status.md`, `docs/plan/compiler-maturity-plan.md`: `+0.1` once each.
   - `.ai/STATUS.md`, `.ai/sessions/SESSION-20270102-06.md`, `tracking/task-cards/INDEX.md`: session handoff and index refresh.
2. **Technical approach**:
   - In `build_call_args`, when `decl` supplies `expected_type` with `type_is_pointer(type_strip_const(expected_type))` and `at` is `TYPE_STRUCT`/`TYPE_ENUM` (no pointer indirection), verify `type_agg_name_deep(expected_type)` matches `expr_struct_name_cx(cx, arg)` (diagnose mismatch via `irgen_error_at` as in the struct-value branch), then call `lower_struct_base(cx, arg)` (emits `IR_LEA` + SSA `lea` where valid), add as single `IR_ARG_GP` with `expected_type`, and set `*ssa_ok = 0` to force the non-SSA call emission path (same policy as struct-by-value and `BUG-158` string→pointer).
   - In `resolve_overload`, treat `type_is_struct(actual_type)` with `type_is_pointer(expected_type)` as a match when `type_agg_name_deep(expected_type)` equals `expr_struct_name_cx(cx, arg)`, with a small penalty so exact pointer matches win.
   - Reuse `lower_struct_base_ex` (already handles local, global, array element, tuple literal, `as_dynamic`) rather than duplicating address computation.
3. **Compatibility & impact**:
   - No change to IR opcode set, backend ABI, CLI, or file format; only fixes C11 frontend call-argument lowering to match L2 semantics that `compiler/src/` already relies on (~100 implicit `ab_*(fn_ab, ...)` call sites in `codegen_x64.mtm`).
   - Defaults/no-debug output stays deterministic; SSA dual-emission marks such calls incomplete (existing policy).
   - Non-negative impact expected on both stage0 and self-hosted suites; must preserve `matumc-stage2 == matumc-stage3` fixed point.
4. **Rejected alternative**:
   - **Rewrite `compiler/src/codegen_x64.mtm` to use explicit `address(fn_ab)` everywhere**: would mask the frontend divergence without fixing the miscompiler; any future user program passing a struct to a pointer parameter would still be miscompiled, and it touches dozens of unrelated L2 lines. Rejected.
   - **Coerce in the backend (`x64_ir.c`) when a struct `IR_LOAD` feeds a pointer param**: argument types are already lowered by then, so the original lvalue identity is lost; also leaves SSA and overload resolution inconsistent. Rejected.
5. **Verification & expected results**:
   - Red stage before fix: `bootstrap/matumc-stage1.exe` built from C11 stage0 fails/hangs on `build/probe/bug178/p2.mtm` (`function take(x: str): i32`) and on `tests/refs/test_struct_arg_decay.mtm` under stage0 (expects `13\n4\n3`, gets wrong value/crash).
   - Green stage after rebuilding stage0 and stage1: `tests/refs` `test_struct_arg_decay` passes on both `matumc-stage0` and self-hosted `matumc`; fresh stage1 compiles `str`-param source with `rc=0`; dual-platform `python tools/verify.py --bootstrap` exits `0` with fixed-point SHA equality.

## Allowed Files (Whitelist)

- `src/ir/irgen.c`
- `tests/refs/test_struct_arg_decay.mtm`
- `tests/refs/test.py`
- `tests/compiler_pkg/test.py`
- `tracking/bug-log.md`
- `docs/development-status.md`
- `docs/plan/compiler-maturity-plan.md`
- `.ai/STATUS.md`
- `.ai/sessions/SESSION-20270102-06.md`
- `tracking/task-cards/INDEX.md`
- `tracking/task-cards/TC-0368-bug178-c11-struct-to-pointer-arg-decay.md`

## Prohibitions

- Do not change invariants I-01–I-12, IR opcode contracts, or ABI.
- Do not edit `compiler/src/` to work around the frontend bug.
- Do not weaken tests or bypass gates.
- Do not commit/push without explicit user authorization.
- All `AGENTS.md` red lines apply.

## Acceptance Criteria

- [x] Red stage recorded (command + failure output).
- [x] Green stage recorded (command + pass counts) for both frontends.
- [x] Freshly built C11 `stage1` compiles `str`-parameter source with `rc=0` (BUG-178 symptom gone).
- [x] Dual-platform `python tools/verify.py --bootstrap` exits `0` with fixed point.
- [x] `python tools/gen_ai_index.py` refreshed; controlled docs bumped `+0.1` once.
- [x] `tracking/bug-log.md` `BUG-178` → `Fixed`; task-level DoD checked.

## Actual Changes / Deviations

- `src/ir/irgen.c`: added aggregate-lvalue → `pointer(T)`/`ref(T)`/`mut ref(T)` decay in `build_call_args` (nominal type check reusing `agg_names_equal`, `lower_struct_base`, single `IR_ARG_GP`, `*ssa_ok = 0`) and matching overload allowance (+2 penalty) in `resolve_overload`.
- `tests/refs/test_struct_arg_decay.mtm` + `tests/refs/test.py`: new dual-frontend case expecting `13\n4\n3`.
- `tests/compiler_pkg/test.py`: new `bug178_stage1_str_param` check compiling a `str`-parameter source with the freshly built stage1.
- `tracking/bug-log.md` `BUG-178` → `Fixed`; `docs/development-status.md` 0.212→0.213; `docs/plan/compiler-maturity-plan.md` 0.59→0.60.
- Red evidence (2027-01-02 Windows, `MATUM_COMPILER=build/release/matumc-stage0.exe`): `tests/refs` 23/24 (`refs/test_struct_arg_decay` FAIL; stage0 binary `run=139` while L2 stage2 outputs `13\n4\n3`); `tests/compiler_pkg` 43/44 (`compiler_pkg/bug178_stage1_str_param` FAIL `exit=3221225477`); original `sp_min.mtm` on bootstrapped stage1 `rc=139`. Root cause confirmed via isolated instrumented copy under gitignored `build/probe/bug178/ctree` (`mov eax, dword ptr [rbp-40]` vs `lea rax, [rbp-40]`).
- Green evidence: `tests/refs` 24/24; `tests/compiler_pkg` 44/44; rebuilt stage1 `p2.mtm` / `sp_min.mtm` `-S -o` both `rc=0`. Ubuntu `VERIFY OK` 79.04s (10/10 gates, fixed point `81E077FB35DB044E59EB1C7786299201BB991710D9D4338AEA7F2ED97043E71E`, stage0 1196/1196 + self-hosted 943/943); Windows `VERIFY OK` 185.80s (10/10 gates, fixed point `864F85D45A86872236E19FB63518783A4456FDF99D5CCD767FED306072D24B30`, stage0 1236/1236 + self-hosted 967/967).
- Deviation: the first Windows `verify.py --bootstrap` invocation failed at the `gen_ai_index` gate in 7.02s because the new task card had not yet been registered in `tracking/task-cards/INDEX.md`; no build/test stage ran in that attempt. After `python tools/gen_ai_index.py`, the single full Windows verification passed.
