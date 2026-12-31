---
title: 补登历史提交中漏登的真实缺陷至 .ai/bug-log.md
task_id: TC-0302
status: Ready
level: L0
created: 2026-12-31T10:45:00+08:00
whitelist:
  - .ai/bug-log.md
  - .ai/task-cards/TC-0302-backfill-unlogged-bugs.md
---

# TC-0302 — 补登历史提交中漏登的真实缺陷至 `.ai/bug-log.md`

## 1. 背景与目标

2026-12-31 审计全部 510 条历史提交时，发现：
- **19 条 `fix(...)` 提交未关联任何 `BUG-xxx`**（其中 `6b77536` 已于 `53624a2` 补登 `BUG-124`，其余 18 条待逐条甄别补登）：
  - SSA 降级/对齐连续批次：`5d904cb`（`TC-0259`）、`32272fe`（`TC-0258`）、`23712e7`（`TC-0257`）、`23f0118`（`TC-0256`）、`ad5a7a6`（`TC-0253`）
  - 其余：`e4793e4`（`TC-0255`）、`a82cd32`（`TC-0238`）、`09e0582`（`TC-0237`）、`0d6dadf`（`TC-0235`）、`c9c6bdb`、`7a0e8a7`、`0c8ef7e`、`2b6f913`、`90b6bbd`、`49e8daa`、`371e750`、`3893fbf`、`50cf8e2`
- **非 `fix` 提交但含修复语义且无 `BUG-xxx` 的代表项**：
  - `c7ee2f7`（`TC-0295`, `fix param clobber`）、`278d2cb`（`TC-0131`, 全局变量段修复）、`b54d586`（`TC-0061`）、`d86f628`、`91d9ab2`

本卡逐条核对 `git show --stat` / 简要 diff，将属于「已入库代码的真实缺陷」的项补登进 `.ai/bug-log.md`（标 `Fixed` 并附原提交号），跳过纯治理/文档/任务卡整理项（如 `c9c6bdb`）。

## 2. 验收标准

1. `.ai/bug-log.md` 新增编号连续递增、格式符合 `### BUG-xxx 标题`，均标 `Fixed` 并附原提交号；
2. 跳过项在任务卡中逐一注明跳过理由；
3. `python tools/verify.py --gates-only` 退出码 `0`。
