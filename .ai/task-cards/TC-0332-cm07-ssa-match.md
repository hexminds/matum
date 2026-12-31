---
id: TC-0332
title: CM-07 收官：补齐枚举 match 表达式（lower_match_expr）的 SSA 双发射
level: L2
status: Done
created: 2026-12-31T21:45:00+08:00
adr: ADR-0029
---

# TC-0332 — CM-07 收官：补齐枚举 `match` 表达式的 SSA 双发射

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-07**，本卡处理最后 3 处 `match` 相关 `incomplete = 1`（原 `lower_match_expr` 入口、聚合负载绑定拷贝、聚合结果臂拷贝）：
- 入口处：移除无条件 `cx->ssa_func->incomplete = 1`；对 `type_is_tuple(scrut_t)` 分支（`lower_tuple_match_expr`）保留 `incomplete = 1`。
- 枚举 `match` 链式分派：
  - 读取判别位 `IR_LOAD_IND(ssa_base)` → `ssa_tag`；
  - 预建 `join_blk`（仅保存块下标，防 `realloc`）；标量结果时在 `join_blk` 上注册结果块参数 `ssa_res_param`；聚合结果时在入口块 `ssa_emit_lea(rplace)` → `ssa_raddr`；
  - 对每个非通配分支：双发射 `IR_BINOP("==")` + `ssa_term_branch(cur, ssa_cmp, arm_id, next_id)`；在 `arm_blk` 内对标量/聚合负载绑定双发射 `IR_ADD_IMM` + `IR_LOAD_IND` / `IR_STRUCT_COPY` 并写入 `ssa_env_set(cx, hname, ...)`（嵌套元组模式 `AST_TUPLE_LIT` 保留防御性 `incomplete = 1`）；
  - 每个分支尾：标量结果带值 `ssa_term_jump(join_id, &ssa_arm_val, 1)`，聚合结果双发射 `IR_STRUCT_COPY(ssa_arm_src, ssa_raddr, sz)` 后 `ssa_term_jump(join_id, NULL, 0)`；
  - 收束于 `join_blk` 并同步 `cx->ssa_last = is_agg_result ? ssa_raddr : ssa_res_param`。
- 收口后将 **`CM-07` 标为 `Done`**（仅余 1 处 `emit_bounds_panic` 防御兜底与 1 处 `AST_ASM` 不可表达边界）。
- 不改动 `src/backend/` 或 L2 前端。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：`lower_match_expr` 补齐枚举 `match` 的 SSA 双发射。
   - `tests/ir_ssa/test_ssa_match.mtm` & `tests/ir_ssa/test.py`：新增 `ir_ssa/test_ssa_match`（`ssa_expect`），校验 `load_ind`、`br`、`jump`、`ret` 与块参数合并。
   - `docs/plan/compiler-maturity-plan.md`：将 `CM-07` 标为 `Done` 并 `+0.1` 升版。
2. **技术取向**：
   - 零新增 IR 指令，复用既有 `IR_LOAD_IND`、`IR_BINOP`、`IR_ADD_IMM`、`IR_STRUCT_COPY`、`ssa_term_branch`、`ssa_term_jump` 与块参数 `ssa_block_add_param`。
   - 仅保存基本块下标（`join_idx` / `arm_idx` / `next_idx`），防止 `ssa_func_add_block` 触发 `realloc` 造成悬垂指针。
3. **兼容性与影响面**：
   - 仅影响 C11 前端的 SSA 双发射路径；
   - 不影响默认线性 IR 代码生成、不改动 `src/backend/` 或 L2 自举前端。
4. **被否决方案及理由**：
   - **否决同步改造 `lower_tuple_match_expr`**：元组匹配不属于原始 19 处 `CM-07` 清单，保留其 `incomplete = 1` 可控且不扩大范围。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_match.mtm`：`--ssa` 输出包含 `@eval`、`load_ind`、`br`、`jump`、`ret`。
   - `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py`（含 `ir_ssa` 全通过）完成验证。

## 3. 验收标准

- [x] `lower_match_expr` 枚举匹配不再无条件置 `incomplete = 1`；同时修复 `lower_ident` 中 `ssa_env_get(cx, name)` 未走 `v->name` 的隐蔽问题。
- [x] `tests/ir_ssa/test_ssa_match.mtm` 通过 `ssa_expect` 校验（`ir_ssa` 69/69）。
- [x] `CM-07` 标为 `Done`，`docs/plan/compiler-maturity-plan.md` 已升版至 `0.25`。
