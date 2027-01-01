---
card_id: TC-0246
title: NP-11 / ADR-0029 S3b：x86-64 ABI 感知的 SSA 物理寄存器映射层与溢出槽布局
level: L3
status: Done
created: 2026-12-30T01:46:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0246 — NP-11 / ADR-0029 S3b：x86-64 ABI 感知的 SSA 物理寄存器映射层与溢出槽布局

## 1. 目标与背景

承接 `TC-0245`（NP-11 S3a：平台无关活跃区间计算与线性扫描分配器，输出抽象槽位 `rN` / `frN` / `spillN`），本卡推进 **NP-11 S3b**：在 `src/backend/` 中建立 Win64 / SysV ABI 感知的物理寄存器映射与栈溢出槽布局层，严格保持 `src/ir/` 零方言泄漏（`I-02`），并通过 `--ssa-x64-regalloc` 观察器验证。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/backend/backend.h` / `src/backend/backend.c`：在 `BackendAbi` 中补充 `alloc_gp_callee` / `alloc_gp_caller` / `alloc_xmm_callee` / `alloc_xmm_caller` 池及其计数（Win64 与 SysV 各自按 ABI 定义）。
   - `src/backend/x64_common.h` / `src/backend/x64_common.c`：新增 `X64SsaRegBinding`、`X64SsaRegAllocMap` 与 `x64_ssa_map_regalloc()`、`x64_ssa_free_regalloc_map()`、`x64_ssa_print_regalloc_map()`。
   - `src/codegen.h` / `src/codegen.c`：新增 `codegen_set_ssa_x64_regalloc_dump(int enabled)`，在 `codegen_dump_ssa()` 中按目标 ABI（`CODEGEN_GAS` / `CODEGEN_DARWIN` 且非 `g_win64_tatum` 为 SysV，其余为 Win64）运行 `x64_ssa_print_regalloc_map()`。
   - `src/main.c`：新增 `--ssa-x64-regalloc` 调试观察器开关。
   - `tests/ir_ssa/test_ssa_x64_regalloc.mtm` + `tests/ir_ssa/test.py`：新增 S3b 回归用例。
   - `.ai/task-cards/TC-0246-*.md`、`.ai/sessions/`、`.ai/STATUS.md`。

2. **技术取向**
   - **严格 `I-02` 分层**：`src/ir/ssa.{h,c}` 零改动，物理寄存器名与 `[rbp - off]` 仅存在于 `src/backend/`。
   - **ABI 感知映射**：
     - `crosses_call == 1` 的活跃区间强制映射至 callee-saved 寄存器池；若目标 ABI 的 callee-saved 池不足（如 SysV 下没有 callee-saved XMM），确定性降级为栈溢出槽 `[rbp - off]` 并标记 `demoted_spill = 1`。
     - `crosses_call == 0` 的活跃区间优先映射至 caller-saved 池（零序言保存/恢复开销），不足时回退至 callee-saved 池，再不足则溢出。
     - S3a 已溢出的区间（`reg < 0`）直接映射至 `[rbp - off]`。
   - **确定性栈帧与保存列表**：溢出槽按 8 字节步长从 `[rbp - 8]` 递增，`spill_frame_bytes` 按 16 字节向上对齐；有序记录所有被占用的 callee-saved GP / XMM 寄存器供后续 S3c 序言/尾声发射复用。

3. **兼容性与影响面**
   - 默认编译路径、`--ssa`、`--ssa-opt`、`--ssa-regalloc` 输出零变化；
   - 不改 `src/ir/`，不改 `compiler/src/`（固定点不受影响）。

4. **被否决方案及理由**
   - **否决**：在本卡直接切换 `x64_ir.c` 全部 60+ `IrOp` 为寄存器分配发射。
     - **理由**：需同时联动序言/尾声、参数落位与调用现场保存，改动面过大；先落地独立可测的 ABI 映射层（S3b），再在 S3c 接入发射并做栈帧/指令数基准对比。
   - **否决**：在 `src/ir/ssa.c` 直接引用 x86-64 寄存器名。
     - **理由**：违反不变量 `I-02`。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release && python tools/test.py -c ir_ssa` → `19/19 PASS`；
   - `--ssa-x64-regalloc` 输出含 `=== SSA REGALLOC (x64`、物理寄存器名、`callee-saved`、`[rbp -` 与 16 字节对齐的 `spill_frame=`；
   - `python tools/gen_ai_index.py && python tools/verify.py --gates-only` → `VERIFY OK（gates-only）`。

## 3. 验收标准

- [x] `BackendAbi` 完整描述 Win64 / SysV 易失与非易失 GP/XMM 分配池；
- [x] `x64_ssa_map_regalloc()` 正确区分 `crosses_call` 与非 `crosses_call`，并在 callee-saved 耗尽时确定性降级到 `[rbp - N]`；
- [x] `spill_frame_bytes` 按 16 字节对齐，callee-saved 保存名单确定无重复；
- [x] `src/ir/ssa.{h,c}` 零改动、零目标寄存器名（`I-02`）；
- [x] `--ssa-x64-regalloc` CLI 可用，且 `tests/ir_ssa` 19/19 PASS。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案。
- 2026-12-30：实现 `BackendAbi` 寄存器池、`x64_ssa_map_regalloc()` / `x64_ssa_print_regalloc_map()` 并接入 `--ssa-x64-regalloc`；`build release` 通过（修改文件零警告），`tests/ir_ssa` 19/19 PASS（`5.0s`）。
