---
card_id: TC-0063
title: Implement L2 asm { ... }, #[naked], and #[interrupt] in compiler/ (B2a)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0013]
related_task: [T-17]
---

# TC-0063 L2 内联汇编 `asm {}` 与 `#[naked]` / `#[interrupt]`（B2a）

## Goal
在 `compiler/src/` 中落地内联汇编 `asm { ... }`（按 `tatum` 语法子集校验与 x64 渲染）以及 `#[naked]` / `#[interrupt]` 函数属性，使 `l2_stage3.exe` 通过 `tests/asm/` 12/12 与 `functions/naked_x64`。

## Change Level & Justification
- **Level**: `L2` — 修改 `compiler/src/` 多模块源码与 `documents/plan/status.md`。

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0063-l2-asm-naked-interrupt.md`
- `compiler/src/`
- `documents/plan/status.md`

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category asm -NoReport` 12/12 通过。
- [x] `functions/naked_x64`、`err_naked_non_asm`、`err_interrupt_non_void` 通过。
- [x] `.\verify.ps1` 除环境限制外全绿（29/30 套件 307/314 通过；`git` 7/8 因宿主机 MSYS2 `sh.exe` `NtCreateDirectoryObject` `0xC0000022` 受阻）。
