---
title: 剖析并收敛 -O1 下 L2 模块汇编体积与编译耗时膨胀热点
task_id: TC-0304
status: Ready
level: L2
created: 2026-12-31T10:45:00+08:00
whitelist:
  - src/ir/ssa.c
  - src/backend/x64_ssa.c
  - tests/ir_ssa/test.py
  - .ai/task-cards/TC-0304-analyze-o1-l2-size-and-time.md
---

# TC-0304 — 剖析并收敛 `-O1` 下 L2 模块汇编体积与编译耗时膨胀热点

## 1. 背景与目标

实测 `-O1 --manifest compiler/matum.toml`（L2 12 模块）相比 `-O0` 出现明显体积与耗时膨胀：
- 编译耗时：`25.65s`（`-O0`）→ `80.1s`～`80.6s`（`-O1`）
- 最终 exe 体积：`2,886,656` B（`-O0`）→ `3,872,256` B（`-O1`，+34%）
- 主要膨胀模块：
  - `parser.asm`：`1,654,298` B → **`4,193,431` B（+153.5%）**
  - `codegen_x64.asm`：`10,591,778` B → **`13,595,202` B（+28.4%）**
  - `pkg_fetch.asm`：`570,454` B → `722,952` B（+26.7%）

本卡目标是定位体积膨胀（疑为叶子内联、块参数拷贝或 `ssa_lower_to_ir` 降级）与编译耗时热点，做最小收敛优化，并给出优化前后实测对比。

## 2. 建议步骤

1. 对比 `-O0` 与 `-O1` 的 `parser.asm` / `codegen_x64.asm` 按函数统计字节数 Top 10 增量；
2. 定位触发膨胀的 pass（`ssa_inline_leaves` / `ssa_lower_to_ir` / `x64_ssa` 寄存器溢出或并行拷贝）；
3. 收敛后重测 `compiler/matum.toml` 编译耗时、`.asm` 体积与 `stage1_o1.exe` 体积。

## 3. 验收标准

1. 给出优化前后按模块 `.asm` 体积、最终 exe 体积与编译耗时实测对比表；
2. `parser.asm` `-O1` 体积较基线 `4,193,431` B 明显回落；
3. `python tools/verify.py` 退出码 `0`。
