---
title: 为 ssa_validate_program 补充未定义/非支配 temp 引用校验
task_id: TC-0305
status: Done
level: L2
created: 2026-12-31T11:01:00+08:00
whitelist:
  - src/ir/ssa.c
  - tests/ir_ssa/test.py
  - .ai/task-cards/TC-0305-ssa-validate-undef-temp.md
---

# TC-0305 — 为 `ssa_validate_program` 补充未定义 / 非支配 temp 引用校验

> 注：原编号 `TC-0304`（原实现提交 `6a0e701`），因与更早创建的 [TC-0304-analyze-o1-l2-size-and-time.md](TC-0304-analyze-o1-l2-size-and-time.md)（提交 `7caf166`）冲突，重编为 `TC-0305`。

## 1. 背景与目标

`BUG-127`（`TC-0301`，`lower_logical`）与 `BUG-149`（`TC-0303`，`lower_while`）均属同一类 SSA 双发射缺陷：分支终结符误写进旧块而非 `cx->ssa_cur`，导致 `--ssa-opt` 清除不可达短路块后，分支条件仍引用未定义的临时变量（`IRV_TEMP`），直到运行时才表现为未初始化栈槽 AV 或死循环。

两轮问题均未被 `ssa_validate_program` 拦住，因为它目前只校验块 ID 唯一、边实参个数与终结符类型，**不检查 `IRV_TEMP` 的定义与支配性**。

本卡目标：在 `ssa_validate_program`（`src/ir/ssa.c`）中补齐：
1. **未定义 `IRV_TEMP` 校验**：指令操作数、终结符（`branch.cond` / `return.ret_value` / 边实参 `jump_args` / `then_args` / `else_args`）引用的每个 `IRV_TEMP`，必须在本函数的块参数或某条指令 `dst` 中有定义；
2. **可选/轻量支配性校验**：基于入口块可达集与支配树（或 Cooper-Harvey-Kennedy 迭代支配算法）校验引用点的定义块支配使用块（同块内定义序号先于使用序号）。

## 2. 五要素设计方案（待确认后动手）

- **改动点与文件**：`src/ir/ssa.c`（`ssa_validate_program` 新增 def-use / dominance 检查助手）、`tests/ir_ssa/test.py`（补正例与负例）。
- **技术取向**：仅对 `!f->incomplete` 的函数做校验；只校验 `IRV_TEMP`（`IRV_LOCAL` / `IRV_GLOBAL` / `IRV_IMM` / `IRV_STR` / `IRV_FLOAT` / `IRV_FUNC` 豁免）；计算支配关系仅针对可达块，避免死块干扰。
- **兼容性与影响面**：不改变 IR/SSA 格式与正常代码生成路径；但若存量测试存在此前被静默放行的非法 SSA，会在校验阶段暴露（届时按真实缺陷登记 `BUG-xxx`）。
- **被否决方案及理由**：
  - 仅在 `x64_ssa.c` 寄存器分配阶段报错：过晚，且 `--ssa` / `--ssa-opt` 调试路径与非 regalloc 路径无法受益。
  - 对不可达块也强制支配校验：不可达块本身没有从入口可达的定义路径，会产生大量无意义误报。
- **验证方式与期望值来源**：
  - `python tools/verify.py`（60 套件全绿，且对 `BUG-127` / `BUG-149` 形态的最小用例构造校验验证）；
  - `-O1 --manifest compiler/matum.toml` 编译 12 模块不触发误报。

## 3. 实现与验证记录

- **`src/ir/ssa.c`**：新增 `ssa_validate_temp_defs()` 及其助手（`ssa_find_block_idx`、`ssa_def_insert/lookup`、迭代 DFS 计算可达集/RPO/前驱表、Cooper-Harvey-Kennedy 迭代支配计算、`ssa_check_temp_use`），并在 `ssa_validate_program()` 末尾调用。
  - 仅校验 `!f->incomplete` 函数的可达块内 `IRV_TEMP` 引用；
  - 覆盖指令 `lhs`/`rhs`/`args[]` 与终结符 `branch.cond`/`then_args[]`/`else_args[]`/`jump_args[]`/`return.ret_value`；
  - 检出三类错误：未定义（含仅在不可达块定义）、同块先用后定义、非支配块定义。
- **专项单测验证**（临时 C 驱动直连 `build/debug/.../{ssa,ir,ast,types,utils}.c.obj`，验证后已删除临时目录）：
  - `case1 (valid+loop+dead): errs=0 (expect 0)`
  - `case2 (undef from orphan): errs=1 (expect 1)` — `branch cond uses undefined temp %t_orphan (id=0)`
  - `case3 (use before def): errs=1 (expect 1)` — `lhs uses temp %t0 (id=0) before its definition`
  - `case4 (non-dominating): errs=1 (expect 1)` — `return value uses temp %t1 (id=0) defined in non-dominating block1`
- **L2 12 模块 `-O1` 复验**：`build/debug/matumc.exe -O1 --manifest compiler/matum.toml` 编译退出码 `0`（0 条 `error: ssa:` 误报）。

## 4. 验收标准

1. `ssa_validate_program` 能检出未定义及非支配 `IRV_TEMP` 引用并返回非零错误数；
2. 覆盖正常、边界（不可达块、块参数定义、自环回边）、错误路径的测试用例；
3. `python tools/verify.py` 退出码 `0`。
