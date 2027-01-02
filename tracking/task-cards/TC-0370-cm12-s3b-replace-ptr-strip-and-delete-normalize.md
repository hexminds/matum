---
card_id: TC-0370
title: CM-12 S3b — Replace remaining 437 `<size> ptr` literals and delete `normalize_linux_operands`
status: Done
level: L3
owner: funnyddq
created: 2027-01-02
refs: [ADR-0072, CM-12, NP-15, I-02, I-05]
---

# TC-0370: CM-12 S3b — Replace Remaining `<size> ptr` Literals & Delete `normalize_linux_operands`

## 1. Background & Goal

`CM-12` S3a (`TC-0369`, committed `ad8894c`) removed directive rewriting and shim appending from `convert_masm_to_linux()` and isolated the remaining Linux-only post-processing pass as `codegen_target::normalize_linux_operands()` (`compiler/src/codegen_target.mtm:1616`).

At `ad8894c`, `normalize_linux_operands()` does exactly three things:
1. Prepends `bits 64\n` (plus `default rel\n` when `nasm_compat != 0`) to the output buffer.
2. Wraps bare `lea reg, sym` lines into `lea reg, [rel sym]`.
   - Audit of literal `"    lea ..."` strings across `compiler/src/` found **0** bare-symbol candidates (`codegen_runtime.mtm`: 26, `codegen_target.mtm`: 105, `codegen_x64.mtm`: 29 — all already bracketed). Runtime-formatted `lea` sites still need verification during implementation.
3. Strips `" ptr "` (`emit_line_strip_ptr()`, `codegen_target.mtm:1598-1610`), turning MASM `<size> ptr [` into Tatum/NASM `<size> [`.

Exact `<size> ptr` inventory across `compiler/src/` (437 total, no `xmmword ptr`):
- `compiler/src/codegen_x64.mtm` (**278**): `qword ptr` 196, `dword ptr` 51, `word ptr` 15, `byte ptr` 16.
- `compiler/src/codegen_runtime.mtm` (**135**): `byte ptr` 100, `qword ptr` 20, `dword ptr` 15.
- `compiler/src/asm_peephole.mtm` (**24**): `qword ptr` 24 (pattern-matching lines emitted by `codegen_x64.mtm` / `codegen_runtime.mtm`).

**Goal**: Eliminate the remaining 437 `<size> ptr` literals via target-aware helpers so `linux-x64` emits native Tatum/NASM operand syntax directly without post-processing, move the `bits 64` / `default rel` header emission into the target prologue, and delete `normalize_linux_operands()` and `emit_line_strip_ptr()`. Keep `is_linux_shim_sym()` intact for Darwin (`CM-12` S2b).

## 2. Five-Element Design Plan

1. **Changes & File Whitelist**
   - `compiler/matum.toml`: add `"codegen_target"` to `asm_peephole` `deps` (acyclic DAG).
   - `compiler/src/codegen_target.mtm`:
     - Add target-aware header helper `emit_linux_header(ab, nasm_compat)` (emits `bits 64\n` and optional `default rel\n` directly in the prologue).
     - Add target-aware memory-size qualifier helper(s) (e.g. `emit_ptr_kw(ab, posix_out)` emitting `" "` on POSIX / `" ptr "` on MASM, or size-specific `mem_qword(posix_out)` / `mem_dword(posix_out)` / `mem_word(posix_out)` / `mem_byte(posix_out)` returning `"qword "` vs `"qword ptr "`).
     - Delete `normalize_linux_operands()` and `emit_line_strip_ptr()`. Keep `is_linux_shim_sym()` intact for `is_darwin_shim_sym()` / `is_posix_shim_sym()`.
   - `compiler/src/codegen_x64.mtm`:
     - Call `emit_linux_header()` at the start of the `linux-x64` emit path.
     - Replace all **278** `<size> ptr` literals using the target-aware qualifier helper (`is_posix_out` / `g_linux_x64` / `g_darwin_x64`).
     - Remove the `normalize_linux_operands()` call and temporary `nasm_ab` buffer allocation (`codegen_x64.mtm:12925-12936`), calling `emit_linux_win64_shims(out_ab)` directly when `g_linux_x64 != 0 && is_lib == 0`.
   - `compiler/src/codegen_runtime.mtm`:
     - Replace all **135** `<size> ptr` literals using the same helper (threaded with `is_posix_out`).
   - `compiler/src/asm_peephole.mtm`:
     - Update all **24** `qword ptr` match/rewrite sites to be target-aware (matching `qword ptr ` on MASM and `qword ` on POSIX/Tatum, or matching both forms cleanly via a helper).
   - `tracking/task-cards/TC-0370-cm12-s3b-replace-ptr-strip-and-delete-normalize.md`: this card.
   - `docs/plan/compiler-maturity-plan.md` & `docs/development-status.md`: update `CM-12` S3b status and measured baseline at closeout.
   - `.ai/sessions/SESSION-20270102-*.md`: closeout handoff.

2. **Technical Approach**
   - **Step 1 (Header & helper)**: Add `emit_linux_header()` and a single minimal `ptr_kw(is_posix: i32): string` (or `emit_ptr_kw` / `mem_qword`..`mem_byte` returning constant literals `"qword "` vs `"qword ptr "`, zero heap allocation) in `codegen_target.mtm`.
   - **Step 2 (Runtime & peephole first, or batched mechanical replacement)**:
     - Convert `codegen_runtime.mtm` (135 sites) and `asm_peephole.mtm` (24 sites) first, verifying Windows output remains byte-identical (`I-05`).
     - Convert `codegen_x64.mtm` (278 sites). Note: `darwin-x64` still passes through `convert_masm_to_darwin()`; ensure the helper returns MASM `"<size> ptr "` when `g_darwin_x64 != 0` *only* if `convert_masm_to_darwin()` expects it, **or** verify `convert_masm_to_darwin()` is idempotent on already-stripped `"<size> "` operands (it calls the same strip pattern, so `is_posix_out` emitting `"<size> "` directly is safe and prepares S2b).
   - **Step 3 (Verify zero bare `lea reg, sym`)**: Before removing the `lea` branch in `normalize_linux_operands()`, confirm via full Linux test run that no runtime-emitted `lea` lacks `[rel ...]`. If any site is found, wrap it explicitly with the existing `codegen_target` `lea` helper from `CM-12` S1c (`TC-0340`).
   - **Step 4 (Delete shim)**: Remove `normalize_linux_operands()`, `emit_line_strip_ptr()`, and the `nasm_ab` round-trip buffer in `codegen_x64.mtm`.

3. **Compatibility & Impact**
   - Zero language, IR, CLI, or ABI changes.
   - Windows x64 emitted assembly must remain byte-identical (`I-05`).
   - Linux x64 emitted assembly remains functionally identical (and byte-identical except removing the redundant `nasm_ab` copy); `emit_linux_win64_shims(out_ab)` is appended directly to `out_ab`.
   - `darwin-x64` (`convert_masm_to_darwin`) and `is_linux_shim_sym()` are untouched in scope (deferred to `CM-12` S2b), with Darwin behavior preserved.
   - Slight compile-time win on Linux (eliminates a full-buffer byte-by-byte post-pass and extra buffer copy).

4. **Rejected Alternative & Rationale**
   - *Rejected A*: Keep `emit_line_strip_ptr()` permanently as a lightweight Linux-only normalizer.
     - *Rationale*: Leaves `codegen_x64.mtm` / `codegen_runtime.mtm` emitting non-native MASM syntax on POSIX targets, keeps an O(output bytes) extra pass and buffer copy, and fails `CM-12` / `ADR-0072`'s goal of direct dialect emission.
   - *Rejected B*: Run a blind global regex replacing `qword ptr ` → `qword ` unconditionally (breaking Windows MASM compatibility).
     - *Rationale*: `tatum --syntax=masm` on Windows expects valid MASM syntax and Windows emitted output must remain byte-identical (`I-05`).
   - *Rejected C*: Also delete `convert_masm_to_darwin()` and `is_linux_shim_sym()` in this card.
     - *Rationale*: `darwin-x64` ABI flip is explicitly scoped to `CM-12` S2b and requires macOS verification.

5. **Verification Method & Expected Value Source**
   - **Windows** (PowerShell): `python tools/verify.py --bootstrap` → exit `0`, all gates PASS, `stage2 == stage3` fixed point, `stage0` and self-hosted suites 0 failed.
   - **Static grep**: zero matches for `normalize_linux_operands` and `emit_line_strip_ptr` repo-wide; zero remaining raw `(qword|dword|word|byte|xmmword) ptr` literals in `codegen_x64.mtm` / `codegen_runtime.mtm` / `asm_peephole.mtm` outside the single helper definition in `codegen_target.mtm` (and MASM-side peephole branch if kept).
   - **Byte-identity spot check (Windows)**: compare generated `.asm` for a representative fixture before vs after (`I-05`).
   - **Linux (`ubuntu` or GitHub Actions `build-linux`)**: full `--bootstrap` run must pass with 0 failures (proving no runtime `lea` or `<size> ptr` site was missed). If `ubuntu` is not run locally, explicitly mark as uncovered pending `build-linux` CI after push.

## 3. Acceptance Criteria

- [x] `codegen_target.mtm` provides `emit_linux_header()` and target-aware `<size> ptr` qualifier helper(s) (`mem_qword`/`mem_dword`/`mem_word`/`mem_byte`).
- [x] All 437 `<size> ptr` sites across `codegen_x64.mtm` (276 code + 2 comments), `codegen_runtime.mtm` (135), and `asm_peephole.mtm` (14 code + 10 comments) are migrated off raw MASM literals.
- [x] `normalize_linux_operands()` is deleted, and the temporary `nasm_ab` pass in `codegen_x64.mtm` is removed (`emit_line_strip_ptr()` is retained solely for `convert_masm_to_darwin()` until `CM-12` S2b).
- [x] `is_linux_shim_sym()` and `convert_masm_to_darwin()` remain intact (no regression to `darwin-x64`).
- [x] Windows `python tools/verify.py --bootstrap` exits `0` (`200.98s`), 9/9 gates PASS, `stage2 == stage3` fixed point SHA-256 `2289EBEB6097785A5345A989C312E1236FC22E0F6D442F0D531821B657FDCFB8` (`28` modules), `stage0` **1236/1236** (`65` suites), self-hosted **967/967** (`65` suites).
- [ ] Linux `build-linux` CI (or local `ubuntu`) passes `--bootstrap` with 0 failures *(uncovered locally; verify after push)*.
- [x] `docs/plan/compiler-maturity-plan.md` and session handoff (`SESSION-20270102-08.md`) updated at closeout.
