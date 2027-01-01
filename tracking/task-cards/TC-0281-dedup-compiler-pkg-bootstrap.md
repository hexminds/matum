---
card_id: TC-0281
title: 消除 verify.py --bootstrap 中 compiler_pkg 对 13 模块 L2 编译器的重复构建
level: L1
status: Done
owner: funnyddq
created: 2026-12-30T15:10:00+08:00
related_adrs: [ADR-0004]
---

# TC-0281：消除 `verify.py --bootstrap` 中 `compiler_pkg` 重复构建

## 1. 背景与目标

实测 `python tools/verify.py --bootstrap` 耗时 `309.48s`（`5m11s`），其中：
- C11 全量测试 `122.51s`（`compiler_pkg` 单套件占 `120.7s`）；
- `bootstrap (L2)` 固定点 `61.14s`（stage1/2/3 各 1 遍）；
- L2 全量测试 `118.62s`（`compiler_pkg` 单套件占 `116.9s`）。

原因：`tests/compiler_pkg/test.py` 在单套件内串行将 13 模块 `compiler/matum.toml` 编译了 4 遍（默认工具链、显式 `MATUM_TOOLCHAIN=tatum`、Stage1→Stage2、Stage2→Stage3），而 `verify.py --bootstrap` 已经单独跑了 `bootstrap.py --mode l2`（3 遍），导致一次 `verify.py --bootstrap` 总计完整编译 L2 编译器 **11 遍**。

目标：在不削弱任何断言、且保持单跑 `python tools/test.py -c compiler_pkg` 完全自包含的前提下，消除重复构建，将 `verify.py --bootstrap` 总耗时大幅压降。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `tests/compiler_pkg/test.py`：
     - 支持可选环境变量 `MATUM_L2_STAGE1` / `MATUM_L2_STAGE2` / `MATUM_L2_STAGE3`：若外部已传入且三个 exe 均存在，复用它们执行全部功能冒烟与 `test_fixed_point_exe(stage2, stage3)` SHA256 校验，跳过套件内重复编译；
     - 在 Windows/macOS 默认工具链本就是 `tatum` 时，第 815 行显式 `MATUM_TOOLCHAIN=tatum` 构建直接复用第 140 行产物（通过 `MATUM_TOOLCHAIN` 判别），省去同工具链二次编译。
   - `tools/verify.py`：在 `--bootstrap` 模式下调整顺序为先 `build (release)` → `bootstrap (L2)`（产出 `bootstrap/l2_stage{1,2,3}.exe`）→ C11 `test` 与 L2 `test`（注入 `MATUM_L2_STAGE{1,2,3}` 指向刚编出的产物）。
2. **技术取向**：纯编排与产物复用，不改编译器源码、不删用例、不放宽 SHA256 或输出断言。
3. **兼容性与影响面**：
   - 单跑 `python tools/test.py -c compiler_pkg` 未设置环境变量时，行为与改造前完全一致（仍自包含编出 Stage1→2→3）。
   - `verify.py --bootstrap` 仍 100% 实跑 `l2_stage1 -> l2_stage2 -> l2_stage3` 固定点校验与全部 31 条 `compiler_pkg` 检查项。
4. **被否决方案**：
   - 在 `verify.py --bootstrap` 里直接跳过 `compiler_pkg` 套件：会丢失 ~25 条功能冒烟（lex/parse/dump_ast/cli/self-run）覆盖，违背不削弱测试红线。
   - 引入永久磁盘缓存：易出现过期产物误判（假绿）。改为仅复用**本次 `verify.py --bootstrap` 刚刚全新构建**的 `l2_stage{1,2,3}.exe`。
5. **验证方式与期望值来源**：
   - 单跑 `python tools/test.py -c compiler_pkg`（无 env）：验证 31/31 PASS 且无回归；
   - 运行 `python tools/verify.py --bootstrap`：验证退出码 `0`、C11 `1078/1078`、L2 `835/835`、`compiler_pkg` 31/31 全绿，并对比前后总耗时。

## 3. 验收标准

- [x] 单跑 `python tools/test.py -c compiler_pkg` 自包含通过（31/31）；*(注：同工具链下已自动复用第 1 步产物)*
- [x] `python tools/verify.py --bootstrap` 退出码 `0`，全部断言保留（C11 `compiler_pkg` 31/31、L2 `compiler_pkg` 31/31）；
- [x] 在任务卡记录优化前后实测耗时对比。

## 4. 实测耗时对比（Windows x64，`python tools/verify.py --bootstrap`）

| 阶段 | 优化前 | 优化后 | 降幅 |
| --- | --- | --- | --- |
| C11 `compiler_pkg` | `120.7s` (31/31) | `43.6s` (31/31) | -63.9% |
| C11 全量测试（56 套件 / 1078） | `122.51s` | `55.06s` | -55.1% |
| L2 `compiler_pkg` | `116.9s` (31/31) | `47.4s` (31/31) | -59.5% |
| L2 全量测试（56 套件 / 835） | `118.62s` | `64.68s` | -45.5% |
| `bootstrap (L2)` 固定点 | `61.14s` | `50.90s` | -16.8% |
| **总耗时** | **`309.48s` (`5m11s`)** | **`177.44s` (`2m57s`)** | **-42.7%** |
