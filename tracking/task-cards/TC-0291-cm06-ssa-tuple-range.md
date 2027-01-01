---
id: TC-0291
title: CM-06：SSA 双发射补齐 AST_TUPLE 与 AST_RANGE 聚合构造，并审计 CM-06 全部 17 处 incomplete = 1
level: L2
status: Done
created: 2026-12-31T08:46:00+08:00
adr: ADR-0029
---

# TC-0291 — CM-06：SSA 双发射补齐 `AST_TUPLE` 与 `AST_RANGE`

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-06**（P1-a 第 2 批），逐行审计全部 17 处 `incomplete = 1`：
- **14 处已双发射**（仅保留操作数 SSA 值无效时的 `else if` 防御兜底）：原 `L2715`、`L3399`、`L3664`、`L3733`、`L3766`、`L4899`、`L4936`、`L6141`、`L6244`、`L6291`、`L6310`、`L6376`、`L6417`、`L6450`。
- **3 处无条件回退**：
  - `AST_TUPLE` 聚合构造（原 `L2737`）→ **本卡补齐 SSA 双发射**。
  - `AST_RANGE` 聚合构造（原 `L2790`）→ **本卡补齐 SSA 双发射**。
  - `TYPE_STR` `.len` 访问（原 `L4843`）→ **暂留兜底**：`TYPE_STR` 尚未纳入 `ssa_scalar_ok`（避免未审计 `x64_ir.c` 全量 `TYPE_STR`/`TYPE_STRING` 差异而引入回归，待单独切片处理）。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：
     - `lower_struct_base_ex` 的 `AST_TUPLE` 分支：发射 `ssa_emit_lea`、字段偏移 `IR_ADD_IMM`、嵌套结构体/带负载枚举 `IR_STRUCT_COPY`、标量 `IR_STORE_IND`，返回前将 `cx->ssa_last = ssa_base`；
     - `lower_struct_base_ex` 的 `AST_RANGE` 分支：发射 `ssa_emit_lea`、`start` 字段 `IR_STORE_IND`、`end` 字段 `IR_ADD_IMM` + `IR_STORE_IND`，返回前将 `cx->ssa_last = ssa_base`。
   - `tests/ir_ssa/test_ssa_tuple_range.mtm` & `tests/ir_ssa/test.py`：新增 `ssa_expect` 与 `--ssa-codegen` E2E 校验。
   - `docs/plan/compiler-maturity-plan.md`（收口时同步状态并 `+0.1` 升版）。
2. **技术取向**：
   - 复用 `IR_LEA`、`IR_ADD_IMM`、`IR_STORE_IND`、`IR_STRUCT_COPY`，零新增 IR 指令。
   - 与 `AST_STRUCT_LIT` 保持一致的 SSA 双发射与 `else if` 防御兜底口径。
3. **兼容性与影响面**：
   - 仅影响 C11 前端的 SSA 双发射路径；
   - 不影响默认线性 IR 代码生成、不改动 `src/backend/` 或 L2 自举前端。
4. **被否决方案及理由**：
   - **否决本卡顺手将 `TYPE_STR` 加入 `ssa_scalar_ok`**：`src/ir/` 与 `src/backend/` 中 `TYPE_STR` 与 `TYPE_STRING` 的处理存在差异，需独立审计与专项测试，不能在 CM-06 夹带。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_tuple_range.mtm`：断言 `--ssa` 输出包含 `lea`、`add_imm`、`store_ind`、`load_ind`；`--ssa-codegen` 端到端运行返回 `42`（`(10 + 20) + (5 + 7) = 42`）。
   - `python tools/verify.py`（T3 全量 C11 验证）退出码 `0`。

## 3. 验收标准

- [x] `AST_TUPLE` 与 `AST_RANGE` 已补齐 SSA 双发射，不再无条件置 `incomplete = 1`（`TYPE_STR` `.len` 暂留兜底待专项审计）。
- [x] `tests/ir_ssa/test_ssa_tuple_range.mtm` 通过 `ssa_expect` 与 `--ssa-codegen` E2E 校验（`ir_ssa` 52/52）。
- [x] `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 通过（退出码 `0`，60 suites | 1119/1119 passed | 0 failed）。
