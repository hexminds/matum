---
card_id: TC-0369
title: CM-12 S3 — Phase out convert_masm_to_linux shim (remove directive rewriting & isolate remaining ptr-strip)
status: Done
level: L3
owner: funnyddq
created: 2027-01-02
refs: [ADR-0072, ADR-0053, CM-12, NP-15, I-02, I-05]
---

# TC-0369: CM-12 S3 — Phase out `convert_masm_to_linux` Shim

## 1. Background & Goal

`CM-12` S1/S1b/S1c (`TC-0338`–`TC-0340`) added target-aware dialect emitters in `compiler/src/codegen_target.mtm`, and S2 (`TC-0365`) flipped `linux-x64` default ABI to native SysV AMD64 (`ADR-0072`). However, `compiler/src/codegen_x64.mtm:12923` still runs the full Linux output buffer through `codegen_target::convert_masm_to_linux()`.

Audit at `7e28fa5` shows `convert_masm_to_linux()` (`compiler/src/codegen_target.mtm:1612-1711`) currently still does four distinct things:
1. Directive rewriting (`EXTERN`/`PUBLIC`/`PROC`/`ENDP`/`.data`/`.code`/`END`) — almost eliminated; only `2` directive literals remain in `codegen_x64.mtm`.
2. Wrapping bare `lea reg, sym` into `lea reg, [rel sym]`.
3. Stripping MASM `<size> ptr` keywords via `emit_line_strip_ptr()` — **437** `<size> ptr` sites remain across `codegen_x64.mtm` (278), `codegen_runtime.mtm` (135), and `asm_peephole.mtm` (24).
4. Appending `emit_linux_win64_shims(out_ab)` when `is_lib == 0`.

Additionally, `is_linux_shim_sym()` (`codegen_target.mtm:206`) is **still live** via `is_darwin_shim_sym()` (`codegen_target.mtm:1720`) and `is_posix_shim_sym()` (`codegen_target.mtm:1728`, called at `codegen_x64.mtm:12719, 12721`), so it **cannot** be deleted until `CM-12` S2b migrates Darwin.

**Goal (this card)**: Execute S3 in safe, auditable scope — remove `convert_masm_to_linux()`'s directive-rewriting & shim-appending responsibilities by moving `emit_linux_win64_shims()` call site into `codegen_x64.mtm` and replacing the remaining 2 directive literals, **or** keep a dedicated single-purpose `normalize_posix_masm_operands()` helper only if `<size> ptr` removal is deferred to S3b.

## 2. Five-Element Design Plan

1. **Changes & File Whitelist**
   - `compiler/src/codegen_target.mtm`: export `emit_linux_win64_shims()` (or call it directly from `codegen_x64.mtm`), remove `convert_masm_to_linux()` directive-rewriting branches (leaving only operand normalization `ptr`-strip / `[rel ...]` if S3b is split out, clearly named and documented). Keep `is_linux_shim_sym()` intact for Darwin/POSIX callers.
   - `compiler/src/codegen_x64.mtm`: eliminate the 2 remaining MASM directive literals via `codegen_target` helpers; call `emit_linux_win64_shims(out_ab)` explicitly when `g_linux_x64 != 0 && is_lib == 0` instead of hiding it inside `convert_masm_to_linux()`.
   - `tracking/task-cards/TC-0369-cm12-s3-remove-convert-masm-to-linux.md`: this card.
   - `docs/plan/compiler-maturity-plan.md` & `docs/development-status.md`: update `CM-12` progress row & latest measured verification baseline after closeout.
   - `.ai/sessions/SESSION-20270102-*.md`: closeout handoff.
2. **Technical Approach**
   - **S3a (this card)**: Prove zero MASM directive literals remain on the `linux-x64` emit path, move `emit_linux_win64_shims()` to an explicit call in `codegen_x64.mtm`, and delete the dead `EXTERN`/`PUBLIC`/`PROC`/`ENDP`/`.data`/`.code`/`END` rewriting code from `convert_masm_to_linux()`. What remains (if any `<size> ptr` stripping is still required for `tatum --syntax=tatum`) is isolated behind a single, explicitly-scoped `strip_masm_ptr_and_rel()` pass — making S3b purely mechanical.
   - **S3b (follow-up card)**: Replace the 437 `<size> ptr` literals in `codegen_x64.mtm` (278), `codegen_runtime.mtm` (135), and `asm_peephole.mtm` (24) with target-aware helpers (`buf_ptr_prefix`), then delete `strip_masm_ptr_and_rel()`.
   - **Darwin (`convert_masm_to_darwin` / `is_linux_shim_sym`)**: Untouched in this card; gated on `CM-12` S2b with a real macOS host.
3. **Compatibility & Impact**
   - Zero language, IR, CLI, or ABI changes.
   - Windows x64 emitted assembly must remain byte-identical (I-05).
   - Linux x64 emitted assembly must remain functionally identical (and ideally byte-identical for non-directive lines); verified on Linux host (`ubuntu`) if available, or flagged as unverified if not.
   - `is_linux_shim_sym()` remains unchanged to avoid breaking `darwin-x64`.
4. **Rejected Alternative & Rationale**
   - *Rejected*: Big-bang rewrite of all 437 `<size> ptr` sites + deletion of `is_linux_shim_sym()` + deletion of `convert_masm_to_linux()` in a single commit.
   - *Rationale*: Touching 437 operand sites across `codegen_x64.mtm`, `codegen_runtime.mtm`, and `asm_peephole.mtm` simultaneously creates high regression risk across Windows/Linux/macOS fixed points and makes bisection difficult; deleting `is_linux_shim_sym()` would directly break `is_darwin_shim_sym()` (`codegen_target.mtm:1720`).
5. **Verification Method & Expected Value Source**
   - Windows (PowerShell): `python tools/verify.py --bootstrap` → exit `0`, 10/10 gates PASS, stage2 == stage3 fixed point, stage0 `1236/1236`, self-hosted `967/967`.
   - Note: `linux-x64` runtime execution requires a Linux host (ubuntu) or GitHub Actions `build-linux` after push; record exact uncovered surface if Linux is not re-run locally.
   - `git grep` check confirming zero `convert_masm_to_linux` directive-rewrite branches remain.

## 3. Acceptance Criteria

- [x] `emit_linux_win64_shims()` is called explicitly from `codegen_x64.mtm` when `g_linux_x64 != 0 && is_lib == 0`.
- [x] The 2 remaining MASM directive literals in `codegen_x64.mtm` are emitted via target-aware `codegen_target` helpers.
- [x] Dead MASM directive-rewriting branches (`EXTERN`/`PUBLIC`/`PROC`/`ENDP`/`.data`/`.code`/`END`) are removed from `convert_masm_to_linux()` (renamed to `normalize_linux_operands`).
- [x] `is_linux_shim_sym()` remains intact for `is_darwin_shim_sym()` / `is_posix_shim_sym()`.
- [x] Windows `python tools/verify.py --bootstrap` exits `0` with stage2 == stage3 fixed point (`E5F729A02303BBB35613B641A4F7129347107C00BBBAE30F3B670F8891C81947`) and 0 failed tests (`stage0` 1236/1236, self-hosted 967/967, `174.19s`).
- [x] No unrelated edits; `CM-12` S3b is explicitly documented as follow-up for the remaining 437 `<size> ptr` sites.
- Note (uncovered surface): Linux host (`ubuntu`) was not re-run locally; verify `build-linux` CI after push.
