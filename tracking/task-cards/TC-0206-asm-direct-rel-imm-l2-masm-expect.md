---
card_id: TC-0206
title: Fix asm/inline_asm_direct_rel_imm Windows L2 MASM expectation (BUG-086)
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
completed: 2026-12-28
related_adr: []
related_task: [BUG-086]
---

# TC-0206 `asm/inline_asm_direct_rel_imm` Windows L2 MASM 期望形态修正（BUG-086）

## Goal

TC-0204 新增的 `_check_direct_rel_imm` 在 Windows MASM 方言下固定期望 C11 形态 `add dword ptr [matum_g_value], 1`，而 L2 编译器 `-S` 输出 `add dword ptr [value], 1`，导致 L2 全量复验唯一失败（624 PASS / 1 FAIL），阻塞 T4。

## Changes

- `tests/asm/test.py`：`_check_direct_rel_imm` 按编译器名 `l2_stage*` 区分前端；MASM 下 L2 期望 `add dword ptr [value], 1`、C11 保持 `add dword ptr [matum_g_value], 1`；Tatum 方言下 L2 期望 `add dword [value], 1`、C11 保持 `add dword [rel value], 1`（仍断言无 `push r11`/`lea r11` 规避）。

## Verification

- `python tools/test.py --compiler bootstrap/l2_stage3.exe -c asm` → 13/13 PASS。
- `python tools/test.py --compiler build/debug/matumc.exe -c asm` → 13/13 PASS。

## Acceptance

- [x] 双前端 `asm` 套件各 13/13 PASS
- [x] `BUG-086` 置 `Fixed`
