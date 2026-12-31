---
id: TC-0329
title: CM-07：补齐枚举构造与负载写入的 SSA 双发射（emit_enum_zero_at / emit_enum_payload_writes_at / emit_enum_variant_construct）
level: L2
status: Done
created: 2026-12-31T21:33:00+08:00
adr: ADR-0029
---

# TC-0329 — CM-07：补齐枚举构造与负载写入的 SSA 双发射

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-07**，本卡处理枚举构造与负载写入两处 `incomplete = 1`（`L2607`、`L2646`），顺带为 `emit_enum_zero_at` / `emit_enum_zero` / `emit_enum_payload_writes_at` / `emit_enum_payload_writes` 补齐显式 `SsaValue` 传递与双发射：
- `emit_enum_zero_at`：双发射 `IR_ZERO_MEM` 至 SSA（带 `def->total_size` 尺寸）。
- `emit_enum_zero`：复用 `ssa_emit_lea` 获取 `ssa_addr` 后传入 `emit_enum_zero_at`。
- `emit_enum_payload_writes_at`：对 `off > 0` 双发射 `IR_ADD_IMM`；对聚合负载双发射 `IR_STRUCT_COPY`（仅在 `ssa_src` 或 `ssa_dst` 无效时置 `incomplete = 1` 防御兜底）；对标量负载双发射 `IR_STORE_IND`（仅在 `ssa_dst` 或 `ssa_val` 无效时置 `incomplete = 1` 防御兜底）。
- `emit_enum_payload_writes`：复用 `ssa_emit_lea` 获取 `ssa_base` 后传入 `emit_enum_payload_writes_at`。
- `emit_enum_variant_construct`：移除无条件 `cx->ssa_func->incomplete = 1`；双发射 `ssa_emit_lea`、`emit_enum_zero_at`、判别位 `IR_STORE_IND` 与 `emit_enum_payload_writes_at`，返回前同步 `cx->ssa_last = ssa_addr`。
- 不改动 `lower_question_expr` (`?`)、`lower_match_expr` (`match`)、`sret`、`emit_bounds_panic` 或 L2 前端。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：为 `emit_enum_zero_at`、`emit_enum_zero`、`emit_enum_payload_writes_at`、`emit_enum_payload_writes`、`emit_enum_variant_construct` 补齐 SSA 双发射，并更新调用点 `L5528` 传入 `ssa_invalid()`（`lower_question_expr` 自身仍保留 `incomplete = 1`）。
   - `tests/ir_ssa/test_ssa_enum_construct.mtm` & `tests/ir_ssa/test.py`：新增 `ir_ssa/test_ssa_enum_construct`（`ssa_expect`）校验枚举构造的 `lea`、`zero_mem`、`store_ind`、`add_imm`、`struct_copy` 双发射输出。
   - `docs/plan/compiler-maturity-plan.md`：收口时记录进展并 `+0.1` 升版。
2. **技术取向**：
   - 零新增 IR 指令或运行时 helper，完全复用既有 `IR_ZERO_MEM`、`IR_ADD_IMM`、`IR_STRUCT_COPY`、`IR_STORE_IND` 与 `ssa_emit_lea`。
   - 对 `emit_enum_zero_at` / `emit_enum_payload_writes_at` 采用显式 `SsaValue ssa_addr` 参数，避免依赖易被中间表达式覆盖的 `cx->ssa_last`。
3. **兼容性与影响面**：
   - 仅影响 C11 前端的 SSA 双发射路径；
   - 不影响默认线性 IR 代码生成、不改动 `src/backend/` 或 L2 自举前端。
4. **被否决方案及理由**：
   - **否决同时在本卡处理 `match` / `?` / `sret`**：这些路径涉及控制流块合并与 Win64/SysV `sret` 调用约定，单卡合并改动过大且难以定位回归；保持小步快跑、每卡单主题。
   - **否决让 `emit_enum_payload_writes_at` 隐式读取 `cx->ssa_last`**：`emit_enum_zero_at` 或前面表达式可能修改 `cx->ssa_last`，显式传参更安全、更易审计。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_enum_construct.mtm`：`--ssa` 输出包含 `@main`、`zero_mem`、`add_imm`、`struct_copy`、`store_ind`、`ret`。
   - `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py`（T3 全量 C11 验证）退出码 `0`。

## 3. 验收标准

- [x] `emit_enum_payload_writes_at` 与 `emit_enum_variant_construct` 不再无条件置 `incomplete = 1`。
- [x] `tests/ir_ssa/test_ssa_enum_construct.mtm` 通过 `ssa_expect` 校验（`ir_ssa` 66/66）。
- [x] `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 退出码 `0`（59 suites | 1087/1087 passed | 0 failed，`Total time: 41.57s`）。
