---
card_id: TC-0245
title: NP-11 / ADR-0029 S3a：平台无关 SSA 活跃区间计算与线性扫描寄存器分配底座
level: L3
status: Done
created: 2026-12-30T01:42:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0245 — NP-11 / ADR-0029 S3a：平台无关 SSA 活跃区间计算与线性扫描寄存器分配底座

## 1. 目标与背景

承接 `TC-0241`（S1 校验器与基础 Lowering）、`TC-0242`（S1b `SsaValue` 元数据）、`TC-0243`（S2 常量折叠/DCE/死块参数清理）与 `TC-0244`（S2b 叶子小函数内联），启动 **NP-11 S3**（线性扫描寄存器分配）。

本卡为 S3a 切片：在 `src/ir/ssa.{h,c}` 实现**平台无关（`I-02`）**的活跃区间计算与 Poletto & Sarkar 线性扫描寄存器分配器，输出抽象寄存器槽（`r0..r{k-1}` / `fr0..fr{k-1}`）与溢出槽（`spill0..`）分配方案，并通过 `--ssa-regalloc` 调试观察器直接验证。不在本卡引入任何目标寄存器名或改动默认后端发射路径。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ssa.h` / `src/ir/ssa.c`：
     - 新增 `SsaLiveInterval`、`SsaRegAllocPlan`；
     - 新增 `ssa_linear_scan_func()`、`ssa_free_regalloc_plan()`、`ssa_print_regalloc_program()`。
   - `src/codegen.h` / `src/codegen.c`：新增 `codegen_set_ssa_regalloc_dump(int enabled)`，在 `codegen_dump_ssa()` 中执行校验 → `ssa_optimize_program()` → 复验 → `ssa_print_regalloc_program(ssa, 8, 8)`。
   - `src/main.c`：新增 `--ssa-regalloc` 调试开关解析（与 `--ssa` / `--ssa-opt` 并列）。
   - `tests/ir_ssa/test_ssa_regalloc.mtm` + `tests/ir_ssa/test.py`：新增 S3a 回归用例。
   - `.ai/task-cards/TC-0245-*.md`、`.ai/sessions/`、`.ai/STATUS.md`。

2. **技术取向**
   - **活跃区间构建**：按基本块顺序线性编号；忽略 `IRV_IMM` / `IRV_STR` / `IRV_FLOAT` 字面量；对循环回边（`target_idx <= src_idx`）将目标块入口活跃值扩展至回边块尾；标记跨越 `IR_CALL` 的区间（`crosses_call = 1`）。
   - **确定性线性扫描**：按 `(start, value_id)` 全序排序；GP 与 FP 独立分配；回收 `end < cur.start` 的槽位；优先选最小空闲槽位；满槽时溢出 `end` 最大者（`active` 末位或 `cur`）；溢出槽按 `(is_float)` 单调编号。
   - **架构合规**：`src/ir/ssa.{h,c}` 零目标寄存器名、零汇编助记符、零平台 `#ifdef`（`I-02`）；输出逐字节确定（`NFR-01`）。

3. **兼容性与影响面**
   - 默认编译路径、`--ssa` 与 `--ssa-opt` 输出零变化；
   - 不改 `compiler/src/`，固定点不受影响。

4. **被否决方案及理由**
   - **否决**：在本卡直接将 `x64_ir.c` 切换为读取 SSA 线性扫描分配结果并硬编码 `r12`–`r15` / `xmm6`–`xmm15`。
     - **理由**：需同时联动 Win64 / SysV ABI、callee-saved 保存/恢复与栈帧布局，属后续 S3b 后端接入卡；先将平台无关分配器独立验证可降低风险并守住 `I-02`。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release && python tools/test.py -c ir_ssa` → `18/18 PASS`；
   - `--ssa-regalloc` 输出包含抽象寄存器分配（`-> r0`）、浮点槽（`-> fr0`）、高压力溢出（`-> spill`）与 `crosses_call`；
   - `python tools/gen_ai_index.py && python tools/verify.py --gates-only` → `VERIFY OK（gates-only）`。

## 3. 验收标准

- [x] `ssa_linear_scan_func()` 正确构建活跃区间（含循环回边扩展与 `crosses_call` 标记）并完成确定性线性扫描分配；
- [x] GP 与 FP 独立预算分配，高压力下确定性触发 `spill`；
- [x] `src/ir/ssa.{h,c}` 零目标寄存器名/汇编方言（`I-02`）；
- [x] `--ssa-regalloc` CLI 观察器可用且不破坏 `--ssa` / `--ssa-opt`；
- [x] `tests/ir_ssa` 18/18 PASS。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案。
- 2026-12-30：实现 `ssa_linear_scan_func()` / `ssa_print_regalloc_program()` 并接入 `--ssa-regalloc`，`tests/ir_ssa` 18/18 PASS（`4.6s`）。
