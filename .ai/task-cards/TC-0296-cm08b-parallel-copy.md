---
id: TC-0296
title: CM-08b：x64_ssa.c 并行拷贝（parallel copy）调度消除与同类型 cast 直传
level: L2
status: Done
created: 2026-12-31T09:28:00+08:00
adr: ADR-0029
---

# TC-0296 — CM-08b：`x64_ssa.c` 并行拷贝调度消除与同类型 `cast` 直传

## 1. 目标与边界

闭环 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §2 **CM-08b**：
- 将 `src/backend/x64_ssa.c` 中 `emit_edge_copies()` 与 `emit_params()` 的无条件栈槽多趟快照，替换为标准 **parallel copy 调度算法**：
  1. 剔除自拷贝（同物理寄存器或同溢出槽）；
  2. 迭代发射所有目标位置不被其余未完成拷贝作为源读取的就绪拷贝（无冲突直接发射 `reg→reg` / `imm→reg` / `mem→reg` / `reg→mem`）；
  3. 若剩余拷贝全部处于环路中，仅使用单个临时槽（`edge_tmp_base + 8`）打破一个环路节点，重定向读该节点的剩余拷贝后继续调度。
- `emit_cast()` 在 `src == dst`（浮点同宽转换）时直接走 `emit_move_val_to_id()`，消除多余的 `xmm0` / `rax` 中转。
- **不在本次范围内**：修改 `src/ir/ssa.c` 寄存器分配算法本身（如跨块 coalesce）、修改默认编译路径或 `--ssa-codegen`、修改 L2 自举前端。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/backend/x64_ssa.c`：
     - 新增 `PCopy` 结构体与 `emit_parallel_copies()` 通用调度器，支持物理寄存器、溢出槽、立即数、浮点常量与 incoming 栈参数（`[rbp + off]`）；
     - 改造 `emit_edge_copies()` 与 `emit_params()` 复用 `emit_parallel_copies()`；
     - `emit_params()` 读取栈上浮点参数且 `xmm0` 仍作为未消费源活跃时，改用整数寄存器/直接 `movsd/movss reg, [rbp + off]`，绝不提前破坏 incoming `xmm0`；
     - `emit_cast()` 同宽浮点 `src == dst` 走 `emit_move_val_to_id()`。
     - `edge_slots` 在无 `max_edge_args > 1` 快照需求后固定只需 `1` 槽（`edge_tmp_base + 8` 供 `div` / 浮点 rhs / 64 位立即数 / 环路破环共用）。
   - `tests/ir_ssa/test.py`：在 `ir_ssa/test_ssa_regalloc_float` 中增加 `matum_fn_flt_neg_and_cmp` 指令数回归守卫（不得高于旧栈槽路径 `302`），并保留原端到端输出断言；补测参数互换/循环并行拷贝正确性（或复用现有差分用例）。
   - `docs/plan/compiler-maturity-plan.md`：完成后将 `CM-08b` 标为 `Done` 并 `+0.1` 升版。
2. **技术取向**：
   - 标准 parallel copy 迭代消去算法：$O(n^2)$（每条边/参数表通常 $n \le 16$），零堆分配（或小栈数组 + 必要时 `malloc`），确定性严格按索引顺序选取。
   - **单一破环槽**：始终复用 `[rbp - (edge_tmp_base + 8)]`，与 `div`、浮点运算 scratch 互不重叠（不同指令阶段），同时缩短栈帧 `frame_alloc`。
   - **Win64/SysV 参数安全**：`emit_params()` 的源为 ABI incoming 寄存器（含 `xmm0`、`rcx`/`rdx`/`r8`/`r9` 等）或 `[rbp + caller_off]`；破环临时槽采用 `[rbp - (edge_tmp_base + 8)]`，与所有 incoming/dest 位置正交；通过 `rax`（非 incoming 参数寄存器）搬运 `mem→mem` 或栈参数到槽，避免污染任何 live incoming `xmm0`。
3. **兼容性与影响面**：
   - 仅影响显式传递 `--ssa-regalloc-codegen` 的 C11 后端；默认路径与 `--ssa-codegen` 零变化。
4. **被否决方案及理由**：
   - **否决继续使用全量栈槽快照只做 self-copy 过滤**：即便剔除 `r -> r`，在参数错位或有依赖链（如 `param 0 -> xmm1, param 1 -> xmm2`）时仍会错误地写回内存再读回，产生多余栈访存。
   - **否决在 2 环 GP 交换中强行引入 `xchg` 以外的多条无条件 `mov` 特化**：单个 `tmp` 槽统一支持 GP / XMM / 溢出槽，逻辑简洁且绝对不会误伤 XMM。
5. **验证方式与期望值来源**：
   - 对比 `tests/ir_ssa/test_ssa_regalloc_float.mtm` 与 `tests/ir_ssa/test_ssa_regalloc.mtm` 优化前后各函数指令数与栈帧字节数；确认 `matum_fn_flt_neg_and_cmp` ≤ `302`（旧栈槽基线）。
   - `python tools/format.py --check src/backend/x64_ssa.c` 与 `python tools/verify.py` 退出码 `0`。

## 3. 验收标准

- [x] `emit_edge_copies()` 与 `emit_params()` 改用标准并行拷贝调度（无冲突直传，环路使用单临时槽破环）。
- [x] `matum_fn_flt_neg_and_cmp` 在 `--ssa-regalloc-codegen` 下指令数显著下降且 ≤ `302`（`568` → **`169`**，帧 `72B` → **`8B`**）。
- [x] `tests/ir_ssa/test_ssa_regalloc_float` 与 `tests/ir_ssa/test_ssa_regalloc_parcopy` 及全部 `ir_ssa` 用例通过（`58/58`）。
- [x] `python tools/format.py --check src/backend/x64_ssa.c` 与 `python tools/verify.py` 退出码 `0`（60 suites | 1125/1125 passed | 0 failed，`Total time: 100.20s`）。

## 4. 顺带修复的真实缺陷

- 修复 `src/backend/x64_ssa.c` `emit_call()` 与 `emit_params()` 在 Win64 下与 `x64_ir.c` 的混合参数传参约定不一致缺陷：`x64_ir.c` 在 Win64 与 SysV 下均使用独立的 `gp_idx` / `xmm_idx` 计数器，而 `TC-0295` 误将 Win64 实现为共享槽位索引 `i`，导致混合浮点+整数签名函数（如 `swap_flt_loop(f64, f64, i32)`）从 `x64_ir.c` 调用时 `n` 从 `rcx` 传入却被从 `r8` 读取。已对齐为独立 `gp_idx` / `xmm_idx` 计数器，并通过 `tests/ir_ssa/test_ssa_regalloc_parcopy.mtm` 端到端验证。

## 5. 实测对比（Win64）

| 函数 | 默认栈槽 (`instrs` / `frame`) | 优化前 `TC-0295` (`instrs` / `frame`) | 优化后 `TC-0296` (`instrs` / `frame`) |
| --- | --- | --- | --- |
| `matum_fn_flt_leaf` | 90 / 8B | 59 / 16B | **46 / 16B** |
| `matum_fn_flt_neg_and_cmp` | 302 / 8B | 568 / 72B | **169 / 8B** |
| `matum_fn_flt_cross_call` | 103 / 8B | 78 / 64B | **64 / 64B** |
| `matum_fn_flt_casts` | 67 / 8B | 46 / 16B | **42 / 16B** |
| `matum_fn_ext_call` | 42 / 32B | 29 / 16B | **28 / 16B** |
| `matum_fn_test_float_reg` | 28 / 8B | 22 / 16B | **17 / 16B** |
| `matum_fn_test_live_and_call` | 35 / 32B | 31 / 56B | **29 / 56B** |
| `matum_fn_test_spill_pressure` | 99 / 112B | 77 / 88B | **61 / 8B** |

注：表中 `frame` 为 `sub rsp, N` 的实测字节数。
