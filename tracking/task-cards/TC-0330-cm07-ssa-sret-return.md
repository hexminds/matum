---
id: TC-0330
title: CM-07：补齐 sret 函数入口参数与 return 语句的 SSA 双发射（lower_function / lower_return）
level: L2
status: Done
created: 2026-12-31T21:37:00+08:00
adr: ADR-0029
---

# TC-0330 — CM-07：补齐 `sret` 函数与 `return` 的 SSA 双发射

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-07**，本卡处理 `sret` 两处 `incomplete = 1`（`lower_return` `L7033` 与 `lower_function` `L9794`）：
- `lower_function`：当 `fn->sret` 为真时，不再无条件置 `sf->incomplete = 1`，而是在 SSA 入口块注册 `__sret: pointer(void)` 参数并写入 `ssa_env`（`x64_ssa.c` 已有 `if (fn->sret) return 0;` 守卫，不影响现有 `--ssa-regalloc-codegen` 路径）。
- `lower_return`（`is_struct_sret || ret_enum` 分支）：
  - 读取 `ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid()` 与 `ssa_dst = cx->ssa_on ? ssa_env_get(cx, "__sret") : ssa_invalid()`；
  - 双发射 `IR_STRUCT_COPY(ssa_src, ssa_dst, sz)` 至 SSA，仅在 `ssa_src` 或 `ssa_dst` 无效时置 `incomplete = 1` 防御兜底；
  - 在 `return` 终结处双发射 `ssa_term_return(cx->ssa_cur, ssa_invalid(), 0)`；对于 `is_res && has_errdefer_in_range(cx, 0)` 的动态分支路径 C，保留 `incomplete = 1` 兜底（待后续 `match`/控制流切片统一补齐）。
- 不改动 `lower_question_expr` (`?`)、`lower_match_expr` (`match`)、`src/backend/` 或 L2 前端。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：`lower_function` 注册 `__sret` SSA 参数并移除无条件 `sf->incomplete = 1`；`lower_return` 对 `sret` 路径双发射 `IR_STRUCT_COPY` 与 `ssa_term_return`。
   - `tests/ir_ssa/test_ssa_sret_return.mtm` & `tests/ir_ssa/test.py`：新增 `ir_ssa/test_ssa_sret_return`（`ssa_expect`）校验返回带负载枚举的 `sret` 函数在 `--ssa` 输出包含 `__sret`、`lea`、`zero_mem`、`store_ind`、`struct_copy`、`ret`。
   - `docs/plan/compiler-maturity-plan.md`：收口时记录进展并 `+0.1` 升版。
2. **技术取向**：
   - 零新增 IR 指令，复用既有 `ssa_block_add_param`、`IR_STRUCT_COPY` 与 `ssa_term_return`。
   - 保持 `x64_ssa.c:148` 对 `fn->sret` 的回退守卫不动，仅补齐 SSA 中间表示完整性，为后续 `?` 错误传播双发射打好基础。
3. **兼容性与影响面**：
   - 仅影响 C11 前端的 SSA 双发射路径；
   - 不影响默认线性 IR 代码生成、不改动 `src/backend/` 或 L2 自举前端。
4. **被否决方案及理由**：
   - **否决在本卡同时改动 `lower_question_expr` 与 `lower_match_expr`**：`sret` 本身是 `?` 的前置依赖，拆分两卡可让每一卡的测试与回归范围极小、可独立验证。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_sret_return.mtm`：`--ssa` 输出包含 `@make_ok`、`__sret`、`struct_copy`、`ret`。
   - `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py`（T3 全量 C11 验证）退出码 `0`。

## 3. 验收标准

- [x] `lower_function` 与 `lower_return` 的 `sret` 常规返回路径不再无条件置 `incomplete = 1`。
- [x] `tests/ir_ssa/test_ssa_sret_return.mtm` 通过 `ssa_expect` 校验（`ir_ssa` 67/67）。
- [ ] `python tools/verify.py` 全量退出码 `0`：受本机 Git for Windows MSYS2 环境错误（`sh.exe: *** fatal error - NtCreateDirectoryObject(\BaseNamedObjects\msys-2.0S5-1888ae32e00d56aa): 0xC0000022`）影响，`git` 套件多次抖动（`-j 6` 5/8 与 1/8、`-j 2` 2/8、单跑曾 8/8 与 7/8 与 6/8），其余 **58/59** 套件全通过；`format.py --check src/ir/irgen.c` 通过。
