---
card_id: TC-0043
title: Separate per-module .obj compilation, .mtmi emission, and tatum/tatum-link multi-object linking
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-29]
related_adr: [ADR-0016]
related_task: [T-16]
---

# TC-0043 Separate Per-Module `.obj` Compilation, `.mtmi` Emission & Multi-Object Linking

## Goal
Upgrade multi-module package builds (`matumc --manifest <matum.toml> -o <out.exe>`) from merged-AST single-object compilation to true separate per-module compilation:
1. Each `[[module]]` emits its own `.asm` unit (library modules omit duplicate `matum_start` / CRT-free runtime definitions and export `PUBLIC` symbols; importing modules emit `EXTERN` declarations for cross-module calls).
2. Assemble all module `.asm` files into separate `.obj` files (`tatum` when `MATUM_TOOLCHAIN=tatum`, or `ml64` otherwise) and link them into `<out.exe>` (`tatum-link` or `link.exe`).
3. Emit a deterministic `<module>.mtmi` interface file for each `[[module]]` containing `package`/`public` symbol signatures and struct/enum metadata.

## Basis (Verbatim References)
- FR-29 Acceptance Criteria (`documents/03-requirements.md`):
  > 「每个落地切片另开 ADR/任务卡，验收须含：Package 身份隔离同名 Namespace 的正例、循环依赖 `compile_error` 断言、可见性三层用例、固定点复验；源码语法沿用 `.mtm` + `function`/`let`」
- Next-Gen Architecture Blueprint (`documents/design/next-gen-architecture.md` v0.4 §2 & §3.4):
  > `Separate Compilation Units producing .o / .obj + External/Custom Linkers (lld, ld, link, tatum-link)` & `<module>.mtmi Interface File`.

## Change Level & Justification
- **Level**: `L2` — Extends `platform`, `codegen`, `backend`, `module`, and `main` to emit multiple `.asm`/`.obj`/`.mtmi` units and link multiple objects.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `src/platform/platform.h`, `src/platform/windows/win_masm.c`
- [x] `src/backend/x64_ir.c`, `src/backend/backend_masm.c`
- [x] `src/module.h`, `src/module.c`, `src/main.c`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0043-separate-module-obj-and-mtmi.md`
- `src/platform/platform.h`, `src/platform/windows/win_masm.h`, `src/platform/windows/win_masm.c`, `src/platform/windows/platform_win.c`, `src/platform/linux/platform_linux.c`
- `src/ir/ir.h`, `src/ir/irgen.c`
- `src/codegen.h`, `src/codegen.c`
- `src/backend/backend.h`, `src/backend/backend_masm.c`, `src/backend/backend_gas.c`, `src/backend/x64_ir.h`, `src/backend/x64_ir.c`
- `src/module.h`, `src/module.c`, `src/main.c`
- `tests/multimod/`
- `documents/plan/roadmap.md`, `documents/plan/status.md`

## Explicitly Forbidden
- No target dialects or register names in `src/ir/`.
- Do NOT break single-file compilation, `modules/` (20/20), `manifest/` (15/15), or `bootstrap` fixed point.

## Test Plan (TDD: Red before Green)
- Extend `tests/multimod/test.ps1`:
  - `multimod/mtmi_emit`: assert `<module>.mtmi` files (`core_mod.mtmi`, `app.mtmi`) are generated deterministically alongside `-o <out.exe>` and list exported `public`/`package` symbols while omitting `private` symbols.
  - `multimod/tatum_separate_link`: when `tatum.exe` and `tatum-link.exe` are available (sibling `../tatum`), compile and link `tests/multimod/pkg_ok/matum.toml` under `MATUM_TOOLCHAIN=tatum`, verifying per-module `.asm` files and execution output `42`.
- Red phase command: `.\test.ps1 -Category multimod -NoReport` (new tests FAIL before implementation).

## Acceptance Checklist
- [x] Red phase recorded (`.\test.ps1 -Category multimod -NoReport` 6/7 PASS, `multimod/mtmi_emit` FAIL before implementation)
- [x] Green phase recorded (`.\test.ps1 -Category multimod -NoReport` 7/7 PASS)
- [x] `.\verify.ps1` passes
- [x] Notification sound: `done`

## Actual Changes / Deviations
- Modified: `src/platform/platform.h`, `src/platform/windows/win_masm.h`, `src/platform/windows/win_masm.c`, `src/platform/windows/platform_win.c`, `src/platform/linux/platform_linux.c`, `src/ir/ir.h`, `src/ir/irgen.c`, `src/codegen.h`, `src/codegen.c`, `src/backend/backend.h`, `src/backend/backend_masm.c`, `src/backend/x64_ir.h`, `src/backend/x64_ir.c`, `src/module.h`, `src/module.c`, `src/main.c`.
- Extended: `tests/multimod/test.ps1` with `multimod/mtmi_emit` and `multimod/tatum_separate_link`.
- Synced `documents/plan/roadmap.md` (`0.31 -> 0.32`) and `documents/plan/status.md` (`0.61 -> 0.62`).
