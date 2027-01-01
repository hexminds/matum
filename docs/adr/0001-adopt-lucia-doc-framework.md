---
title: ADR-0001 文档与治理框架移植自 lucia 项目
adr_id: ADR-0001
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0001 文档与治理框架移植自 lucia 项目

## 状态

Accepted（2026-11-15，funnyddq 指示"按 lucia 的项目架构和文档全面改造"）

## 背景

改造前，本项目文档集中在 `documents/`：

- `design/architecture.md`（1117 行）、`design/keywords.md`（593 行）、`design/design.md`、`design/memory.md`、`design/module-design-deprecated.md`；
- `implementation/*.md` 两份实现说明；
- 三份**手工维护**的 HTML 副本（`architecture.html`、`keywords.html`、`memory-implementation.html`）。

问题有四类，且都不是"写得不够多"：

1. **没有事实分层**：同一件事（如类型宽度）在 `architecture.md`、`design.md`、`keywords.md` 三处各写一遍，改一处就漂移一次。
2. **没有决策留痕**：为什么用 TAC 而不是 AST 直发、为什么不自研汇编器，只存在于某次会话与提交信息里。
3. **没有范围边界**：`design.md` 把"目标设计"与"当前实现"混在一份文档里（§1 与 §2），读者无法判断某特性是否已支持。
4. **没有机械门禁**：文档改动不校验、不与提交绑定，HTML 副本已实际漂移（`implementation/tac-ir-codegen.md` §7 自行承认"后续修改 .md 时需同步更新"）。

同期 lucia 与 tatum 已建立"受控文档 + ADR + 流程外置 + 运行时记录 + 门禁"的框架，并在两个仓库验证可行。

## 约束

- 必须保留既有文档路径与内容（历史提交可追溯，`AGENTS.md` 与代码注释里的引用不能失效）。
- 不得引入 Node/Python 之外的运行生态（`technology-selection.md` §5）。
- 改造必须一次性可验证：改完即能跑门禁，而不是"以后再补"。
- 不改变编译器行为。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 移植 lucia 机制：`01-charter`～`09-operations` + `adr/` + `plan/` + `process/` + `.ai/` + 门禁脚本，保留既有文件名与 `documents/` 目录 | 事实分层清晰、决策留痕、范围可判、门禁可机械验证；不打断既有引用 | 一次性新增约 20 份受控文档，维护成本上升 | **采纳** |
| B 完全按 lucia 重排：`documents/` 改名 `docs/`，既有文档改名为 `05-`/`06-` 编号文件 | 与 lucia 一字不差，跨仓库认知一致 | 打断所有引用、制造巨量重命名 diff、丢失单文件历史 | 否决：收益只是"看起来一样" |
| C 只补文档不建流程：写需求与设计说明，不加 ADR/门禁/任务卡 | 成本最低 | 一年后仍会漂移；等于重复改造前的状态 | 否决：解决不了 §背景 的四类问题 |

## 决策

采用方案 A，并拆成四条可执行边界：

1. `documents/` 下新增编号文档 `00-index`～`09-operations`（映射见 `index.md` §1.0），**不重命名既有文件**（ADR-0012）。
2. 一切决策进 `documents/adr/`，`Accepted` 才具备约束力；回溯性 ADR 明确标注"回溯自既有实现"。
3. 流程外置到 `documents/process/`（10 份），`AGENTS.md` 只做摘要与红线。
4. 运行时记录进 `.ai/`（任务卡、会话交接、缺陷台账），入库不忽略。

## 理由

- **漂移的根因是"同一事实多处写"而不是"文档少"**：lucia 的单一事实源表直接对应本项目 §背景 第 1 条。
- **决策留痕比文档篇幅更值钱**：本项目已有多个"被否决的方案又出现"的实例（AST 直发回潮、自研汇编器提议），ADR 是最低成本的拦截手段（§背景 第 2 条）。
- **"目标设计/当前实现"混写只能靠结构解决**：宪章 Non-goals + 双前端能力对照表（HLD §3）+ 追踪矩阵状态列，三者共同回答"到底实现了没有"。
- 方案 B 的收益是观感，代价是历史断裂；本项目 ADR 里已记录过一次因重排造成引用失效的教训（`implementation/tac-ir-codegen.md` 需同时改 md 与 html）。

## 后果

- **正面**：范围、需求、决策、状态、流程各有唯一出处；文档改动自动被门禁校验；新人/AI 会话有明确入口（`AGENTS.md` → `index.md` → `development-status.md` → 最新交接）。
- **负面**：受控文档从 7 份增至约 20 份，每次实质修改都要 `+0.1` 并单独提交；文档改动的操作步骤变多（`process/document-versioning.md` §4）。
- **中性 / 后续义务**：首次改造需一次性回填 12 条 ADR、27 条 FR/8 条 NFR 与追踪矩阵；此后新增需求必须先改需求文档。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-07 文档与实现一致 | 是 | 本 ADR 建立强制性一致检查（`check_docs.py`） |
| I-08 版本锁 | 是 | 由 `doc_version.py` + pre-commit 落地 |
| I-10 契约变更先有 ADR | 是 | 本 ADR 即为治理框架变更的授权记录 |
| I-11 需求可追踪 | 是 | 新增 `traceability.md` 覆盖 FR/NFR |
| 其他（I-01～I-06、I-09、I-12） | 否 | 不涉及编译管线与代码生成 |

## 复审触发条件

- 受控文档超过 35 份，或单次改造需要修改 10 份以上受控文档（说明分层过细）；
- `check_docs.py` 的误报率导致 `--no-verify` 被使用（说明规则与实际不匹配）；
- 项目出现第二名常规提交者，需要更细的权限分级。

## 关联

- 需求：NFR-07
- 文档：`charter.md` §6 §9、`index.md`、`process/change-control.md`、`ADR-0010`、`ADR-0012`
- 追踪矩阵：NFR-07 行
