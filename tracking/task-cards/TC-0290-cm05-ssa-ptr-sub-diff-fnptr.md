---
id: TC-0290
title: CM-05：清零 irgen.c 指针/函数 lea 相关 3 处 incomplete = 1（IRV_FUNC / IR_PTR_SUB / IR_PTR_DIFF）
level: L2
status: Done
created: 2026-12-31T08:42:00+08:00
adr: ADR-0029
---

# TC-0290 — CM-05：SSA 双发射补齐 `IRV_FUNC` `lea`、`IR_PTR_SUB` 与 `IR_PTR_DIFF`

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-05**（P1-a 第 1 批），清零 `src/ir/irgen.c` 中以下 3 处 `cx->ssa_func->incomplete = 1` 回退：
- `ssa_emit_lea`（原 `L2365`）：`place.kind == IRV_FUNC` 分支
- `IR_PTR_SUB`（原 `L3422`）：`ptr - int`
- `IR_PTR_DIFF`（原 `L3446`）：`ptr - ptr`

不覆盖 `CM-06`/`CM-07` 的其余 36 处 `incomplete = 1`，不改动 `src/backend/` 或 `compiler/src/`。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：
     - `ssa_place_value` 保留 `place->kind == IRV_FUNC`（设置 `v.kind = IRV_FUNC`）；
     - `ssa_emit_lea` 移除 `place.kind == IRV_FUNC` 的回退拦截，允许发射 `IR_LEA`；
     - `IR_PTR_SUB` 与 `IR_PTR_DIFF` 参照现有 `IR_PTR_ADD` 补齐 `ssa_block_add_instr` 双发射。
   - `src/ir/ssa.c`：
     - `ssa_lower_to_ir_with_meta` 在 `si->op == IR_LEA && si->lhs.kind == IRV_FUNC` 时，从 `meta` 补全 `sym_name`、`sym_overload_index`、`sym_overloaded`、`sym_is_user`、`sym_plain_extern`、`sym_export_name`、`call_abi`（与 `IR_CALL` 一致，防止 `x64_ir.c:emit_address_of` 输出 `?`）。
   - `tests/ir_ssa/test_ssa_ptr_sub_diff_fnptr.mtm` & `tests/ir_ssa/test.py`：新增 `--ssa` 断言与 `--ssa-codegen` 端到端运行测试。
   - `docs/plan/compiler-maturity-plan.md`（收口时同步状态并 `+0.1` 升版）。
2. **技术取向**：
   - 复用现有 `IrOp`（`IR_LEA`、`IR_PTR_SUB`、`IR_PTR_DIFF`）与 `IrVarKind`（`IRV_FUNC`），零新增 IR 指令与数据结构字段。
   - 在 `ssa_lower_to_ir_with_meta` 对 `IR_LEA` 的 `IRV_FUNC` 补齐符号链接元数据，确保 `--ssa-codegen` 与原线性 IR 的 `resolve_func_link_name` 行为逐字一致。
3. **兼容性与影响面**：
   - 仅影响 C11 前端的 SSA 双发射与 lowering 路径；
   - 不影响默认线性 IR 代码生成、不改变 L2 自举前端；
   - `ssa_fold_constants_func` 已跳过 `IR_LEA` 的操作数常量替换，不会误改函数符号。
4. **被否决方案及理由**：
   - **否决在 `ssa_emit_lea` 里仅删除 `place.kind == IRV_FUNC` 而不补 `ssa.c` 元数据**：`src/backend/x64_ir.c` 的 `emit_address_of` 依赖 `in->sym_name` 等字段调用 `resolve_func_link_name`，缺失元数据会导致 `--ssa-codegen` 发出非法符号 `?`。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_ptr_sub_diff_fnptr.mtm`：断言 `--ssa` 输出包含 `ptr_sub`、`ptr_diff`、`lea` 且不包含回退缺口；`--ssa-codegen` 端到端运行返回期望值（由算术推导确定）。
   - `python tools/verify.py`（T3 全量 C11 验证）退出码 `0`。

## 3. 验收标准

- [x] `src/ir/irgen.c` 中上述 3 处无条件回退已清零（`IRV_FUNC` `lea`、`IR_PTR_SUB`、`IR_PTR_DIFF` 均已补齐 SSA 双发射；`IR_PTR_SUB`/`IR_PTR_DIFF` 参照 `IR_PTR_ADD` 保留 `else if` 操作数无效兜底，故全文 `incomplete = 1` 出现数仍为 39）。
- [x] `tests/ir_ssa/test_ssa_ptr_sub_diff_fnptr.mtm` 通过 `ssa_expect` 与 `--ssa-codegen` E2E 校验（`ir_ssa` 50/50）。
- [x] `python tools/format.py --check src/ir/irgen.c src/ir/ssa.c` 与 `python tools/verify.py` 通过（退出码 `0`，60 suites | 1117/1117 passed | 0 failed）。
