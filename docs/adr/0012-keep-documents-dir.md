---
title: ADR-0012 保留 documents/ 目录与既有文档路径
adr_id: ADR-0012
version: 0.3
status: Superseded
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0012 保留 documents/ 目录与既有文档路径

## 状态

**Superseded（2026-12-20），由用户指令「把 `documents/` 更名为 `docs/`」取代。** 原为 Accepted（2026-11-15，随 ADR-0001 的治理框架落地）。

本 ADR 曾否决方案 B「全量重命名 `documents/` → `docs/`」；2026-12-20 该方案被采纳执行，目录已更名为 `docs/`。正文中的 `documents/` 引用保留为历史对照，不再描述当前目录结构。

## 背景

lucia 的文档根目录叫 `docs/`，文件按 `index.md` ～ `operations.md` 编号命名；本项目叫 `documents/`，既有文件是 `design/architecture.md`、`design/keywords.md`、`design/design.md`、`design/memory.md`、`design/module-design-deprecated.md`、`implementation/*.md`。

"按 lucia 全面改造"有两种读法：把目录与文件名都改成 lucia 的样子，或只移植机制。前者会产生一次涉及全部文档的重命名，并打断：`AGENTS.md` 的引用、代码注释里的路径、历史提交的可追溯性、`documents/index.html` 的链接。

## 约束

- 不删除、不改写既有文档内容（除了补 frontmatter 与失效说明）。
- 必须让读者能"按 lucia 的编号心智模型"找到对应文档（01–09）。
- 不得制造两套目录（例如同时存在 `docs/` 与 `documents/`）。
- 单次改造必须可 review 的规模内完成。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 保留 `documents/` 与既有文件名，新增编号文档做映射 | 历史与引用不断；认知可用映射表补齐 | 目录名与 lucia 不同，需要一张对照表 | **采纳** |
| B 全量重命名：`documents/` → `docs/`，既有文档并入 `05-`/`06-` | 与 lucia 完全一致 | 巨量重命名 diff；丢失单文件历史；引用全断；中文文件名如何编号无共识 | 否决 |
| C 双目录并存（`docs/` 放新文档，`documents/` 放旧文档） | 不改旧文件 | 两个文档根，读者不知道去哪找；违反"单一事实源"精神 | 否决 |

## 决策

1. 文档根目录保持 `documents/`；
2. 新增编号文档：`documents/index.md` ～ `documents/operations.md`；
3. 新增子目录：`documents/adr/`、`documents/plan/`、`documents/process/`、`documents/reference/`；
4. 既有 `design/`、`implementation/` 保持路径不变，在 `index.md` §1.0 给出"编号 → 实际文件"映射（例如 `06` → `design/architecture.md` + `design/design.md` + …）；
5. 未来新增设计文档仍放 `design/`；`05/06` 只做高层与契约索引，不复制细节正文。

## 理由

- 一 file 一历史：`design/architecture.md` 已有 1117 行与多轮提交历史，重命名为 `low-level-design.md` 会让 `git log --follow` 之外的追溯变难，也让已经写在代码注释里的路径引用失效。
- lucia 的编号体系价值在于"心智模型"（01 宪章、03 需求、05/06 设计、07 追踪），而不是字符串。映射表足以提供该心智模型。
- 中文文件名 `module-design-deprecated.md` 若编号化，需要决定它在 06 中的位置与拆分方式——这是内容决策，不该混在"目录重命名"里做。

## 后果

- **正面**：改造 diff 集中在新增文件，review 成本低；历史引用全部有效；编号映射表让跨仓库沟通仍然顺滑。
- **负面**：两个仓库的目录名不一致，新人（或 AI 会话）需要先读 `index.md` §1.0；`06` 对应多份文件，"低层设计"不是单一入口；`documents/` 与 lucia 的 `docs/` 在搜索时容易漏。
- **中性 / 后续义务**：`index.md` 必须保持映射表准确；新增设计文档要同时在 `index.md` 登记；若将来要统一目录名，应作为独立 L3 变更并一次性完成。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-07 文档与实现一致 | 是 | 映射表避免"文档存在但找不到" |
| 其他 | 否 | 不涉及代码、语言行为与编译管线 |

## 复审触发条件

- 文档数量超过 40 份，映射表维护成本超过重命名成本；
- 出现跨仓库共享文档的需求（届时目录一致性收益上升）；
- 需要按编号自动生成目录/站点（当前生成器已按路径处理，不依赖编号）。

## 关联

- 需求：NFR-07
- 文档：`index.md` §1.0、`charter.md` §6、ADR-0001、ADR-0011
- 追踪矩阵：NFR-07 行
