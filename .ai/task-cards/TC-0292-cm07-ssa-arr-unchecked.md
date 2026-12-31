---
id: TC-0292
title: CM-07：审计全部 19 处 incomplete = 1 并补齐定长数组 get_unchecked/set_unchecked 的 SSA 双发射
level: L2
status: Done
created: 2026-12-31T08:52:00+08:00
adr: ADR-0029
---

# TC-0292 — CM-07：审计 19 处 `incomplete = 1` 并补齐 `get_unchecked`/`set_unchecked` SSA 双发射

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-07**（P1-a 第 3 批），逐行审计全部 19 处 `incomplete = 1`：
- **5 处已双发射**（仅保留操作数 SSA 值无效或受限调用路径的防御兜底）：
  - `L3112`（`lower_call`：`self_op`/`indirect_fp`/`need_sret`/`!ssa_ok`/`sym_plain_extern`/`sym_export_name`/`call_abi != CALL_ABI_DEFAULT`）
  - `L4729`（slice `elem_ptr` `IR_PTR_ADD`）
  - `L4744`（slice `get`/`get_unchecked` `IR_LOAD_IND`）
  - `L4762`（slice `set`/`set_unchecked` `IR_STORE_IND`）
  - `L9723`（`lower_function` 非标量/数组参数）
- **1 处属不可表达边界**（保留回退）：
  - `L7200`（`AST_ASM` 原文内联汇编块）
- **2 处本卡补齐 SSA 双发射**：
  - `L4659`（定长数组 `get_unchecked` → `IR_LOAD_ARR`）
  - `L4680`（定长数组 `set_unchecked` → `IR_STORE_ARR`）
- **11 处留作后续专项切片**（涉及完整控制流/聚合/ABI 扩展，不在本卡夹带）：
  - 枚举构造与负载复制：`L2607`、`L2646`
  - `panic` 与运行时越界 `trap` 分支：`L4348`、`L4490`
  - `?` 错误传播：`L5360`、`L5433`
  - `match` 模式匹配：`L5790`、`L6073`、`L6105`
  - `sret` 函数与 `return`：`L6935`、`L9696`

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：为定长数组 `get_unchecked` 与 `set_unchecked` 补齐 `IR_LOAD_ARR` / `IR_STORE_ARR` 的 SSA 双发射（完全复用现有下标读写模板），保留标量/SSA 值无效时的 `else if` 防御兜底。
   - `tests/ir_ssa/test_ssa_arr_unchecked.mtm` & `tests/ir_ssa/test.py`：新增 `ssa_expect` 与 `--ssa-codegen` 端到端校验。
   - `docs/plan/compiler-maturity-plan.md`：收口时记录 CM-07 进展并 `+0.1` 升版。
2. **技术取向**：
   - 零新增 IR 指令，复用 `ssa_block_add_instr(..., IR_LOAD_ARR, ...)` 与 `ssa_block_add_instr_args(..., IR_STORE_ARR, ...)`。
3. **兼容性与影响面**：
   - 仅影响 C11 前端的 SSA 双发射路径；
   - 不影响默认线性 IR 代码生成、不改动 `src/backend/` 或 L2 自举前端。
4. **被否决方案及理由**：
   - **否决一次性重写 `match`/`?`/`enum`/`sret`**：这些路径跨越控制流基本块合并、隐藏局部槽位复制与 Win64/SysV `sret` 调用约定，一次性在单卡中改动风险极高且难以定位回归；应分切片按风险逐个落地。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_arr_unchecked.mtm`：断言 `--ssa` 输出包含 `store_arr`、`load_arr`、`ret`；`--ssa-codegen` 端到端运行返回 `42`（`a[0]=10, a[1]=32` → `10 + 32 = 42`）。
   - `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py`（T3 全量 C11 验证）退出码 `0`。

## 3. 验收标准

- [x] 定长数组 `get_unchecked` 与 `set_unchecked` 已补齐 SSA 双发射，不再无条件置 `incomplete = 1`。
- [x] `tests/ir_ssa/test_ssa_arr_unchecked.mtm` 通过 `ssa_expect` 与 `--ssa-codegen` E2E 校验（`ir_ssa` 54/54）。
- [x] `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 退出码 `0`（60 suites | 1121/1121 passed | 0 failed，`Total time: 182.07s`）。
