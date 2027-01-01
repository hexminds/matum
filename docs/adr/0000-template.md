---
title: ADR 模板
adr_id: ADR-XXXX
version: 0.2
status: Proposed
owner: 填写决策者
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-XXXX 简明标题

> 复制本文件为 `NNNN-kebab-case.md`，编号取当前最大编号 +1。模板本身不参与编号连续性检查。
> **Language policy**: New ADRs default to **English** as the single source of truth. Optional Chinese translations go under `docs/zh-Hans/adr/` with the same `adr_id`.

## 状态

`Proposed | Accepted | Superseded | Deprecated | Rejected`

若被替代，写明：`由 ADR-NNNN 替代`。被否决也要保留文件与理由。

## 背景

描述触发这次决策的事实、需求或问题。只写事实，不写结论。引用需求 ID（FR / NFR）与不变量 ID（I）。

## 约束

列出不可协商的条件（工具链、性能、合规、已有契约、自举要求）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳） | | | 采纳 |
| B | | | 否决，理由：… |
| C | | | 否决，理由：… |

## 决策

一句话说清选了什么，然后列出可执行的边界（模块、接口、默认值、禁止项）。

## 理由

把"为什么"写透：与哪些约束直接相关、为什么备选不满足、依据来自哪里（实测、官方文档、历史提交）。结论必须可证伪。

## 后果

- **正面**：
- **负面**：（必填）
- **中性 / 后续义务**：（需同步的文档、测试、任务）

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | |
| I-10 | 是 | 本 ADR 即为该变更的授权记录 |

## 复审触发条件

写可观测、可判定的信号，例如「新增第二个目标架构」「固定点连续两次失败」「测试套件超过 200 个用例」。禁止写"必要时"。

## 关联

- 需求：FR-xx、NFR-xx
- 文档：`technology-selection.md` §x、`high-level-design.md` §x、`low-level-design.md` §x
- 追踪矩阵：需更新的行
