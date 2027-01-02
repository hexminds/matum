---
id: TC-0375
title: CM-16 S2 — Compile-time popcnt/tzcnt/lzcnt intrinsics and opportunistic -O1 cmov*
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T13:35:00+08:00
adr: ADR-0084
---

# TC-0375: CM-16 S2 — `popcnt` / `tzcnt` / `lzcnt` Intrinsics & `-O1` `cmov*`

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/ir.h` & `src/ir/ir.c` — add `IRI_POPCNT`, `IRI_TZCNT`, `IRI_LZCNT` under `IR_INTRINSIC` (platform-independent; no x86 mnemonics in `src/ir/`).
   - `src/ir/irgen.c` — register `popcnt`, `tzcnt`, `lzcnt` as safe intrinsics (1 integer argument -> `u64`), emit `IR_INTRINSIC` with verbatim diagnostics (`<name>() requires 1 argument`, `<name>() requires an integer argument`). Mark `ssa_last` invalid when lowered so SSA backend falls back cleanly to `x64_ir.c`.
   - `src/backend/x64_ir.h` & `src/backend/x64_ir.c` — add `x64_emit_set_target_features(int mask)` and `x64_emit_set_opt_level(int level)`; allow `IRI_POPCNT`/`IRI_TZCNT`/`IRI_LZCNT` in static user programs; emit single hardware instruction (`popcnt`/`tzcnt`/`lzcnt`) when enabled by `g_target_features` or deterministic branchless 64-bit SWAR fallback (using signed-63-bit decimal constants compatible with MASM/NASM/Tatum/GAS) when disabled. Zero runtime CPUID probes.
   - `src/backend/x64_ir.c` — at `-O1` (`g_opt_level >= 1`), emit baseline `cmovne` for simple branchless `IR_JZ` + single scalar `IR_STORE` + `IR_LABEL` conditional updates of a local integer variable (4/8-byte, non-volatile, non-atomic) from a scalar immediate or local.
   - `src/main.c` — call `x64_emit_set_target_features(cfg_info.target_features)` and `x64_emit_set_opt_level(opt_level)`.
   - `compiler/src/codegen_types.mtm` — add `cty_bit_call_kind` for `popcnt`/`tzcnt`/`lzcnt`.
   - `compiler/src/codegen_x64.mtm` — add `set_target_features` (via `codegen_ctx` or module global), return `TY_U64()` in `expr_type_tag`, emit `emit_bit_intrinsic_call` with identical validation, hardware/SWAR dispatch, and zero runtime CPUID.
   - `compiler/src/driver.mtm` — pass `tf_mask` to `codegen_x64::set_target_features(tf_mask)`.
   - `tests/bit_ops/` (`meta.json`, `test.py`) — new dual-frontend suite testing `popcnt`/`tzcnt`/`lzcnt` on edge values (`0`, `1`, `0x8000000000000000`, `0xFFFFFFFFFFFFFFFF`, mixed bit patterns, narrow `u8`/`u32` zero-extension) under both default (SWAR) and `--target-feature=+popcnt,+bmi1,+lzcnt` (hardware), verifying asm contains hardware instruction when enabled and no `cpuid` ever, plus `compile_error` cases for wrong arity and non-integer arg.
   - `docs/plan/compiler-maturity-plan.md` & `docs/traceability.md` — mark `CM-16` S2 Done and keep S3 pending.

2. **Technical approach**:
   - Reuse `IR_INTRINSIC` with `IRI_POPCNT`, `IRI_TZCNT`, `IRI_LZCNT` rather than adding three top-level `IrOp` values to minimize switch churn across `ir.c`/`ssa.c` while keeping `src/ir/` strictly platform-independent (`I-02`).
   - SWAR fallback uses positive 63-bit decimal constants (`6148914691236517205`, `3689348814741910323`, `1085102592571150095`, `72340172838076673`) so identical instruction text works across MASM, Tatum, NASM, and GAS.
   - `tzcnt(0)` computes `(0 & -0) - 1 = 0xFFFFFFFFFFFFFFFF` -> popcount `64`.
   - `lzcnt(0)` computes `~smear(0) = 0xFFFFFFFFFFFFFFFF` -> popcount `64`.
   - When `TARGET_FEAT_POPCNT` is enabled without `bmi1`/`lzcnt`, SWAR `tzcnt`/`lzcnt` may reuse single `popcnt rax, rax` as the final step (still compile-time only, zero CPUID).
   - For narrow integer arguments (8/16/32-bit), zero-extend to 64-bit before executing `popcnt`/`tzcnt`/`lzcnt`.
   - In L2, simple `if (cond) { x = val; }` at `-O1` (when `val` is a literal or local) can optionally use `cmovne` if straightforward; C11 `x64_ir.c` handles `IR_JZ + IR_STORE + IR_LABEL` cleanly.

3. **Compatibility & impact**:
   - Default flags emit deterministic SWAR code that runs on every x86-64 CPU and freestanding kernel.
   - Explicit `--target-feature=+popcnt,+bmi1,+lzcnt` emits the single hardware instructions.
   - Zero runtime CPUID probes or dispatch stubs.

4. **Rejected alternative**:
   - Emitting runtime `cpuid` dispatch stubs or hard-failing when calling `popcnt`/`tzcnt`/`lzcnt` without the corresponding feature flag — explicitly rejected by `ADR-0084` Decision 2 (`2A`).
   - Using `rep bsf`/`rep bsr` for `tzcnt`/`lzcnt` fallback — undefined on zero input on pre-BMI1/ABM CPUs.

5. **Verification & expected value source**:
   - Expected bit counts are mathematically defined (`tzcnt(0) == 64`, `lzcnt(0) == 64`, `popcnt(0) == 0`, `popcnt(0xFFFFFFFFFFFFFFFF) == 64`).
   - Assembly inspection verifies presence of `popcnt`/`tzcnt`/`lzcnt` with flags enabled, absence with default flags, and absence of `cpuid` in both modes.
   - Run `python tools/format.py` on modified C files, then `python tools/verify.py --bootstrap`.

## Acceptance Criteria

- [x] `popcnt`, `tzcnt`, `lzcnt` work identically on both C11 and L2 frontends for edge values (`0`, `1`, `1 << 63`, `0 - 1`, narrow ints).
- [x] With `--target-feature=+popcnt,+bmi1,+lzcnt`, emitted asm contains the hardware instructions and zero `cpuid`.
- [x] With default flags, emitted asm uses branchless SWAR fallback (no `popcnt`/`tzcnt`/`lzcnt` instruction, no `cpuid`).
- [x] Negative diagnostics match verbatim on both frontends (`<name>() requires 1 argument`, `<name>() requires an integer argument`).
- [x] C11 `-O1` emits baseline `cmovne` on simple conditional scalar update.
- [x] `python tools/verify.py --bootstrap` exits `0`.

## Verification Output

- `python tools/verify.py --bootstrap`: **`VERIFY OK`** (`180.12s`):
  - 10/10 gates PASS (`check_docs`, `doc_version` 141 locked docs, `docs_site`, `clang_format` 8 files).
  - `bootstrap (stage1→2→3)` PASS: `28 modules`, SHA256 `64A92E1594712AC9867F583E96D6A973167C876D8A7E8B2FFFC66DB5A62AAD75` (`62.98s`).
  - `test (stage0)`: `66 suites | 1261/1261 passed | 0 failed` (`bit_ops 12/12`).
  - `test (self-hosted)`: `66 suites | 990/990 passed | 0 failed` (`bit_ops 11/11`).

## Notes

- Pre-existing L2 issue discovered while writing `tests/bit_ops/test.py`: decimal literal `9223372036854775808` (`2^63`) triggers `error: tatum assemble failed` (`The system cannot find the path specified.`). Logged as `BUG-181`; test uses `1 << 63` to stay focused on bit intrinsics.
