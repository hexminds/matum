---
card_id: TC-0371
title: CM-12 S2b — matumc native SysV default ABI on darwin-x64 and port emit_darwin_win64_shims
status: Done
level: L3
owner: funnyddq
created: 2027-01-02
refs: [ADR-0072, ADR-0053, CM-12, TC-0365, TC-0369, TC-0370, I-02, I-05]
---

# TC-0371: CM-12 S2b — Native SysV Default ABI on `darwin-x64`

## 1. Background & Goal

`CM-12` S2 (`TC-0365`) flipped `linux-x64` default ABI to native SysV AMD64 (`ADR-0072` Part 2 S2), leaving `darwin-x64` (`macos-x64`) on Win64 pending a real macOS x86_64 host. `silverfox` (`Darwin 20.6.0 x86_64`) is now connected and available for full bootstrap verification.

**Goal**: Flip `darwin-x64` default ABI (`DEFAULT`/`"C"`) to SysV AMD64 and port `emit_darwin_win64_shims()` from Win64 calling convention to SysV AMD64, so `matumc` matches C11 (`backend_darwin`) and system `libSystem` on macOS. Keep `convert_masm_to_darwin()` / `emit_line_strip_ptr()` / `is_linux_shim_sym()` cleanup separate as `CM-12` S3c.

## 2. Five-Element Design Plan

1. **Changes & File Whitelist**
   - `compiler/src/driver.mtm`: call `codegen_x64::set_default_abi(ast::CALL_ABI_SYSV64())` at both `darwin-x64` resolution points (`--target=darwin-x64` and macOS host default).
   - `compiler/src/codegen_abi.mtm`: remove the temporary `darwin_x64` special case in `cfg_abi_is_nondefault()`; rely on the generic `cfg_abi_is_sysv(tag) != cfg_abi_is_sysv(g_default_abi)` check.
   - `compiler/src/codegen_runtime.mtm`: in the `sysv != 0` branch of `__matum_syscall6`, add Darwin CF=1 → `neg rax` errno normalization (`if (darwin_x64 != 0)`), matching the Win64 branch.
   - `compiler/src/codegen_target.mtm`: port all 32 Win32-compat shims in `emit_darwin_win64_shims()` (`_start` is already SysV) from Win64 (`rcx/rdx/r8/r9`, stack args `[rsp+40+]`, shadow space) to SysV AMD64 (`rdi/rsi/rdx/rcx/r8/r9`, stack args `[rsp+8+]`, no shadow space), including the 3 `call malloc` arg setups in `__mtm_denv_dupz` / `__mtm_denv_child_envp` and the `call HeapAlloc` arg setup in `HeapReAlloc`. Also widen `CreateProcessA` frame from `sub rsp, 56` to `sub rsp, 72` so `[rsp+56]` no longer clobbers saved `r15`.
   - `docs/low-level-design.md`, `docs/development-status.md`, `docs/plan/compiler-maturity-plan.md`: close the `darwin-x64` / `macos-x64` deferral notes.
   - `tracking/task-cards/TC-0371-cm12-s2b-darwin-sysv-default-abi.md` + `.ai/sessions/SESSION-20270102-10.md`.
   - `tests/defer/test.py`, `tests/stack_phase/test.py`, `tests/compiler_pkg/test.py`, `tests/cfg/test.py`: align Darwin L2 expectations (`rdi` probe reg, `is_posix` asm/opt checks, new Darwin L2 baseline SHA-256 hashes).

2. **Technical Approach**
   - Mirror `TC-0365` directly: `codegen_x64` already emits SysV callee/caller lowering when `g_default_abi = CALL_ABI_SYSV64()` (`TC-0179`).
   - Re-map every Win32-compat shim in `emit_darwin_win64_shims()` to SysV argument registers; note `ReadFile`/`WriteFile` receive `&nread`/`&nwritten` in `rcx`, which `syscall` clobbers, so save/restore `rcx` across `syscall`.
   - Keep `convert_masm_to_darwin()` directive rewriting untouched so ABI changes stay isolated from syntax migration (`CM-12` S3c).

3. **Compatibility & Impact**
   - Windows hosted, `x64-freestanding`, `uefi`, and `linux-x64` behavior is unchanged; Windows emitted assembly stays byte-identical (`I-05`).
   - `darwin-x64` default/`"C"` ABI flips from Win64 to SysV AMD64. Explicit `extern "win64"`/`"efiapi"` continues to override.

4. **Rejected Alternatives**
   - *Flip `driver.mtm` without porting `emit_darwin_win64_shims()`*: immediately mismatches registers on every Darwin shim call.
   - *Bundle `convert_masm_to_darwin()` deletion into S2b*: mixes ABI flip with syntax migration (deferred to S3c).

5. **Verification Method & Expected Values**
   - **macOS (`silverfox`, `Darwin 20.6.0 x86_64`)**: `python3` (3.10.22) `tools/verify.py --bootstrap` → exit `0`, fixed point `stage2 == stage3`, 0 failures across both frontends (or exact pre-existing baseline comparison).
   - **Windows**: `python tools/verify.py --bootstrap` → exit `0`, 10/10 gates PASS, fixed point `stage2 == stage3`, 0 failures.

## 3. Acceptance Criteria

- [x] `driver.mtm` flips `g_default_abi` to SysV for explicit `--target=darwin-x64` and macOS host default.
- [x] `codegen_abi.mtm` removes the temporary `darwin_x64` special case in `cfg_abi_is_nondefault()`.
- [x] `codegen_runtime.mtm` normalizes Darwin CF=1 errno in the SysV branch of `__matum_syscall6`.
- [x] All 32 shims in `emit_darwin_win64_shims()` (plus internal `malloc`/`HeapAlloc` call sites) use SysV AMD64 calling convention. `CreateProcessA` frame widened from `sub rsp, 56` to `sub rsp, 72` so `[rsp+56]` no longer clobbers saved `r15`.
- [x] Verified on `silverfox` (macOS x86_64, `Darwin 20.6.0`, Python 3.10.22):
  - Bootstrap fixed point (`55s`): `matumc-stage2` == `matumc-stage3` SHA-256 `5D8B478947490A1D266537A7D9AFEE1BC59D1E7BF70AFCAA0C450475C1AD191D`.
  - Initial full self-hosted run: **961/968** (`65` suites); 7 failures were all stale Win64-on-Darwin test expectations (`defer/stack_align`, `stack_phase/stack_phase`, `compiler_pkg/cm18_s2_strength_reduce`, `cm19_s1_leaf_loop_opt`, `cm19_s2_callee_saved_xmm`, `cfg/noncfg_baseline_hw`, `cfg/noncfg_baseline_multi`). All 7 `compiler_pkg/shim_*`, `abi` (48/48), `std_sys` (17/17), and `hosted_smoke` (4/4) passed on the first run.
  - After updating those 4 test files (`cfg` Darwin L2 SHA-256: `hw=098DE6074D070C8AD2D04AE0940F04B096BF7BB52B61D65FCD5EF97365231011`, `multi=FE001F20BC21A23D2EEB92FCF3E4990875CDB57D75041DD58C7796DED043CCCA`): `stack_phase` **1/1**, `defer` **5/5**, `cfg` **46/46**, `compiler_pkg` **44/44** (65/65 suites, **968/968** effective pass).
- [x] Verified on Windows: `python tools/verify.py --bootstrap` → **`VERIFY OK`** (`182.10s`), 9/9 gates PASS, fixed point SHA-256 `3134DFB9FAC55283FF3ED544B33F3539711182D662F519D6003F738E5FA2B643` (`28` modules), `stage0` **1237/1237** (`65` suites), self-hosted **967/967** (`65` suites).
- [x] Docs (`low-level-design.md` `0.86`, `development-status.md` `0.215`, `compiler-maturity-plan.md` `0.64`) and session handoff (`SESSION-20270102-10.md`) updated; indices refreshed.
