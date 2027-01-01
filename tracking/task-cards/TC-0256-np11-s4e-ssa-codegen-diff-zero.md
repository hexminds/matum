---
card_id: TC-0256
title: NP-11 / ADR-0029 S4e：修复 SSA Lowering 操作数契约（STORE_IND/ELEM_ADDR/LEA/间接调用）与双发射守卫
level: L2
status: Done
owner: funnyddq
created: 2026-12-30T04:15:00+08:00
related_fr: [FR-04]
related_adr: [ADR-0029]
related_task: [NP-11]
---

# TC-0256 NP-11 / ADR-0029 S4e：SSA Lowering 操作数契约与双发射守卫

## 目标
修复 `--ssa-codegen` 在 `basics`/`functions`/`control_flow`/`arrays`/`strings`/`defer` 6 个基础套件差分测试中剩余的 11 条 `0xC0000005` 崩溃，使默认路径与 `--ssa-codegen` 在基础套件上达到行为一致（基线 28/39）。

## 变更级别与理由
**L2**：修改 `src/ir/ssa.c` 与 `src/ir/irgen.c` 中的 SSA lowering 契约及完整性守卫，不影响公开 CLI、语言语义、IR 方言无关性或 L2 自举前端。

## 允许改动的文件（白名单）
- `.ai/task-cards/TC-0256-np11-s4e-ssa-codegen-diff-zero.md`
- `src/ir/ssa.c`
- `src/ir/irgen.c`
- `tests/ir_ssa/test.py`
- `.ai/sessions/`（新增交接记录）
- `.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`（经 `gen_ai_index.py`）

## 设计方案（五要素）
1. **改动点与文件**：
   - `src/ir/ssa.c`：`ssa_lower_to_ir_with_meta()` 补齐 `IR_STORE_IND`（`in->dst = lhs; in->a = rhs`）与 `IR_ELEM_ADDR`（`in->c = lhs; in->a = rhs`），对齐 `src/backend/x64_ir.c` 既有字段约定。
   - `src/ir/irgen.c`：新增 `ssa_place_value()` 保留 `IRV_LOCAL`/`IRV_GLOBAL` 及 `is_array`/`is_param`/`is_string`；修复 `ssa_emit_lea()` 保留原始 place 种类；修复 3 处 `IR_ELEM_ADDR` 双发射传入真实 `in->imm` 与 `base_v` 并补 `incomplete = 1`；在 `IR_CALL` 排除 `indirect_fp.kind != IRV_NONE`；在 `IR_LOAD_IND`/`IR_STORE_IND` 缺失双发射时打 `cx->ssa_func->incomplete = 1`。
   - `tests/ir_ssa/test.py`：补充 `--ssa-codegen` 回归用例锁定修复行为。
2. **技术取向**：最小精确对齐，不引入新 IR 指令，保持平台无关性（I-02）。
3. **兼容性与影响面**：仅影响 `--ssa` / `--ssa-opt` / `--ssa-lower` / `--ssa-codegen` 路径；默认 `matumc` 代码生成路径行为零变化。
4. **被否决方案与理由**：
   - 一刀切将所有指针/数组函数标记 `incomplete = 1` 退回 base —— 掩盖真正的 lowering 字段错位 bug，且无法推进 NP-11 替换默认后端。
5. **验证方式与期望值来源**：
   - 6 套件差分测试（默认 vs `--ssa-codegen`）：期望从 28/39 大幅提升至 39/39（或明确列出任何剩余项并归因）。
   - `python tools/verify.py`（C11 门禁 + 构建 + 全量并发测试）。

## 验收
- [x] `src/ir/ssa.c` 正确降级 `IR_STORE_IND` 与 `IR_ELEM_ADDR`
- [x] `src/ir/irgen.c` 正确双发射 `IR_LEA`/`IR_ELEM_ADDR` 并为未双发射的间接调用/访存打 `incomplete = 1`
- [x] 差分测试通过率显著提升并贴实测数字（6 套件 **28/39 → 39/39** 全对齐）
- [x] `python tools/verify.py` 全绿（**926/926 PASS**，`ir_ssa` **31/31**，`VERIFY OK`）

## 实际改动 / 实测证据
- `src/ir/ssa.c`：`ssa_lower_to_ir_with_meta()` 修复 `IR_STORE_IND`（`dst = lhs, a = rhs`）与 `IR_ELEM_ADDR`（`c = lhs, a = rhs`）；新增 `ssa_collect_aliased_names()`/`ssa_name_aliased()`，在 `ssa_fold_constants_func()` 中禁止对 `IR_LEA`/`IR_ELEM_ADDR` 取址变量及全局变量做常量传播、禁止替换 `IR_LEA` 目标，并在 `ssa_dce_func()` 中保留别名/全局变量的写操作；在 `ssa_is_inlinable_leaf()` 中排除 `IR_LOAD_ARR`/`IR_STORE_ARR`/`IR_ELEM_ADDR` 避免内联丢失基址修饰位。
- `src/ir/irgen.c`：新增 `ssa_place_value()` 保留 `IRV_LOCAL`/`IRV_GLOBAL` 及 `is_array`/`is_param`/`is_string`；`ssa_emit_lea()` 改为接收 `IrOperand` 并对 `IRV_FUNC` 打 `incomplete = 1`；修复 3 处 `IR_ELEM_ADDR` 双发射传入真实 `in->imm` 与 `base_v`；修复 4 处 `IR_STRUCT_COPY` 传入 `sz` 并补守卫；在 `IR_CALL` 排除 `indirect_fp.kind != IRV_NONE`；为 `IR_LOAD_IND`/`IR_STORE_IND`/`IR_PTR_ADD`/`IR_PTR_SUB`/`IR_PTR_DIFF` 补 `incomplete = 1`；为 `lower_assign` 全局变量补 `IR_STORE` 双发射；在 `AST_BLOCK` 末尾对已终结 SSA 块跳过 `emit_defer_slice` 的 SSA 发射。
- `tests/ir_ssa/test.py`：新增 4 条 `--ssa-codegen` 端到端回归断言（`fp_return_pointer`、`pointer`、`string`、`defer_lifo`）。
- 验证：
  - 6 套件差分（默认 vs `--ssa-codegen`）：**39/39 match**（`basics` 9/9、`functions` 13/13、`control_flow` 2/2、`arrays` 10/10、`strings` 2/2、`defer` 3/3）。
  - `python tools/verify.py`：`Total: 926 | Passed: 926 | Failed: 0 | Wall: 142.4s | VERIFY OK`（`ir_ssa` 31/31）。
