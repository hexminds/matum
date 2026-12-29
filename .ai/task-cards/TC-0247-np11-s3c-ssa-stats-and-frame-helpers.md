---
card_id: TC-0247
title: NP-11 / ADR-0029 S3c：SSA 优化/寄存器分配前后指令数与栈帧对比（--ssa-stats）及序言/尾声保存助手
level: L3
status: Done
created: 2026-12-30T01:58:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0247 — NP-11 / ADR-0029 S3c：SSA 优化/寄存器分配前后指令数与栈帧对比（--ssa-stats）及序言/尾声保存助手

## 1. 目标与背景

承接 `TC-0245`（S3a 平台无关线性扫描分配器）与 `TC-0246`（S3b x86-64 ABI 物理寄存器映射层），推进 **NP-11 S3c**：
- 在 `src/backend/x64_common.{h,c}` 提供：
  - `x64_ssa_emit_prologue_saves()` / `x64_ssa_emit_epilogue_restores()`：依据 `X64SsaRegAllocMap` 确定性生成 callee-saved GP/XMM 保存与恢复汇编序列，供后续将发射路径切向寄存器分配直接复用；
  - `x64_ssa_print_stats()`：在 `ssa_optimize_program()` 前后对每个函数对比基本块数、指令数、GP/FP 溢出数、`spill_frame` 字节数（16 字节对齐）、`save` 寄存器数，并汇总 `TOTAL`。
- 在 `src/codegen.{h,c}` 与 `src/main.c` 接入 **`--ssa-stats`** 调试观察器开关，实测输出优化与寄存器分配前后的指令数与栈帧变化。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/backend/x64_common.h` / `src/backend/x64_common.c`：
     - 新增 `X64SsaFuncStat` 结构体与 `x64_ssa_collect_func_stat()`、`x64_ssa_print_stats_header()`、`x64_ssa_print_stats_diff()`；
     - 新增 `x64_ssa_emit_prologue_saves(CodeBuf *cb, const X64SsaRegAllocMap *map)` 与 `x64_ssa_emit_epilogue_restores(CodeBuf *cb, const X64SsaRegAllocMap *map)`。
   - `src/codegen.h` / `src/codegen.c`：新增 `codegen_set_ssa_stats_dump(int enabled)`；在 `codegen_dump_ssa()` 中，优化前收集 `before` 统计数组，执行 `ssa_optimize_program()` 并复验后收集 `after` 统计并调用 `x64_ssa_print_stats_diff()`。
   - `src/main.c`：新增 `--ssa-stats` 调试开关。
   - `tests/ir_ssa/test_ssa_stats.mtm` + `tests/ir_ssa/test.py`：新增 S3c 回归用例，断言 `=== SSA STATS (x64`、`blocks`、`instrs`、`spill_frame` 与 `TOTAL`。
   - `.ai/task-cards/TC-0247-*.md`、`.ai/sessions/SESSION-20261230-07.md`、`.ai/STATUS.md`。

2. **技术取向**
   - **严格 `I-02` 分层**：`src/ir/` 零改动、零目标寄存器名；统计与序言/尾声助手全部位于 `src/backend/`。
   - **实测对比（零估算）**：优化前先在原始 SSA 上跑一次 `ssa_linear_scan_func()` + `x64_ssa_map_regalloc()`，优化后再跑一次，按函数名精确配对（内联/死函数消失的记 `after=0`），输出 `before -> after (delta)` 与 `TOTAL` 汇总。
   - **序言/尾声对称性**：GP 使用 `push` / 逆序 `pop`；XMM 使用 `sub rsp, N` + `movdqu [rsp + off], xmmK` 与逆序 `movdqu xmmK, [rsp + off]` + `add rsp, N`（`N` 按 16 字节对齐）。

3. **兼容性与影响面**
   - 默认编译路径、`--ssa`、`--ssa-opt`、`--ssa-regalloc`、`--ssa-x64-regalloc` 输出零变化；
   - 不改 `src/ir/`，不改 `compiler/src/`（固定点不受影响）。

4. **被否决方案及理由**
   - **否决**：直接修改 `x64_ir.c` 中 3,738 行的全部 `IrOp` 发射逻辑以消费 `X64SsaRegAllocMap`。
     - **理由**：`x64_ir.c` 当前基于栈槽 TAC，`ssa_lower_to_ir()` 尚不携带 `globals`/`strings`/`floats`/`externs` 元数据；一次性全量切换风险过高。先落地 `--ssa-stats` 实测基线与对称的序言/尾声保存助手，再单独开卡推进 `x64_ir.c` 热路径接线。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release && python tools/test.py -c ir_ssa` → `20/20 PASS`；
   - `--ssa-stats` 实测报告真实 `before -> after` 的 `blocks` / `instrs` / `spill_frame` / `save` 与 `TOTAL`；
   - `python tools/gen_ai_index.py && python tools/verify.py --gates-only` → `VERIFY OK（gates-only）`。

## 3. 验收标准

- [x] `x64_ssa_collect_func_stat()` / `x64_ssa_print_stats_diff()` 确定性输出优化前后块数、指令数、GP/FP 溢出数、对齐栈帧字节数与 `save` 寄存器数；
- [x] `x64_ssa_emit_prologue_saves()` / `x64_ssa_emit_epilogue_restores()` 对称生成 GP `push/pop` 与 XMM `movdqu` 序列；
- [x] `--ssa-stats` CLI 可用，且 `src/ir/` 与 `compiler/src/` 零改动；
- [x] `tests/ir_ssa` 20/20 PASS。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案。
- 2026-12-30：实现 `x64_ssa_emit_prologue_saves()` / `x64_ssa_emit_epilogue_restores()` / `x64_ssa_collect_stats()` / `x64_ssa_print_stats_diff()` 并接入 `--ssa-stats`；`tests/ir_ssa` 20/20 PASS（`5.3s`）。实测 `test_ssa_stats.mtm`（含预置模块共 98 函数）：`blocks 1370->1333 (-37)`、`instrs 3718->2553 (-1165)`、`spills 834->447 (-387)`、`spill_frame 6736->3632 (-3104 B)`、`save 265->208 (-57)`。
