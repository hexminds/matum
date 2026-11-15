---
card: TC-0005
title: 为测试运行器超时保护补常驻回归用例
level: L1
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-15T15:30:00+08:00
related_requirements: [NFR-04]
related_adr: [ADR-0009]
related_risks: [RISK-15, RISK-08]
---

# TC-0005 为测试运行器超时保护补常驻回归用例

## 背景

TC-0004 给 `test_runner.ps1` 加了 `WaitForExit(ms)` + `Kill()`，但 A4 判据只做到**代码级确认**：没有一条用例会在超时机制失效时失败。这意味着「超时保护」本身没有护栏——将来有人把 `WaitForExit` 改回 `-Wait`，全量测试仍会显示全绿，直到某天真的挂住 16 分钟才会被发现（BUG-009 的原始症状）。

同时，超时行为只能通过环境变量 `MATUM_RUN_TIMEOUT_SEC` 全局覆盖，没法「只让这一个用例等 2 秒」。若把全局值调到 2 秒，那些本就接近 60 秒的用例会被误杀。

## 目标

1. 支持按用例覆盖超时（`TimeoutSec`），全局默认值不变。
2. 增加一条**死循环用例**：超时机制正常时它 2 秒内被杀死并判 PASS；机制失效时它会让测试挂住，从而把故障暴露成"没跑完"而不是"全绿"。
3. 用例断言必须同时覆盖「被杀」与「标记正确」——只断言输出会漏掉退出码。

## 范围（白名单）

- `tests/scripts/test_runner.ps1`
- `tests/limits/test.ps1`
- `tests/limits/test_runaway.mtm`（新增）
- `tests/limits/meta.json`（描述同步）

不允许改动：被测编译器任何源码、既有用例文件、其他套件。

## 验收标准

| # | 判据 | 检查方式 | 结果 |
| --- | --- | --- | --- |
| B1 | 按用例超时生效 | `test_runaway` 的 `TimeoutSec = 2`，套件耗时增量约 2 s 而非 60 s | **通过**（全量总耗时 3 分 30 秒，与 129/129 那次同量级，没有多出 60 秒） |
| B2 | 断言有效（双向） | 正常运行 PASS；`ExpectExit = -1` + `ExpectOutput` 含 `[TIMEOUT after 2s]`，退出码错或标记错均 FAIL | **通过**（`limits` 套件 3/3，含本用例 PASS） |
| B3 | 死循环确实挂住（不是被优化掉） | 直接运行编译产物，3 秒后仍未退出 | **通过**（`WaitForExit(3000)` 返回 false，手动 `Kill()`） |
| B4 | 无回归 | `.\test.ps1` 全绿 | **通过**（**130 通过 / 0 失败 / 15 套件**，被测产物与上次 129/129 是同一二进制） |
| B5 | 文档门禁全绿 | `verify.ps1 -DocsOnly` | **通过**（4 项 0 error） |

## 计划

1. `test_runner.ps1`：在用例循环里算 `$caseTimeoutSec`（默认取全局，`TimeoutSec` 可覆盖），替换两处 `WaitForExit` 与两处 `[TIMEOUT after Ns]` 文案。
2. 新增 `tests/limits/test_runaway.mtm`：`while (1 == 1) { }` 恒真空循环。
3. `tests/limits/test.ps1` 注册用例，`TimeoutSec = 2`、`ExpectExit = -1`。
4. 验证 B1–B5，同步 `plan/status.md`、`09-operations.md`、`07-traceability.md`、`bug-log`。

## 实际改动 / 偏离项

偏离 1（顺序）：为确认「死循环用例能否通过语法/语义检查」，先编译了 `.mtm` 再补卡。卡的编号与授权边界在落地时补齐，属于事后补办，非事前豁免；变更本身仍在 L1 范围内。

## 收口

- 状态：`Done`（2026-11-15T15:40:00+08:00）
- 验证：`limits` 套件 3/3；全量 **130/130 / 0 失败 / 15 套件**（3 分 30 秒）；死循环产物 3 秒未退出；文档门禁 4 项全绿
- 效果：A4 从「代码级确认」升级为「有护栏」——超时机制若退回死等，`limits/test_runaway` 会挂住而非假装通过
- 未提交：与 TC-0004、T-05 的改动一起留在工作区（RISK-10）
