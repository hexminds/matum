---
id: TC-0382
title: Forward sret hidden-pointer calls (IRF_SRET) in C11 SSA IR
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T22:00:00+08:00
---

# TC-0382: C11 SSA `IRF_SRET` Call Forwarding

## Five-Element Design Plan

1. **Changes & files**:
   - `src/ir/irgen.c` — in `lower_call` (`L3576-L3660`), emit `ssa_emit_lea` for the hidden `sret` local, allow `need_sret` calls into SSA IR when `ssa_value_valid(ssa_sret_addr)`, store `si->flags |= IRF_SRET; si->lhs = ssa_sret_addr;`, and allocate `result` with `dst_type` (`pointer(slot_type)`).
   - `src/ir/ssa.c` — restore `in->flags |= IRF_SRET; in->c = ssa_val_to_ir(si->lhs);` in `ssa_lower_to_ir_with_meta`, track `si->lhs` as used when `(ins->flags & IRF_SRET)` in DCE (`L2072`, `L2169`) and live intervals (`L2900`), and skip inlining `IRF_SRET` calls (`L2313`).
   - `src/backend/x64_ssa.c` — explicitly decline `IRF_SRET` in `ssa_op_supported` (`L115`, delegating codegen to `x64_ir`).
   - `tests/ir_ssa/test.py` — add `ir_ssa/test_tc0382_ssa_sret_call` verifying a caller invoking a struct-returning (`sret`) function stays complete in `--ssa-stats`, appears in `--ssa-lower`, and returns the expected runtime exit code under `-O1 --ssa-codegen`.
   - `tracking/ssa-fallback-audit.md` — record full 28-module before/after impact of `TC-0382`.

2. **Technical approach**:
   - After `TC-0381` (`54bc52d`), **12 of the remaining 16 unique incomplete functions (75%)** in `compiler/matum.toml` first hit `incomplete = 1` on `sret=1, ssa_ok=1` calls (`m27__env_get`, `m27__open_file`, `m27__read_file`, `m27__read_pipe_timeout`, `m27__write_file`, `m27__path_exists`, `m27__path_kind`, `m27__arg_get`, `env_read_lit`, `pkg_fetch__pf_getenv`, `pkg_fetch__pf_run_capture`, `backend_8086__b86_getenv`).
   - Reusing `SsaInstr.flags` (`IRF_SRET`) and `SsaInstr.lhs` (unused on `IR_CALL`) keeps `SsaInstr` layout unchanged and IR platform-independent (`I-02`).

3. **Compatibility & impact**:
   - Pure C11 IR/frontend/backend guard change; no syntax, CLI, ABI, or L2 (`compiler/src/`) change.
   - `ssa_val_to_ir` / `ssa_lower_to_ir_with_meta` reconstruct the exact same `IR_CALL` (`in->dst.type = pointer(slot_type)`, `in->type = ret_type`, `in->flags |= IRF_SRET`, `in->c = sret_addr`) as `irgen.c`.
   - All readers of `si->lhs` on `IR_CALL` guard strictly on `(ins->flags & IRF_SRET)`.

4. **Rejected alternative**:
   - Adding a dedicated `SsaValue sret_addr` field to `SsaInstr`: rejected because `SsaInstr.lhs` is unused on `IR_CALL` and gating on `IRF_SRET` avoids bloating every `SsaInstr` in memory.

5. **Verification & expected value source**:
   - Baseline before change (`54bc52d`): **183** total hits, **16** unique incomplete funcs (`12` first-hit `sret=1`, `3` `L4018`, `1` `driver_main`), **76** `L3658` hits.
   - Target after change: `ir_ssa` **80/80 PASS**, `format.py --check` OK, `verify.py --gates-only` OK, and `compiler/matum.toml` unique incomplete funcs drop sharply from `16` toward `4`.

## Acceptance Criteria

- [x] `src/ir/irgen.c`, `src/ir/ssa.c`, and `src/backend/x64_ssa.c` forward and guard `IRF_SRET` calls cleanly.
- [x] Fixed latent `match`-arm `cx->ssa_env_count` leak in `src/ir/irgen.c` (revealed by `ssa_validate_program` on `env_read_lit` once `sret=1` stopped masking it).
- [x] `tests/ir_ssa/test.py` includes `ir_ssa/test_tc0382_ssa_sret_call` (with `match` + `if` dominance coverage) and `ir_ssa` passes (**80/80**).
- [x] Full 28-module audit before/after is recorded in `tracking/ssa-fallback-audit.md`.
- [x] `python tools/format.py --check src/ir/irgen.c src/ir/ssa.c src/backend/x64_ssa.c` and `python tools/verify.py --gates-only` pass.

## Measured Impact

- `compiler/matum.toml` (all 28 modules, braced instrumentation with `--build-define`, **0** `ssa_validate_program` errors):
  - Unique incomplete funcs: **`16 -> 4` (`-75.0%`)** (cumulative since `TC-0378`: **`36 -> 4`, `-88.9%`**)
  - Total `incomplete = 1` hits: **`183 -> 155` (`-15.3%`)** (cumulative: **`244 -> 155`, `-36.5%`**)
  - `L3668` call emission hits: **`76 -> 60`** (`sret=1`: **`16 -> 0`**)
  - `L9033` `lower_return`: **`12 -> 0` (`-100.0%`)**
- Full report: [ssa-fallback-audit.md](../ssa-fallback-audit.md) §11.
