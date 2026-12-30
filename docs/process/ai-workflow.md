---
title: Matum AI 协作流程
doc_id: AI-WORKFLOW
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: true
---

# AI 协作流程

## 0. 这套流程解决什么

AI 协作的失效模式不是"代码写得差"，而是**漂移**：第 N 轮会话不知道第 3 轮为什么否决了某个方案；模型看到的是代码而不是决策，于是"合理地"把被否决的方案又实现一遍；文档与实现分叉，最后没人敢改。

Matum 的对策是 **文档即契约**：文档是 AI 的授权边界与唯一上下文。代码正确性由测试与固定点裁判，方向正确性由 ADR 与宪章裁判。

## 1. 权限分级

| 级别 | 含义 | 可自主做 | 需要人类 |
| --- | --- | --- | --- |
| 🟢 绿区 | 无契约影响 | 格式化、注释、补测试、跑校验、起草文档/ADR **草稿** | 事后浏览 |
| 🟡 黄区 | 影响实现，不动契约 | 实现已批准的需求、内部重构、算法调优、补用例 | **事前确认任务卡** |
| 🔴 红区 | 影响契约或方向 | 仅可起草草稿 | **必须人工批准**：改宪章/不变量/Non-goals、改 IR 指令集或调用约定、批准 ADR、改门禁口径、删除文档、`--no-verify`、合并主分支、跳过测试、放宽正确性判据 |

**硬规则**：AI 不得自行批准自己起草的 ADR；不得为让测试通过而放宽断言或改动期望值；不得在未被要求时修改 `01-charter.md` §3.2 / §5。

## 2. 变更分级

| 级别 | 定义 | 例子 | ADR |
| --- | --- | --- | --- |
| L0 | 无契约影响 | 修 bug（行为符合既有定义）、注释、格式、补测试、文案 | 否 |
| L1 | 实现细节 / 内部结构 / 文档澄清 | 改栈槽分配细节、重排 `irgen` 内部函数、任务顺序调整 | 否（任务卡即可） |
| L2 | 语言行为、跨模块契约、依赖、门禁口径 | 改隐式转换规则、改 IR 指令集、改 `Backend` 字段、加库 | **必需** |
| L3 | 不变量、Non-goals、目标架构、模块 ABI、门禁判定 | 允许 GC、改 `String` 表示、切独立目标文件、改 Gate 判定 | **必需 + funnyddq 批准** |

判断不清按高一级处理。完整触发清单见 `change-control.md` §3。

## 3. 任务生命周期（8 步）

```
① 接收 → ② 分级 → ③ 加载上下文 → ④ 任务卡 → ⑤ 人工确认
      → ⑥ 实现（含测试） → ⑦ 验证与文档同步 → ⑧ 会话交接
```

| 步 | 动作 | 门禁 |
| --- | --- | --- |
| ① 接收 | 复述目标，标注关联 FR / ADR / T；含糊先问，**不猜** | 明确任务描述 |
| ② 分级 | 按 §2 定级；L2/L3 立即标"需 ADR" | 级别 + 是否需 ADR |
| ③ 加载上下文 | 按 §4 矩阵读文档，只读必要集合（建议 ≤ 6 份） | 上下文清单 |
| ④ 任务卡 | 填 `task-card.md` 模板：白名单、禁止项、验收命令 | 任务卡草稿 |
| ⑤ 确认 | 黄区以上必须人工确认 | 已确认任务卡 |
| ⑥ 实现 | 先写测试（正确性相关任务）；只改白名单文件 | 代码 + 测试 |
| ⑦ 验证 | `python tools/verify.py`（或 `--docs-only`）；逐项勾 DoD；同步文档 | 可提交变更 |
| ⑧ 交接 | 写 `.ai/sessions/`；登记缺陷 | 交接记录入库 |

**门禁**：L2/L3 无 `Accepted` ADR 时，第 ⑤ 步不得通过。

## 4. 上下文加载矩阵

| 任务类型 | 必读 | 按需 |
| --- | --- | --- |
| 任何任务 | `AGENTS.md`、`00-index.md`、`plan/status.md`、最新 `.ai/sessions/` | — |
| 词法 / 语法 / 字面量 | `design/keywords.md` §7、`design/architecture.md` §5 §6、FR-01～FR-04 | `design/design.md` §1.2 |
| 类型系统 / 转换 | `design/design.md` §1.1–1.5、`06-low-level-design.md` §4、FR-05～FR-07 | ADR-0003 |
| 指针 / 数组 / 结构体 / 类 | `design/design.md` §1.5、`design/architecture.md` §6.2、FR-08～FR-11 | ADR-0008 |
| 降级 / 发射 | `implementation/tac-ir-codegen.md`、`06-low-level-design.md` §2 §3、ADR-0003 | `design/architecture.md` §7 |
| 后端 / 平台 | `06-low-level-design.md` §3、`design/architecture.md` §7.1、ADR-0006/0007 | `09-operations.md` §4 |
| 模块 / 库搜索 | `design/architecture.md` §2.3–2.4、ADR-0005、FR-17/FR-18 | `design/模块设计.md`（草案） |
| 自举 | ADR-0004、`tests/bootstrap/test.py`、FR-23 | `design/architecture.md` §8 |
| 测试框架 | `06-low-level-design.md` §9、ADR-0009、FR-25 | `tests/scripts/test_runner.py` |
| 文档 / 门禁 | `process/document-versioning.md`、ADR-0010/0011/0012 | `tools/check_docs.py` |
| 写 ADR | `adr/README.md`、`adr/0000-template.md`、`01-charter.md` §5 §6 | 被替代的旧 ADR |

**上下文预算**：单次必读 ≤ 6 份；超过时拆任务。

## 5. 任务卡制度

- 没有已确认的任务卡，不写实现代码（绿区除外）。
- 任务卡"允许改动的文件"是**白名单**；白名单外改动视为漂移，需在交接记录说明或回滚。
- 验收标准必须**原文引用** `03-requirements.md` 的对应条款，不得自行改写口径。
- 一张卡原则上只做一件事：一个模块或一类契约；跨模块拆卡。

## 6. 实现约束

1. **测试先行**：功能改动先写失败用例（红），再实现（绿），最后重构（`tdd-policy.md`）。
2. **契约优先**：改 IR/发射前先确认 `06-low-level-design.md` 的契约；发现设计缺陷先提变更，不在实现里"绕一下"。
3. **不造词**：标识符与文档术语使用 `02-glossary.md` 的名称。
4. **不跨层**：遵守 I-01/I-02；必须跨层时说明原因并走 L3。
5. **不牺牲确定性**：任何引入不确定性（时间、随机、路径依赖）的改动直接拒绝。
6. **不静默**：与文档不符的既有代码，记为"已发现偏离"写进交接记录，不顺手改成另一种偏离。
7. **提交粒度**：一张任务卡一次提交；受控文档正文改动须恰好升版 +0.1 并与本次改动同批提交（与 `AGENTS.md` §9.1 一致，禁止只改正文不升版或连升两级）。

## 7. 验证阶段

按顺序执行，任一失败停止：

```sh
python tools/verify.py                     # T3：文档门禁 + 构建 + C11 全量并发测试（通过后写 .verify_stamp.json）
python tools/verify.py --bootstrap         # T4：T3 + L2 固定点 + L2 全量复验
python tools/verify.py --fast              # T2：文档门禁 + 构建 + 快速回归
python tools/verify.py --category <suite>  # T1：迭代中定向单套件验证
python tools/verify.py --docs-only         # T0：纯文档任务卡门禁（含代码改动会中止）
python tools/verify.py --gates-only        # T0+：仅秒级文档/索引/预算/站点门禁（Handoff 复验专用）
```

> **禁止重复全量测试**：开发迭代期用 `--category` 或 `--fast`；代码冻结后跑 **1 次** `python tools/verify.py`（改 L2 加 `--bootstrap`）。Handoff 补完文档或用户回复「提交」时，只要代码/测试零改动，直接 `git add` + `git commit`（或只跑 `--gates-only`），**严禁**重跑全量测试。

**豁免**：仅改动文档（`docs/**`、`AGENTS.md`、`README.md`、`.ai/**`）时用 `--docs-only`；`verify.py` 会依据 `git diff --name-only` 自动判定，检测到代码/配置/脚本文件即中止。

## 8. 提交与文档同步

```
<type>(<scope>): <简述> [FR-xx / ADR-NNNN / T-xx]
```

`type`：`feat | fix | refactor | test | docs | chore | perf | build`；`scope`：`lexer | parser | module | ir | backend | platform | lib | tests | docs | tools`。

文档同步顺序（L2/L3 全走，L1 按影响面裁剪）：

```
ADR（Accepted）→ 宪章/术语表（如涉及）→ 需求 → 选型
→ HLD → LLD → 追踪矩阵 → 计划/风险 → status → 交接记录 → 提交
```

顺序不可倒置：先有决策授权，再改设计与实现，最后更新追踪与状态。

## 9. 漂移防线与里程碑审计

| # | 防线 | 拦住什么 | 自动化 |
| --- | --- | --- | --- |
| 1 | 单一事实源表（宪章 §6） | 同一事实两处写成不同版本 | 部分 |
| 2 | 术语表 | 概念换含义、出现同义新词 | 评审 |
| 3 | 任务卡白名单 | 越界改动、顺手优化 | 评审 + 交接记录 |
| 4 | ADR 强制触发 | 架构决策被无声推翻 | `check_docs.py` 引用校验 |
| 5 | 追踪矩阵 + 覆盖率 | 需求漏实现、引用失效 | 全自动 |
| 6 | TDD + 全量套件 + 固定点 | 无测试改动、跳过测试 | pre-commit + `verify.py` |
| 7 | 版本锁 | 改文档不升版、连升两级 | `doc_version.py` + pre-commit |

**里程碑审计**（每个 Gate 前）：逐项检查追踪矩阵覆盖率、ADR 状态、风险触发信号、`.ai/sessions/` 是否连续、反模式清单；结果写入交接记录。

## 10. 反模式（发现即停）

| 反模式 | 正确做法 |
| --- | --- |
| 「先改代码，文档回头补」 | L2/L3 先 ADR 与设计文档 |
| 「测试挂了，放宽断言」 | 判据属 L3；期望值改动必须说明依据 |
| 「顺手加个 `to_f64`，反正小」 | 语言行为变更是 L2，先 ADR |
| 「这个词差不多就那意思」 | 查术语表；需新词先加表 |
| 「先写实现，测试下个任务补」 | 先写失败用例并记录红阶段 |
| 「就改几行，不用跑全量」 | 代码改动一律跑 `verify.py`；只有纯文档才 `--docs-only` |
| 「hook 挡住了，加 `--no-verify`」 | 禁止；修根因或走变更控制 |
| 「在 `ir/` 里判一下 MASM 就行」 | 违反 I-02；走 `Backend` |
| 「交接记录下次再写」 | 当轮写，上下文丢失是 RISK-05 |
| 「任务做完直接结束」 | 按 `notification-protocol.md` 播提示音 |

## 11. 提示词模板

**① 需求澄清**：`按 docs/process/ai-workflow.md §3 第①步处理：<需求原文>。只输出目标复述、关联 FR/ADR、变更级别、待澄清问题。不要给实现方案。`

**② 生成任务卡**：`加载 <按 §4 列出文档>，为 <任务> 生成任务卡草稿（模板 docs/process/task-card.md）。必须原文引用 FR 验收标准，列出白名单与禁止项。不要写实现代码。`

**③ 实现**：`依据已确认任务卡 <路径> 实现。只改白名单；先写测试；遵守 AGENTS.md 红线；发现设计缺陷时停止并报告。完成后列出改动文件与偏离项。`

**④ 起草 ADR**：`按 docs/adr/0000-template.md 起草 ADR，主题 <...>。必须包含 ≥2 个备选与否决理由、负面后果、可判定的复审触发条件、不变量合规表。状态设 Proposed，不要自行改 Accepted。`

**⑤ 文档审计**：`执行 docs/process/ai-workflow.md §9 审计：跑 python tools/check_docs.py，检查追踪矩阵覆盖率、ADR 状态、风险信号、反模式清单，输出偏离项与建议。不要修改任何文件。`

## 12. 流程度量

| 指标 | 目标 | 采集 |
| --- | --- | --- |
| 无任务卡的实现提交 | 0 | 评审 |
| 无 ADR 的 L2/L3 变更 | 0 | 里程碑审计 |
| `check_docs.py` 失败的提交 | 0 | pre-commit |
| 追踪矩阵覆盖率 | 100% | `check_docs.py` |
| 交接记录覆盖率 | 100% 会话 | 审计 |
| 代码改动未跑测试的提交 | 0 | `verify.py` |
| 未提交即二次升版 | 0 | `doc_version.py` |
