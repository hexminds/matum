---
id: TC-0378
title: Forward call metadata (sym_plain_extern, sym_export_name, call_abi) in C11 SSA IR
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T21:33:00+08:00
---

# TC-0378: C11 SSA Call Metadata Forwarding (`L3648` Fallback Reduction)

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/ssa.h` — add `sym_plain_extern`, `sym_export_name`, and `call_abi` fields to `SsaInstr`.
   - `src/ir/irgen.c` — remove `!in->sym_plain_extern && !in->sym_export_name && in->call_abi == CALL_ABI_DEFAULT` from the `incomplete = 1` gate at `L3634`, and copy all three fields (plus existing `sym_overload_index`) onto the emitted `SsaInstr`.
   - `src/ir/ssa.c` — preserve `sym_plain_extern`, `sym_export_name`, and `call_abi` in `ssa_lower_to_ir_with_meta`, and forbid inlining across `sym_plain_extern` / `sym_export_name` / non-default `call_abi` boundaries in `ssa_is_inlinable_leaf`.
   - `src/backend/x64_ssa.c` — check `in->call_abi != CALL_ABI_DEFAULT` in `resolve_call_target` (clean fallback to `x64_ir`), and resolve `sym_export_name` / `sym_plain_extern` directly when not found in `prog->funcs[]`.
   - `tests/ir_ssa/` — add regression cases for callers invoking `#[export_name]` and plain `extern` / explicit-ABI functions under `-O1` / `--ssa-codegen` / `--ssa-lower`.

2. **Technical approach**:
   - Read-only audit (`scratch/run_ssa_audit.py`) measured `L3648` (`call_sym_from_decl` call emission site) as the #1 real-world `SsaFunc.incomplete = 1` trigger:
     - `compiler/src/`: **479 / 595 hits (80.5%)** across the scanned prefix;
     - `tests/**/*.mtm`: **1368 / 2154 hits (63.5%)** across 149 files.
   - Carrying `sym_plain_extern`, `sym_export_name`, and `call_abi` directly on `SsaInstr` keeps the IR completely platform-independent (`I-02`), mirrors the existing `sym_overload_index` forwarding pattern on `SsaInstr`, and lets callers stay on the SSA optimization path (`ssa_optimize_program` + `x64_ssa` for default ABI, clean `x64_ir` fallback for mixed ABI).

3. **Compatibility & impact**:
   - Pure C11 frontend/IR/backend change; no language syntax, CLI flag, ABI, or L2 (`compiler/src/`) behavior change.
   - `ssa_is_inlinable_leaf` refuses to inline across `sym_plain_extern` / `sym_export_name` / non-default `call_abi` calls, preventing mis-inlining of external or ABI-sensitive symbols.
   - `x64_ssa` continues to decline non-default `call_abi` calls safely (delegating to `x64_ir`), while `sym_plain_extern` and `sym_export_name` with `CALL_ABI_DEFAULT` stay on `x64_ssa`.

4. **Rejected alternative**:
   - Keeping `incomplete = 1` and only trying to emit `x64_ssa` in `x64_ssa.c`: rejected because `ssa_optimize_program`, `ssa_validate_program`, `ssa_inline_func_calls`, and `ssa_analyze_f64_vec_loop` all skip `f->incomplete` functions, losing all SSA optimizations on callers of ordinary `extern` or `#[export_name]` functions.
   - Also forwarding `self_op`, `indirect_fp`, and `need_sret` in the same card: deferred to a follow-up card to keep this L2 change minimal, auditable, and easy to verify.

5. **Verification & expected value source**:
   - Baseline before change: `tests/ir_ssa/` green; read-only audit measured `L3648` at `1368` hits in `149` test files and `479` hits in `compiler/src/`.
   - Target after change:
     - New `tests/ir_ssa/` cases pass (verifying `#[export_name]`, plain `extern`, and explicit `call_abi` behavior + symbol names under `-O1` / `--ssa-lower`).
     - `python tools/verify.py` exits `0` (all gates + `build` + full `stage0` 67 suites green).
     - Re-running the read-only audit confirms a sharp drop in `L3648` hits across `tests/` and `compiler/src/`.

## Acceptance Criteria

- [x] `SsaInstr` carries `sym_plain_extern`, `sym_export_name`, and `call_abi` (`I-02` clean).
- [x] `src/ir/irgen.c` no longer marks callers `incomplete = 1` solely for calling `sym_plain_extern`, `sym_export_name`, or non-default `call_abi` callees.
- [x] `src/ir/ssa.c` forwards those fields during lowering and blocks inlining across them.
- [x] `src/backend/x64_ssa.c` resolves `sym_export_name` / `sym_plain_extern` and cleanly declines non-default `call_abi`.
- [x] New `tests/ir_ssa/` regression test passes (`ir_ssa` **76/76**) and full before/after audit is recorded in `tracking/ssa-fallback-audit.md`.

## Measured Impact

- `compiler/src/` (scanned prefix): **`595 -> 120` hits (`-79.8%`)**, **`22 -> 12` unique incomplete funcs (`-45.5%`)**, `L3648/L3650` **`479 -> 72` (`-85.0%`)**, `L4008/L4010` **`30 -> 0` (`-100%`)**.
- `tests/**/*.mtm`: **`2154 -> 2138` hits**, `x64_os` **`3 -> 0`**, `abi` **`2 -> 0`**.
- Full report: [ssa-fallback-audit.md](../ssa-fallback-audit.md).
