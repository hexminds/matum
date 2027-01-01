---
id: TC-0294
title: CM-08：将 ssa_regalloc 接入 x64 后端（--ssa-regalloc-codegen 受控开关）
level: L2
status: Done
created: 2026-12-31T09:12:00+08:00
adr: ADR-0029
---

# TC-0294 — CM-08：将 `ssa_regalloc` 接入 x64 后端

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-08**（P1-b，遵循 `ADR-0029`）：
- 新增受控开关 `--ssa-regalloc-codegen`（默认关闭，开启时对符合子集的 `SsaFunc` 走 `ssa_linear_scan_func` + `x64_ssa_map_regalloc` 物理寄存器分配发射；其余函数平滑回退至既有 `x64_ir.c` 栈槽发射）。
- 新增独立小模块 `src/backend/x64_ssa.h` / `src/backend/x64_ssa.c`（保持 `src/backend/x64_ir.c` 精简），复用 `x64_common.c` 现有的 `x64_ssa_map_regalloc`、`x64_ssa_emit_prologue_saves`、`x64_ssa_emit_epilogue_restores`。
- 覆盖核心寄存器分配子集：标量/指针参数传递、整数算术/位运算/比较/一元/类型转换、基本块与块参数并行拷贝（循环）、直接函数调用（含 Win64/SysV 对齐与跨调用 `callee-saved` 寄存器保护）及返回值发射。
- 不改变默认编译路径、不改变 `--ssa-codegen` 行为、不改动 `src/ir/` 平台无关性（I-02）、不改动 L2 自举前端。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/backend/x64_ssa.h` & `src/backend/x64_ssa.c`（新建）：`x64_ssa_try_emit_func()` 基于 `ssa_linear_scan_func` + `x64_ssa_map_regalloc` 直接发射物理寄存器/溢出槽 x86-64 汇编，支持子集外函数零副作用返回 `0` 回退。
   - `CMakeLists.txt`：登记 `src/backend/x64_ssa.c`。
   - `src/backend/x64_ir.h` & `src/backend/x64_ir.c`：新增 `x64_emit_set_ssa_regalloc_program(const SsaProgram *ssa)`；在 `x64_emit_program` 发射每个函数前，若指针非空且匹配合格 `SsaFunc`，优先调用 `x64_ssa_try_emit_func()`。
   - `src/codegen.h` & `src/codegen.c`：新增 `codegen_set_ssa_regalloc_codegen(int enabled)`；开启时优化校验 `ssa` 并注入 `x64_emit_set_ssa_regalloc_program(ssa)`（发射后置 `NULL`），同时保留 `codegen_splice_ssa_funcs` 作为未覆盖函数的回退。
   - `src/main.c`：注册 CLI 开关 `--ssa-regalloc-codegen`（及 `--help` 说明行）。
   - `tests/ir_ssa/test_ssa_regalloc_codegen.mtm` & `tests/ir_ssa/test.py`：新增端到端测试用例，验证参数、循环、跨调用值存活（触发 `callee-saved` 寄存器）与栈帧/指令数对比。
   - `docs/plan/compiler-maturity-plan.md`：收口时更新 CM-08 状态并 `+0.1` 升版。
2. **技术取向**：
   - 独立文件 `x64_ssa.c` + 零副作用预检（`x64_ssa_func_supported`），在任何汇编写入前一次性判定整个函数是否属于寄存器分配子集；
   - 使用 `r10`/`r11` 作为临时搬运寄存器（确保不与 `BackendAbi.alloc_gp_callee/caller` 冲突——先核实 ABI 寄存器池）；
   - 边上块参数并行拷贝先落入栈上临时或按拓扑/scratch 顺序避免互覆；
   - 栈帧严格按 ABI 16 字节对齐（考虑 `push rbp` + `save_gp_count` 奇偶性 + `spill_frame_bytes` + Win64 `call_shadow_space`）。
3. **兼容性与影响面**：
   - 默认路径与 `--ssa-codegen` 行为零变化（开关默认 `0`）；
   - 仅影响显式传入 `--ssa-regalloc-codegen` 的 C11 后端发射路径。
4. **被否决方案及理由**：
   - **否决直接改造 `x64_ir.c` 的 3,857 行栈槽 `Slot` 系统**：改动面大且容易污染默认栈槽路径；独立 `x64_ssa.c` 可渐进扩容并保持零回归。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_regalloc_codegen.mtm`：对比默认编译与 `--ssa-regalloc-codegen` 的退出码、stdout 一致性，并检查生成汇编中实际出现 `callee-saved` 寄存器分配与栈帧缩小。
   - `python tools/format.py --check <changed C files>` 与 `python tools/verify.py` 退出码 `0`。

## 3. 验收标准

- [x] `src/backend/x64_ssa.c` 成功调用 `ssa_linear_scan_func` 与 `x64_ssa_map_regalloc` 驱动 x86-64 代码发射。
- [x] `--ssa-regalloc-codegen` 开关在 `tests/ir_ssa/test_ssa_regalloc_codegen.mtm`（含参数传递、循环块参数、跨调用存活）上端到端运行通过且输出与默认路径一致（`"26\n55\n89\n12\n"`，`ir_ssa` `56/56`）。
- [x] 已记录栈帧大小与指令数前后实测对比（见下表）。
- [x] `python tools/format.py --check` 与 `python tools/verify.py` 退出码 `0`（60 suites | 1123/1123 passed | 0 failed，`Total time: 97.16s`）。

## 4. 实测对比（`tests/ir_ssa/test_ssa_regalloc_codegen.mtm`，Win64）

| 函数 | 默认栈槽 (`instrs` / `frame`) | `--ssa-regalloc-codegen` (`instrs` / `frame` / `callee-saved`) |
| --- | --- | --- |
| `matum_fn_bit_ops` | 71 / 64B | 47 / 16B / `[]` |
| `matum_fn_helper` | 28 / 48B | 18 / 16B / `[]` |
| `matum_fn_cross_call_calc` | 93 / 32B | 71 / 56B / `r12, r13, r14` |
| `matum_fn_sum_loop` | 67 / 48B | 80 / 24B / `r12, r13, r14` |

注：`sum_loop` 当前指令数略多来自边上并行拷贝槽位快照；后续切片可扩展浮点/直接边赋值以进一步消除多余 `mov`。
