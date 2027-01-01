---
title: 将 compiler_pkg 套件分层至 --bootstrap / 显式调用
task_id: TC-0307
status: Done
level: L2
created: 2026-12-31T11:47:00+08:00
whitelist:
  - tools/test.py
  - tools/verify.py
  - AGENTS.md
  - .ai/task-cards/TC-0307-move-compiler-pkg-to-bootstrap.md
---

# TC-0307 — 将 `compiler_pkg` 套件分层至 `--bootstrap`

## 1. 背景与目标

实测 `python tools/verify.py`（T3）：`compiler_pkg` 单套耗时 **93.8s**，其余 59 套 6 路并发仅约 **28s**，导致常规 C11 门禁的 wall time 被单套拖长至 ~94s。

用户明确拍板：将 `compiler_pkg` 分层至 `--bootstrap`（T4）或显式 `-c compiler_pkg` 运行，默认 T3 运行其余 59 个套件。

## 2. 五要素设计方案

- **改动点与文件**：
  - `tools/test.py`：将 `"compiler_pkg"` 加入 `NON_DEFAULT_SUITES`；新增 `--include-bootstrap` 参数在需要时纳入默认发现；默认运行打印显式 `[INFO]` 提示，避免静默跳过。
  - `tools/verify.py`：在 `args.bootstrap` 模式下向 C11 侧与 L2 侧 `test.py` 调用均传入 `--include-bootstrap`，保证 T4 覆盖度 100% 不变（60/60）。
  - `AGENTS.md`（+0.1）：同步 §8.3 / §8.4 的 T3 / T4 覆盖范围说明。
- **技术取向**：通过 `NON_DEFAULT_SUITES` + `--include-bootstrap` 复用既有机制，一次并发跑完 60 套（T4）或 59 套（T3），不拆分两次测试调用、不删除/弱化任何用例。
- **兼容性与影响面**：
  - `python tools/test.py -c compiler_pkg` 行为不变；
  - `python tools/verify.py --bootstrap`（T4）覆盖度完全不变（C11 60/60 + L2 固定点 + L2 60/60，继续复用新鲜 `l2_stage1/2/3`）；
  - `python tools/verify.py`（T3）默认跑 59 套，显式打印 `[INFO]` 提示跳过 `compiler_pkg`。
- **被否决方案及理由**：
  - 直接删除或注释掉 `compiler_pkg`：违反 `AGENTS.md` §0.2（不削弱测试）与 §0.7（不跳过门禁）。
  - 在 `verify.py` 额外串行调用 `test.py -c compiler_pkg`：失去与 `ir_ssa`/`datatypes` 等重型套件的并发重叠，T4 耗时变长。
- **验证方式与期望值来源**：
  - `python tools/verify.py`：退出码 `0`，59/59 套件通过，wall time 明显低于原 93.8s；
  - `python tools/test.py -c compiler_pkg`：显式调用仍正常发现并运行 `compiler_pkg`（31/31 通过）。

## 3. 验收标准

1. 默认 `python tools/verify.py` 跑 59 套件全绿且打印 `compiler_pkg` 显式分层提示；
2. `python tools/test.py -c compiler_pkg` 退出码 `0`（31/31）；
3. `python tools/verify.py --bootstrap` 向 C11/L2 测试均传递 `--include-bootstrap`。
