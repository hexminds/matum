---
id: TC-0331
title: CM-07：补齐 ? 错误传播（lower_question_expr）的 SSA 双发射
level: L2
status: Done
created: 2026-12-31T21:42:00+08:00
adr: ADR-0029
---

# TC-0331 — CM-07：补齐 `?` 错误传播的 SSA 双发射

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-07**，基于已提交的 `TC-0329`（枚举构造与负载写入）与 `TC-0330`（`sret` 入口参数 `__sret` 与常规 `return`），本卡处理 `lower_question_expr` 两处 `incomplete = 1`（原 `L5443`、`L5516`）：
- 移除函数入口无条件 `cx->ssa_func->incomplete = 1`。
- 步骤 1（scrutinee 求值与拷贝至 `qres` 槽）：通过 `ssa_emit_lea` 获取 `ssa_base`，双发射 `IR_STRUCT_COPY(ssa_src_addr, ssa_base, src_def->total_size)`；仅在操作数无效时置 `incomplete = 1` 防御兜底。
- 步骤 2（判别位比较与条件分支）：双发射 `IR_LOAD_IND`（`tag`）、`IR_BINOP("==")`（`cmp`），创建 `err_blk` 与 `ok_blk`（仅保存块下标，防 `realloc`），双发射 `ssa_term_branch(cx->ssa_cur, ssa_cmp, err_id, NULL, 0, ok_id, NULL, 0)`。
- 步骤 3（`Err` 早退块）：切换 `cx->ssa_cur = &sf->blocks[err_idx]`，双发射 `IR_ADD_IMM`、`emit_enum_zero_at`、判别位 `IR_STORE_IND`、Err 负载拷贝（聚合 `IR_STRUCT_COPY` / 标量 `IR_LOAD_IND` + `IR_STORE_IND`）、`IR_STRUCT_COPY(ssa_etaddr, __sret, fn_def->total_size)`、`emit_defer_slice(cx, 0, 1)`、`ssa_term_return(cx->ssa_cur, ssa_invalid(), 0)`。
- 步骤 4（`Ok` 续接块）：切换 `cx->ssa_cur = &sf->blocks[ok_idx]`，双发射 `IR_ADD_IMM` 及（标量时）`IR_LOAD_IND`，同步 `cx->ssa_last`。
- 不改动 `lower_match_expr` (`match`)、`emit_bounds_panic`、`src/backend/` 或 L2 前端。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：为 `lower_question_expr` 补齐完整的 `?` 错误传播 SSA 双发射。
   - `tests/ir_ssa/test_ssa_question.mtm` & `tests/ir_ssa/test.py`：新增 `ir_ssa/test_ssa_question`（`ssa_expect`），校验 `br`、`struct_copy`、`load_ind`、`store_ind`、`ret`、`block`。
   - `docs/plan/compiler-maturity-plan.md`：收口时记录进展并 `+0.1` 升版。
2. **技术取向**：
   - 零新增 IR 指令，完全复用既有 `IR_STRUCT_COPY`、`IR_LOAD_IND`、`IR_STORE_IND`、`IR_ADD_IMM`、`IR_BINOP`、`ssa_term_branch`、`ssa_term_return`。
   - 仅保存基本块下标（`err_idx` / `ok_idx`），在 `emit_defer_slice` 或切换块前按 `sf->blocks[idx]` 重取指针，避免 `realloc` 悬垂指针。
3. **兼容性与影响面**：
   - 仅影响 C11 前端的 SSA 双发射路径；
   - 不影响默认线性 IR 代码生成、不改动 `src/backend/` 或 L2 自举前端。
4. **被否决方案及理由**：
   - **否决同时在本卡改造 `lower_match_expr`**：保持每卡单主题，回归范围最小。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_question.mtm`：`--ssa` 输出包含 `@inc_ok`、`__sret`、`struct_copy`、`br`、`ret`。
   - `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 退出码 `0`（若 `git` 仍触发 MSYS2 `0xC0000022` 环境错误则如实记录）。

## 3. 验收标准

- [x] `lower_question_expr` 不再无条件置 `incomplete = 1`。
- [x] `tests/ir_ssa/test_ssa_question.mtm` 通过 `ssa_expect` 校验（`ir_ssa` 68/68）。
- [x] `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 58/59 套件全通过（唯一失败 `git` 1/8 为既有本机 MSYS2 `0xC0000022` 环境错误，见 `SESSION-20261231-40`）。
