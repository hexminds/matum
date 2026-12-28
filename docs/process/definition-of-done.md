---
title: Matum 完成定义（DoD）
doc_id: DOD
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-28
source_of_truth: false
---

# 完成定义（DoD）

"做完"不是"代码写完"。三层 DoD 逐层收口，任一项未满足不得推进。

## 1. 任务级 DoD

每个任务卡完成前逐项勾选，结果写入任务卡"验收"段：

- [ ] 有已确认的任务卡，且**实际改动文件全部在白名单内**
- [ ] 变更级别判定正确；L2/L3 有 `Accepted` ADR
- [ ] 关联 FR 的验收标准**原文引用**且全部满足
- [ ] 正确性相关任务已**先写用例**并记录红阶段输出
- [ ] **TDD 红/绿证据已记录**：命令 + 失败数 / 通过数
- [ ] 新增语言特性有对应用例；`compile_error` 用例断言了诊断片段
- [ ] 代码改动冻结后已跑通 **1 次** `python tools/verify.py`（改 L2 时加 `--bootstrap`，禁止先手跑全量 `test.py` 再跑 `verify.py`）；Handoff 补写文档与交接后仅跑 `python tools/verify.py --gates-only`（或复用 `.verify_stamp.json` 的 `[SKIP]`）；纯文档改动附 `python tools/verify.py --docs-only` 通过输出
- [ ] 改动涉及降级/发射或 `compiler/src/` 时，自举固定点一致
- [ ] 受控文档已升版且本卡只升一轮；提交已通过 pre-commit
- [ ] 追踪矩阵对应行状态更新（`Implemented` / `Verified`）
- [ ] 受影响文档已按 `change-control.md` §5 顺序同步
- [ ] 提交信息符合 `<type>(<scope>): <简述> [FR-xx / ADR-NNNN / T-xx]`
- [ ] 开发中发现的缺陷已记入 `.ai/bug-log.md`（现象/根因/修复/验证/教训/ID）
- [ ] 会话交接记录已写（含偏离项、未决问题、测试证据、提示音）
- [ ] 未引入 `04-tech-selection.md` §5 的暂不引入项
- [ ] 未触碰 `AGENTS.md` 红区（不变量、Non-goals、门禁口径）

## 2. 迭代级 DoD

- [ ] 本迭代所有任务卡为 `Done`，无白名单外改动
- [ ] 追踪矩阵无 `—` 或孤立 ID
- [ ] `plan/risks.md` 触发信号已逐行复审
- [ ] 文档审计结果写入交接记录
- [ ] 全量 `python tools/verify.py` 通过（含构建与测试）
- [ ] 所有受控文档版本与 HEAD 一致，无"已升级未提交"残留
- [ ] 每个任务卡都有测试执行记录或合规的纯文档豁免记录

## 3. 里程碑级 DoD（Gate）

- [ ] 对应 Gate 检查项全部通过（`plan/roadmap.md` §4）
- [ ] 追踪矩阵覆盖率 100%，参与本里程碑的 FR 均为 `Verified`
- [ ] ADR 状态合法、索引与实际文件一致、无悬空引用
- [ ] 风险登记册已复审并更新等级
- [ ] `plan/status.md` 的数字由命令实测
- [ ] Gate 通过的提示音已播放

## 4. 文档同步检查表

| 变更类型 | 必须同步 |
| --- | --- |
| 新增语言特性 | `03-requirements.md`、`design/keywords.md`、`07-traceability.md`、相关 ADR |
| 新增 ADR | `adr/README.md` 索引、追踪矩阵、受影响设计章节 |
| 改 IR / 调用约定 / 类型布局 | `06-low-level-design.md`、`design/architecture.md`、追踪矩阵、ADR |
| 改依赖或工具 | `04-tech-selection.md` §3–§5、`09-operations.md`、ADR（L2） |
| 改测试契约 | `06-low-level-design.md` §9、`process/tdd-policy.md`、ADR |
| 改门禁口径 | `tools/*`、`process/document-versioning.md`、`AGENTS.md` §9、ADR |
| 改任何受控文档 | `--bump`（+0.1）、`last_reviewed`、与本次改动同批提交（见 `AGENTS.md` §9.1） |
| 任务收口 / 等待交互 | 交接记录的提示音登记 |

## 5. 评审清单（人工，不可由 AI 自评替代）

| # | 检查 |
| --- | --- |
| 1 | 是否只改了白名单文件 |
| 2 | 是否违反 I-01～I-12（逐条扫） |
| 3 | 是否出现术语表外的新词或未登记的别名 |
| 4 | 是否放宽了语言语义或测试期望值 |
| 5 | `src/ir/` 中是否混入方言/寄存器/段名 |
| 6 | 文档与代码是否一致；HLD §3 双前端对照表是否更新 |
| 7 | 提交信息是否带可追溯 ID |
| 8 | 偏离项是否在交接记录中如实登记 |
| 9 | 红/绿证据是否真实（不接受"测试和实现一起写完再跑一次"） |
| 10 | 受控文档正文改动是否恰好升版 +0.1 且与本次改动同批提交 |
| 11 | 收口时提示音是否已播放 |

> **提醒**：语言行为的最终判定由测试与规范承担，AI 的"看起来对"不构成验收依据。
