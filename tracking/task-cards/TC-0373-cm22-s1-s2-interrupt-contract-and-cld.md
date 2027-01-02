---
card_id: TC-0373
title: CM-22 S1+S2 — #[interrupt] signature validation, cld prologue, and L2 #[naked] body check parity
level: L2
status: Done
owner: funnyddq
created: 2027-01-02T12:32:00+08:00
related_fr: [FR-30]
related_adr: [ADR-0023, ADR-0083]
related_task: [CM-22]
---

# TC-0373 — CM-22 S1+S2: `#[interrupt]` Signature Validation, `cld`, and L2 `#[naked]` Body Check

## Goal

Implement slices **S1** and **S2** of `ADR-0083` (`Accepted`, user decisions **1A + 2A**):
1. Enforce on **both** frontends that `#[interrupt]` functions take 0 parameters and return `void`, `()`, or `never`.
2. Bring the self-hosted frontend (`compiler/src/codegen_x64.mtm`) to parity with C11 by rejecting non-`asm` statements inside `#[naked]` function bodies.
3. Emit `cld` in the x64 `#[interrupt]` prologue on **both** backends after pushing the 14 GP registers and before `push rbp; mov rbp, rsp`.

## Basis

- `docs/adr/0083-naked-interrupt-and-smp-constraints.md` (`Accepted`, 2027-01-02, **1A + 2A**).
- `docs/adr/0023-os-interrupt-and-mmio-primitives.md` (`Accepted`).
- `FR-30` (x64 freestanding target and OS primitives).

## Design Plan (Five Elements)

1. **Changes & files**:
   - `src/parser.c` and `compiler/src/parser.mtm`: update existing `#[interrupt]` signature check to reject `param_count != 0` or return type not in `{void, (), never}` with verbatim diagnostic `'#[interrupt]' function must take no parameters and return void, (), or never`. (Both parsers already enforce `naked function body may only contain asm blocks`.)
   - `src/backend/x64_ir.c` and `compiler/src/codegen_x64.mtm`: emit `    cld\n` right after the 14 GP register pushes in `#[interrupt]` prologue.
   - `tests/freestanding/test.py`: assert `cld` is emitted in `freestanding/interrupt_saves_gp_regs`; add negative `compile_error` cases for `#[interrupt]` with parameter, `#[interrupt]` with non-void return (`i32`), and `#[naked]` with non-`asm` body statement (verified on both frontends).
   - `docs/low-level-design.md`: document the `ADR-0083` `#[naked]`/`#[interrupt]` contract and compiler-level SMP constraints (S3).
   - `docs/plan/compiler-maturity-plan.md`: mark `CM-22` done once verified.
   - `tracking/task-cards/TC-0373-cm22-s1-s2-interrupt-contract-and-cld.md`, `.ai/sessions/`.
2. **Technical approach**:
   - Follow the existing `#[panic_handler]` check pattern in `compiler/src/codegen_x64.mtm` and the existing `#[naked]`/`#[interrupt]` check sites in `src/ir/irgen.c`.
   - `cld` runs after `push rax..r15` (no registers clobbered, only clears `RFLAGS.DF`), and `iretq` restores the interrupted `RFLAGS` (including the caller's original `DF`).
   - Do not modify `src/ir/` data structures or non-interrupt prologues/epilogues.
3. **Compatibility & impact**:
   - Only `#[interrupt]` and `#[naked]` functions are affected.
   - Existing valid `#[interrupt]` tests (`interrupt_emits_iretq`, `interrupt_saves_gp_regs`) are 0-arg returning `void` and remain valid.
   - Because `compiler/src/codegen_x64.mtm` changes, `bootstrap` fixed point will change; final verification must run `python tools/verify.py --bootstrap`.
4. **Rejected alternatives**:
   - **Auto-emit `fxsave64`/`xsave` or `#[interrupt(error_code)]`**: rejected in `ADR-0083` Decision 1 Option A (breaks early-boot `CR4.OSFXSR == 0`, bloats frames by 512B+, and runtime-sized `xsave`).
   - **Compiler-managed `swapgs` / `#[per_cpu]` / implicit locks**: rejected in `ADR-0083` Decision 2 Option A.
5. **Verification & expected results**:
   - Red: new `freestanding` assertions/negative tests fail before compiler edits.
   - Green: `python tools/verify.py --bootstrap` exits `0` with all gates PASS, fixed point verified, `stage0` and self-hosted full suites 0 failed (including the new `freestanding` cases on both frontends).

## Allowed Files (Whitelist)

- `src/parser.c`
- `compiler/src/parser.mtm`
- `src/ir/irgen.c`
- `src/backend/x64_ir.c`
- `compiler/src/codegen_x64.mtm`
- `tests/freestanding/test.py`
- `docs/low-level-design.md`
- `docs/plan/compiler-maturity-plan.md`
- `docs/development-status.md`
- `tracking/task-cards/TC-0373-cm22-s1-s2-interrupt-contract-and-cld.md`
- `.ai/sessions/`

## Prohibitions

- Do not alter non-interrupt / non-naked codegen.
- Do not introduce dialect or register names into `src/ir/`.
- Do not weaken existing tests or bypass gates.
- Do not `git commit` or `git push` without explicit user authorization.

## Acceptance Criteria

- [x] Both frontends reject `#[interrupt]` with parameters or non-`void`/`()`/`never` return with verbatim diagnostic.
- [x] Both frontends reject `#[naked]` containing non-`asm` statements with verbatim diagnostic (already present in both parsers; locked by test).
- [x] Both x64 backends emit `cld` in `#[interrupt]` prologue before `push rbp`.
- [x] `tests/freestanding/test.py` covers `cld` + all 3 negative cases on both frontends.
- [x] `python tools/verify.py --bootstrap` exits `0` (all gates PASS, fixed point verified, stage0 & self-hosted 0 failed).
- [x] Controlled docs bumped `+0.1` once; indices and session note updated.

## Actual Changes / Verification

- `src/parser.c` (both function declaration sites) and `compiler/src/parser.mtm`: updated `#[interrupt]` signature check to enforce 0 params and return type in `{void, (), never}` with verbatim diagnostic `'#[interrupt]' function must take no parameters and return void, (), or never`. (Both parsers already enforced `naked function body may only contain asm blocks`.)
- `src/backend/x64_ir.c` and `compiler/src/codegen_x64.mtm`: emitted `cld` right after the 14 GP register pushes in `#[interrupt]` prologue.
- `tests/freestanding/test.py`: added `cld` check to `freestanding/interrupt_saves_gp_regs` and added `freestanding/interrupt_rejects_param`, `freestanding/interrupt_rejects_non_void_return`, and `freestanding/naked_rejects_non_asm_stmt`.
- `docs/low-level-design.md` (`0.87` → `0.88`) §13 documents the `ADR-0083` contract & SMP guarantees; `docs/plan/compiler-maturity-plan.md` (`0.65` → `0.66`) marks `CM-22` Done.
- Red baseline: `stage0` `freestanding` `29/32` (3 failed), self-hosted `21/24` (3 failed) — missing `cld`, param accepted, non-void returned old diagnostic.
- First `verify.py --bootstrap` had a transient parallel flake in `git` (`1/8`, standalone rerun `8/8` PASS; all other 64/65 suites and fixed point passed).
- Final `python tools/verify.py --bootstrap` → **`VERIFY OK`** (`260.47s`):
  - 10/10 gates PASS (incl. `clang_format` 2 files).
  - `bootstrap (stage1→2→3)` PASS: `28 modules`, SHA-256 `154E323E21EBB047687C1F5CF4B85FD397B8E9975102D9DA07E1E179454E50F0` (`106.56s`: stage1 `42.05s`, stage2 `33.71s`, stage3 `30.80s`).
  - `test (stage0)`: `65 suites | 1240/1240 passed | 0 failed` (`freestanding 32/32`, `git 8/8`, `compiler_pkg 44/44`).
  - `test (self-hosted)`: `65 suites | 970/970 passed | 0 failed` (`freestanding 24/24`, `git 8/8`, `compiler_pkg 44/44`).
