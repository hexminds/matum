---
title: Matum 会话交接协议
doc_id: HANDOFF
version: 0.6
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 会话交接协议

## 1. 为什么必须有

AI 每轮会话的上下文不连续。**代码会留下，理由不会**。没有交接记录，下一轮就只剩代码可读：被否决的方案会被重新提出，临时决定会被当成架构约束，已完成与未完成会混淆——这正是 RISK-05。

交接记录与代码一起版本化，让"决策理由"也能被 diff、被评审、被追溯。

## 2. 何时写

| 时机 | 要求 |
| --- | --- |
| 每轮 AI 协作结束 | 必须 |
| 上下文即将切换/压缩 | 必须 |
| 完成一个或多个任务卡 | 必须 |
| 发生偏离、临时决定、未解决问题 | 必须，当场写 |
| Gate 前 | 必须，附文档审计结果 |
| 仅提问、未改动任何文件 | 可免 |

命名 `SESSION-<YYYYMMDD>-<两位序号>.md`，存 `.ai/sessions/`，入库不忽略。
> **Language policy**: New session handoff notes default to **English**. Historical Chinese session notes remain untouched.

**时间戳格式（强制）**：凡记录"时刻"（会话起止、缺陷发现时间、临时决定时间）一律 ISO 8601 含秒与时区：`YYYY-MM-DDTHH:MM:SS+08:00`，区间写 `<起> ~ <止>`。仅表示日期的字段（frontmatter `date`、任务卡 `created`）保持 `YYYY-MM-DD`。历史记录不改写。

## 3. 模板

```markdown
---
session_id: SESSION-YYYYMMDD-NN
date: YYYY-MM-DD
author: <人 / AI 协作>
milestone: M0 | M1 | M2 | M3 | M4
related_cards: [TC-xxxx]
related_adr: [ADR-NNNN]
status: Complete | Partial | Blocked
---

# SESSION-YYYYMMDD-NN

## 时间
<YYYY-MM-DDTHH:MM:SS+08:00> ~ <YYYY-MM-DDTHH:MM:SS+08:00>

## 本轮目标
<一句话>

## 实际改动
| 文件 | 改动 | 关联 ID |
| --- | --- | --- |
| <path> | <做了什么> | FR-xx / T-xx |

## 做出的决定
- <决定>：理由 <...>；是否已固化到 ADR / 文档 <...>

## 临时决定与偏离项
- <与文档不符或未经 ADR 的临时处理；无则写「无」>
- <是否需要补办变更控制>

## 未解决 / 被阻塞
- <问题、需要谁决策、下一步建议>

## 缺陷记录
- <BUG-NNN + 一句话；细节在 tracking/bug-log.md；无则写「无」>

## 测试证据
- 红阶段：<命令 + 失败数>
- 绿阶段：<命令 + 通过数>
- `python tools/verify.py` 结果：PASS / FAIL（附原因）；纯文档改动附 `--docs-only` 输出
- 固定点：一致 / 不一致 / 未涉及

## 文档同步情况
- [ ] 追踪矩阵
- [ ] ADR 索引 / 需求 / 设计 / 计划 / 风险 / status
- [ ] `--bump` 升级清单与对应 commit
- [ ] `check_docs.py` 结果

## 下一轮开场必读
1. `AGENTS.md`
2. `.ai/sessions/<本文件>`
3. <按 ai-workflow.md §4 列出的下轮任务必读>
4. <相关 ADR / 任务卡>

## 下一轮第一件事
<具体、可执行的动作，不要写「继续开发」。>
```

## 4. 开场协议（新会话第一件事）

```
1. 读 AGENTS.md（权限与红线）
2. 读 docs/development-status.md（当前状态与未完成事项）
3. 读 .ai/sessions/ 最新一份交接记录
4. 读该记录「下一轮开场必读」列出的文档
5. 复核上一轮测试证据、版本升级清单是否齐全
6. python tools/doc_version.py --check（确认无「已升级未提交」残留）
7. 复述：当前阶段、进行中的任务卡、未决问题、已知偏离项，等人工确认再动手
```

**禁止**：跳过交接记录直接读代码开工；把上一轮临时决定当既定架构；在 `pending` 状态下开启新一轮文档升级。

## 5. 保留策略

- 最近 30 天：全部保留。
- 更早：保留每个阶段的最后一份，其余归档到 `docs/reference/` 或删除。
- 含"偏离项"或"临时决定"的记录**不删除**，直到对应 ADR 或回滚完成并在后续记录中引用关闭。

## 6. 与其他记录的关系

| 文档 | 记录 | 时点 |
| --- | --- | --- |
| 任务卡 | 授权 | 实现前 |
| 交接记录 | 事实 | 实现后 |
| 提交信息 | 索引 | 提交时 |
| ADR | 理由 | 决策时 |
| 缺陷台账 | 教训 | 根因确认时 |
