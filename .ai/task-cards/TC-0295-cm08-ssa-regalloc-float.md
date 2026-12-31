---
id: TC-0295
title: CM-08 补完：为 x64_ssa.c 补齐浮点运算（XMM 寄存器分配、算术/比较/转换/跨调用保存）
level: L2
status: Done
created: 2026-12-31T09:16:00+08:00
adr: ADR-0029
---

# TC-0295 — CM-08 补完：`x64_ssa.c` 浮点运算（XMM 寄存器分配）

## 1. 目标与边界

补齐 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §2 **CM-08** 验收标准中剩余的**浮点运算**项（仅在 `--ssa-regalloc-codegen` 受控开关下生效）：
- 支持 `f32` / `f64` 类型作为参数、块参数、返回值、指令操作数与 `IR_CALL` 实参/返回值；
- 支持 `IRV_FLOAT` 浮点常量加载（复用 `Backend.emit_load_float_literal`）；
- 支持 `IR_MOVE` / `IR_LOAD`（XMM ↔ XMM / 溢出槽）、`IR_BINOP` 浮点算术（`+ - * /`）与浮点比较（`== != < <= > >=`，严格保持 NaN 语义 `setnp`/`setp`/`seta`/`setae`）、`IR_UNOP` 一元负号 `-`、`IR_CAST`（`int ↔ float`、`f32 ↔ f64`）；
- 支持 Win64 / SysV 混合 GP+XMM 参数传递与 `IR_CALL` 实参暂存（Win64 同槽位索引 `i`，SysV 独立 GP/XMM 计数器）；
- 不支持浮点 `%` 或 128 位整数/结构体/字符串时保持零副作用回退至 `x64_ir.c`。
- 不修改默认编译路径、`--ssa-codegen` 行为、`src/ir/` 或 L2 自举前端。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/backend/x64_ssa.c`：
     - 新增 `type_is_supported_scalar(VarType)` 允许 `type_is_int_scalar(t) || is_float_type(t)`；
     - `ssa_op_supported` / `ssa_val_operand_supported` 放行 `IRV_FLOAT`、浮点算术 `+ - * /`、浮点比较、`IR_UNOP "-"`、浮点 `IR_CAST` 及含浮点参数的 `IR_CALL`；
     - 新增 `emit_load_xmm0` / `emit_store_from_xmm0` / `emit_move_float_to_id` / `emit_float_binop` / `emit_float_unop`，以及 `emit_cast`、`emit_call`、`emit_params`、`emit_edge_copies` 的浮点分支；
     - `x64_ssa_try_emit_func` 中 `RETURN` 分支按返回类型选择 `emit_load_xmm0` 或 `emit_load_rax`。
   - `tests/ir_ssa/test_ssa_regalloc_float.mtm` & `tests/ir_ssa/test.py`：新增浮点参数传递、算术、比较、转换、`callee-saved` XMM（Win64 `xmm6`）跨调用存活的端到端测试。
   - `docs/plan/compiler-maturity-plan.md`：CM-08 更新为完整 Done 并 `+0.1` 升版。
2. **技术取向**：
   - 利用 `xmm0`（不在 Win64/SysV `alloc_xmm_caller` 池内）作为唯一浮点 scratch 寄存器；
   - 浮点二元运算将 `rhs` 暂存到已有专用栈槽 `edge_tmp_base + 8` 后从 `xmm0` 运算，彻底避免占用可分配寄存器 `xmm1`；
   - 浮点一元负号使用 `pxor xmm0, xmm0` + `subsd/subss`（经栈槽 `edge_tmp_base + 8`）避免额外常量池条目与 `-0.0` 以外的依赖。
   - 边界说明：`x64_ssa_emit_prologue_saves` / `x64_ssa_emit_epilogue_restores` 已自动处理 `save_xmm`（Win64 `xmm6..xmm13` 的 16B `movdqa` 保存恢复）。
3. **兼容性与影响面**：
   - 仅影响显式传递 `--ssa-regalloc-codegen` 的 C11 后端；默认路径与 `--ssa-codegen` 零变化。
4. **被否决方案及理由**：
   - **否决在浮点运算中借用 `xmm1` 做 rhs 寄存器**：`xmm1` 在 Win64 与 SysV 的 `alloc_xmm_caller` 分配池中，借用会破坏活跃值。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_regalloc_float.mtm`：对比默认编译与 `--ssa-regalloc-codegen` 的退出码与 stdout 一致性，并校验 Win64 汇编中 `cross_call_float` 实际保存 `xmm6`。
   - `python tools/format.py --check src/backend/x64_ssa.c` 与 `python tools/verify.py` 退出码 `0`。

## 3. 验收标准

- [x] `src/backend/x64_ssa.c` 支持 `f32` / `f64` XMM 寄存器分配发射（含 `IRV_FLOAT`、算术、比较、一元 `-`、类型转换、参数/返回值/跨调用）。
- [x] `tests/ir_ssa/test_ssa_regalloc_float.mtm` 端到端输出与默认路径一致（`16 / 111111 / 36 / 17`，`ir_ssa` `57/57`），并已记录栈帧与指令数前后对比（见下表）。
- [x] `python tools/format.py --check src/backend/x64_ssa.c` 与 `python tools/verify.py` 退出码 `0`（60 suites | 1124/1124 passed | 0 failed，`Total time: 80.17s`）。

## 4. 顺带修复的真实缺陷

- 修复 `src/backend/x64_ssa.c` `emit_params()` 单趟写物理寄存器导致多参数互覆（例如 `param 0 -> xmm1` 覆盖 incoming `xmm1`）：改为经 `edge_tmp_base` 两趟快照传递（同时保证 `edge_slots >= fn->param_count`），彻底消除 GP/XMM 参数别名冲突。

## 5. 实测对比（`tests/ir_ssa/test_ssa_regalloc_float.mtm`，Win64）

| 函数 | 默认栈槽 (`instrs` / `frame`) | `--ssa-regalloc-codegen` (`instrs` / `frame` / `callee-saved XMM`) |
| --- | --- | --- |
| `matum_fn_flt_leaf` | 90 / 64B | 59 / 16B / `[]` |
| `matum_fn_flt_neg_and_cmp` | 302 / 96B | 568 / 72B / `[]` |
| `matum_fn_flt_cross_call` | 103 / 64B | 78 / 32B / `xmm6, xmm7` |
| `matum_fn_flt_casts` | 67 / 64B | 46 / 16B / `[]` |

注：`flt_neg_and_cmp` 的指令数偏多来自 6 个分支各带 9 个块参数的并行拷贝栈快照；后续可在并行拷贝消除优化中进一步压缩。
