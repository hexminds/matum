---
card_id: TC-0359
title: Fix BUG-168: save/restore GP registers in x64 #[interrupt] functions on both frontends
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T21:20:00+08:00
related_fr: [FR-30]
related_adr: [ADR-0023]
related_task: [BUG-168, CM-22]
---

# TC-0359 — Fix BUG-168: x64 `#[interrupt]` GP Register Save/Restore

## Goal

Restore the `ADR-0023` Decision 1 contract for x64 `#[interrupt]` functions: on both the stage0 C11 backend (`src/backend/x64_ir.c`) and the self-hosted backend (`compiler/src/codegen_x64.mtm`), preserve the interrupted context's general-purpose registers across the handler body and restore them before `iretq`.

## Basis

- `docs/adr/0023-os-interrupt-and-mmio-primitives.md` Decision 1: "`#[interrupt]` 在 x64 下的语义升级为：若函数体被直接作为无错误码硬件中断入口，后端在序言保存被修改的易失寄存器并在 `iretq` 前恢复".
- `tracking/bug-log.md` `BUG-168`: both frontends emit only `mov rsp, rbp; pop rbp; iretq` and no register saves; stage0 probe `#[interrupt] unsafe function isr(): void { g = helper(g); }` emits `push rbp ... call helper ... iretq` with no `push/pop` for `rax/rcx/rdx/r8/r9`.
- FR-30 acceptance (verbatim): "x64 freestanding target (`--target=x64-freestanding`, `--no-runtime`, `--entry <sym>`) and OS primitives (`#[naked]`, `#[interrupt]`, system-instruction inline asm, `volatile_read`/`volatile_write`, `atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`)..."

## Design Plan (Five Elements)

1. **Changes & files**:
   - `src/backend/x64_ir.c`: emit pushes of all 14 general-purpose registers (`rax`, `rbx`, `rcx`, `rdx`, `rsi`, `rdi`, `r8`–`r15`) before `push rbp; mov rbp, rsp` for interrupt functions; pop them in reverse order after `mov rsp, rbp; pop rbp` before `iretq` in `emit_function_epilogue`.
   - `compiler/src/codegen_x64.mtm`: same push/pop sequence in `emit_func` prologue/epilogue when `is_interrupt != 0`.
   - `tests/freestanding/test.py`: add `freestanding/interrupt_saves_gp_regs` asserting all 14 `push`/`pop` pairs plus `iretq` for a handler whose body calls a helper and writes a global; keep existing `interrupt_emits_iretq`.
   - `tracking/bug-log.md`: mark `BUG-168` `Fixed` with evidence after green.
   - `tracking/task-cards/TC-0359-interrupt-save-gp-regs.md`, `.ai/sessions/`, `docs/plan/compiler-maturity-plan.md` (CM-22 row notes T0 done and BUG-168 fixed; existing 0.48→0.49 bump covers this working set).
2. **Technical approach**:
   - Push all 14 GP registers (excluding `rsp`/`rbp`, which the existing frame chain preserves) immediately on entry before `push rbp`, and pop them in reverse after `mov rsp, rbp; pop rbp` and before `iretq`.
   - 14 pushes = 112 bytes (multiple of 16), so stack alignment at handler-body calls is unchanged relative to the existing `push rbp; sub rsp, aligned_frame` sequence.
   - Iterating the whole GP set (rather than only registers the backend knows are used) also protects against future codegen register choices and user inline-asm clobbers.
   - Pushing before the frame probe means the `emit_stack_alloc` page-probe's `eax` scratch use cannot lose the saved `rax`.
3. **Compatibility & impact**:
   - Only `#[interrupt]` functions change output; all other functions and default non-`-g` output stay byte-identical in shape.
   - Interrupt functions cannot be `#[naked]` (parser rejects both attributes together) and are excluded from SSA regalloc (`x64_ssa.c`), so only the two prologue/epilogue sites need edits.
   - `matumc` fixed point will change because `compiler/src/codegen_x64.mtm` changes; full `python tools/verify.py --bootstrap` must confirm a new fixed point and all tests green.
4. **Rejected alternatives**:
   - **Save only volatile caller-saved registers**: `ADR-0023` mentions `rax`–`r15`; user inline asm in a handler may clobber callee-saved registers without the compiler knowing, and future codegen may use them. Saving all 14 GP registers costs 112 bytes in interrupt prologue only.
   - **Allocate frame slots via `layout_function`/`next_slot` and emit stores after `stack_alloc`**: requires additional frame math in both frontends and the frame-probe path clobbers `rax` before the first store; push-before-rbp is simpler and self-contained.
   - **Restrict `#[interrupt]` to leaf handlers / narrow ADR-0023**: contradicts the accepted ADR contract and existing test naming; would leave call-clobber hazard unresolved.
5. **Verification & expected results**:
   - Red: new `freestanding/interrupt_saves_gp_regs` fails on current compilers because no `push`/`pop` for GP registers are emitted.
   - Green: `python tools/test.py --compiler build/release/matumc-stage0.exe -c freestanding` and `--compiler bootstrap/matumc.exe -c freestanding` pass with 29/29 (stage0) and 21/21 (self-hosted) suites; `python tools/verify.py --bootstrap --force` exits `0` with fixed point and full 63-suite runs green.

## Allowed Files (Whitelist)

- `src/backend/x64_ir.c`
- `compiler/src/codegen_x64.mtm`
- `tests/freestanding/test.py`
- `tracking/task-cards/TC-0359-interrupt-save-gp-regs.md`
- `tracking/bug-log.md`
- `docs/plan/compiler-maturity-plan.md`
- `.ai/sessions/`

## Prohibitions

- Do not modify C11 parser diagnostics or interrupt attribute syntax (not in scope).
- Do not change non-interrupt function prologue/epilogue output.
- Do not weaken or remove existing assertions; do not use `--no-verify`; do not `git commit`/`git push` without user authorization.

## Acceptance Criteria

- [x] Red stage recorded (new test fails before code change).
- [x] Both frontends emit push/pop for all 14 GP registers in `#[interrupt]` prologue/epilogue and `iretq` last.
- [x] `freestanding` suite passes on both compilers; full `verify.py --bootstrap` exits 0 with fixed point.
- [x] `BUG-168` marked `Fixed` in `tracking/bug-log.md`; `gen_ai_index.py` refreshed; gates pass.
- [x] Controlled doc bump covered by working-set bump (`0.48` → `0.49`); no double bump.

## Actual Changes / Deviations

- `src/backend/x64_ir.c`: prologue emits 14 GP pushes (`rax`, `rbx`, `rcx`, `rdx`, `rsi`, `rdi`, `r8`–`r15`) before `push rbp` for `fn->is_interrupt`; `emit_function_epilogue` emits reverse-order pops after `mov rsp, rbp; pop rbp` before `iretq`.
- `compiler/src/codegen_x64.mtm`: same push/pop sequence in `emit_func` prologue (`is_interrupt != 0`) and epilogue branch; non-interrupt paths unchanged.
- `tests/freestanding/test.py`: added `freestanding/interrupt_saves_gp_regs` (defines global counter + helper call inside `#[interrupt]` handler; regex-checks all 14 `push`/`pop` pairs plus `iretq`).
- Red: `freestanding` stage0 `28/29` (1 failed), self-hosted `20/21` (1 failed) — only the new case failed for missing GP push/pop pairs.
- Green: `python tools/verify.py --bootstrap --force` → `VERIFY OK` (`230.33s`):
  - Gates: all PASS (incl. `clang_format` 1 file).
  - `build (stage0)` PASS (`2.33s`).
  - `bootstrap (stage1→2→3)` PASS: 28 modules, `matumc-stage2.exe == matumc-stage3.exe -> matumc.exe`, SHA-256 `053589E3E8849953527627BBFB8B68AA17193333EA801D318F89E6856B14A295` (stage1 38.57s, stage2 21.10s, stage3 20.21s, total 79.88s).
  - `test (stage0)`: 63 suites, `1196/1196 passed`, 0 failed (`freestanding` 29/29).
  - `test (self-hosted)`: 63 suites, `927/927 passed`, 0 failed (`freestanding` 21/21).
- Docs/records: `tracking/bug-log.md` `BUG-168` → Fixed; `docs/plan/compiler-maturity-plan.md` (`0.49`) CM-22 row records TC-0359; `docs/development-status.md` (`0.201`, then `0.202` post-push CI note) latest baseline updated; `gen_docs_site.py` regenerated; `gen_ai_index.py` refreshed.
- Commits: `df4e300` (`fix(backend): BUG-168 ...`), `afb72ad` (`style(tools): TC-0359 align ...`), pushed to `origin/master`.
- Deviation / out-of-card user request: `tools/test.py` line formatting widened dynamically (`cat_width = max([18] + suite name lengths)`) so `contextual_literals` (19 chars) no longer overflows the 18-char column; verified `cstr`/`contextual_literals`/`x64_os` rows all 44 columns wide. This is a direct user request, not part of `BUG-168` code semantics.
