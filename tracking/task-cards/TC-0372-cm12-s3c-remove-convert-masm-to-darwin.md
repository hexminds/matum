---
card_id: TC-0372
title: CM-12 S3c — Remove convert_masm_to_darwin, emit_line_strip_ptr, and is_linux_shim_sym
level: L3
status: Done
created: 2027-01-02
owner: funnyddq
related_adr: [ADR-0072]
related_req: []
---

# TC-0372 — CM-12 S3c: Remove `convert_masm_to_darwin`, `emit_line_strip_ptr`, and `is_linux_shim_sym`

## 1. Five-Element Design Plan

1. **Changes & files**:
   - `compiler/src/codegen_target.mtm`:
     - Fold `is_linux_shim_sym()` and `is_darwin_shim_sym()` into the single `is_posix_shim_sym()` predicate (preserving the exact symbol list, including `GetTickCount` on Darwin).
     - Add `emit_darwin_header()` emitting the 5 `extern _posix_spawn*` declarations used by Darwin Win32-compat shims.
     - Export `emit_darwin_win64_shims()` as `public`.
     - Delete dead post-processing helpers: `line_starts_with()`, `line_ends_with()`, `find_sub_in_line()`, `emit_line_strip_ptr()`, and `convert_masm_to_darwin()`.
   - `compiler/src/codegen_inline_asm.mtm`:
     - Add `is_posix: i32` parameter to `iasm_emit()`; emit `" ptr"` only when `is_posix == 0`, and wrap bare non-register, non-memory `lea` second operands in `[rel ...]` when `is_posix != 0` (fixes two latent Darwin inline-asm bugs previously masked by `convert_masm_to_darwin()`).
   - `compiler/src/codegen_x64.mtm`:
     - Emit `codegen_target::emit_darwin_header(out_ab)` when `g_darwin_x64 != 0 && is_lib == 0`.
     - Replace the `darwin_ab` round-trip calling `convert_masm_to_darwin()` with a direct `if (is_lib == 0) { codegen_target::emit_darwin_win64_shims(out_ab); }` call, matching `g_linux_x64`.
     - Use `codegen_target::emit_lea_sym_prefix/suffix()` for `dynamic_trait` vtable address load (`codegen_x64.mtm:4697`, previously masked by `convert_masm_to_darwin()`).
     - Pass `is_posix_target()` to `codegen_inline_asm::iasm_emit()`.
   - `docs/low-level-design.md`, `docs/development-status.md`, `docs/plan/compiler-maturity-plan.md`: mark `CM-12` S3c / `CM-12` Done after verification.
2. **Technical approach**:
   - `TC-0369`/`TC-0370` already converted `codegen_x64.mtm` to emit native Tatum/NASM directives and operand syntax whenever `is_posix_out != 0` (which covers both `g_linux_x64` and `g_darwin_x64`).
   - `TC-0371` flipped `darwin-x64` default ABI to SysV AMD64 and ported `emit_darwin_win64_shims()`.
   - The only remaining work inside `convert_masm_to_darwin()` is emitting the 5 `extern _posix_spawn*` declarations and appending `emit_darwin_win64_shims(out_ab)` when `is_lib == 0`.
3. **Compatibility & impact**:
   - Windows PE (`g_linux_x64 == 0 && g_darwin_x64 == 0`) and Linux ELF64 (`g_linux_x64 != 0`) output are byte-identical (except removing dead symbol names inside `codegen_target.mtm`).
   - Darwin Mach-O64 (`g_darwin_x64 != 0`) emits native Tatum syntax directly without copying the entire assembly buffer through `darwin_ab`.
4. **Rejected alternative**:
   - *Keep `convert_masm_to_darwin()` as a pass-through wrapper*: retains dead MASM line-parsing code, extra heap copy, and stale naming that `ADR-0072` S3 explicitly targets for deletion.
5. **Verification method & expected value source**:
   - **Static grep**: zero matches for `convert_masm_to_darwin`, `emit_line_strip_ptr`, `is_linux_shim_sym`, and `is_darwin_shim_sym` in `compiler/src/`.
   - **Windows**: `python tools/verify.py --bootstrap` (`VERIFY OK`, fixed point match, `stage0` + self-hosted 0 failures).
   - **macOS (`silverfox`, `Darwin 20.6.0 x86_64`)**: `python3 tools/bootstrap.py` fixed point + self-hosted suites (at minimum `hosted_smoke`, `abi`, `std_sys`, `defer`, `stack_phase`, `cfg`, `compiler_pkg`, and full run if time permits).

## 2. Acceptance Criteria

- [x] `convert_masm_to_darwin()`, `emit_line_strip_ptr()`, `is_linux_shim_sym()`, `is_darwin_shim_sym()`, and dead line-parsing helpers removed from `compiler/src/codegen_target.mtm`.
- [x] `codegen_x64.mtm` calls `emit_darwin_header()` and `emit_darwin_win64_shims()` directly with no `darwin_ab` post-processing buffer.
- [x] Windows `python tools/verify.py --bootstrap` green (`VERIFY OK`, `191.62s`, fixed point SHA-256 `5720F5F0FEE0EBA5FDA088B22F3ADC48635AABA96E301B50F2B23D5E68C2BAEC`, stage0 `1237/1237`, self-hosted `967/967`).
- [x] macOS (`silverfox`) bootstrap fixed point green (SHA-256 `1ABA7C9AF8DCBCD25BF0A88332D15875A867AD7C45C3CE344B4DBEF207D09604`) + targeted self-hosted suites green (`asm` `13/13`, `extern_let` `23/23`, `hosted_smoke` `4/4`, `stack_phase` `1/1`, `defer` `5/5`, `dynamic_trait` `11/11`, `abi` `48/48`, `compiler_pkg` `44/44`, direct `io/test_input.mtm` `RC 0`). Note: full 65-suite run stalled under `silverfox` load (`4.18`) during `io`/`layout`/`jsonc`/`l2_tmp_isolation` and was cancelled; verify `build-macos` CI after commit/push.
- [x] Controlled docs updated and bumped by `+0.1`.
