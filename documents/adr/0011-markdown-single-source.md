---
title: ADR-0011 Markdown 为唯一文档来源，HTML 改为本地生成
adr_id: ADR-0011
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: false
---

# ADR-0011 Markdown 为唯一文档来源，HTML 改为本地生成

## 状态

Accepted（2026-11-15，治理改造的一部分）

## 背景

仓库里存在三份**手工维护**的 HTML 文档副本：`documents/design/architecture.html`（1470 行）、`documents/design/keywords.html`（1400 行）、`documents/implementation/memory-implementation.html`（311 行），另有 `documents/index.html` 作为入口页，链接同时指向 `.html` 与 `.md`。

问题已经在文档里写出来了：`implementation/tac-ir-codegen.md` §6 要求"修改 `architecture.md` 时同步更新 `architecture.html`"，§7 又把"html 为手工维护的展示版本，需同步更新"列为风险。也就是说，**同一份内容有两处权威，且已知道会漂移**。

## 约束

- 不得删除文档（历史价值），不得让读者误以为 HTML 是权威。
- 不得引入静态站点框架（MkDocs/Docusaurus，`04-tech-selection.md` §5）。
- 生成的 HTML 必须能离线打开（无 CDN、无外部字体）。
- 不允许出现"提交了生成物但与源不一致"的情况——要么不提交生成物，要么门禁校验。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A Markdown 唯一源 + `tools/gen_docs_site.py` 本地生成（产物 gitignore） | 单一事实源；零依赖；可离线看 | 每次看文档要跑一次脚本 | **采纳** |
| B 继续手工维护 HTML | 现状 | 已漂移，且成本随文档数线性增长 | 否决 |
| C 引入 MkDocs/Docusaurus | 美观、有搜索 | 引入 Node/Python 生态；违背 §5 白名单 | 否决 |
| D 生成 HTML 并入库存并由门禁校验一致性 | 打开即可看 | 生成物进仓库，diff 噪音大；门禁需重跑生成器 | 否决（当前规模不值） |

## 决策

1. `documents/**/*.md` 是唯一权威；`documents/**/*.html` 降级为 `Deprecated` 的历史副本，顶部加横幅说明"内容可能过时，以同名 `.md` 为准"，**不再维护**。
2. 新增 `tools/gen_docs_site.py`：把 `documents/**/*.md`（递归，含 `AGENTS.md` 与根 `README.md`）渲染到 `documents/site/`，生成带导航的静态页面；产物**不入库**（`.gitignore`）。
3. `documents/index.html` 保留为仓库内的入口页，但只链接 `.md` 与生成说明，不再链接历史 HTML 副本。
4. 渲染器只支持本项目实际用到的 Markdown 子集（标题、段落、列表、表格、围栏代码、行内代码、粗体、链接、引用块），遇到不支持的结构按字面输出，不静默吞内容。

## 理由

- 漂移的成本已经实际发生（architecture.md 改了 §2.1/§2.2/§7.0，html 靠人工同步），继续维护等于把"文档不准"制度化。
- 生成器 200 行左右即可覆盖本项目文档的子集，且可自检：`--check` 模式对比"重新渲染是否与已有产物一致"，用于本地开发。
- 产物 gitignore 是最省心的选择：仓库里只有一种权威，没有"生成物过期"的形态。

## 后果

- **正面**：只有一份内容需要维护；历史 HTML 仍在（可读旧版），但不再制造新的漂移；生成的站点可离线浏览，`documents/site/index.html` 有全文目录。
- **负面**：生成的页面没有搜索、没有样式打磨；渲染器只支持子集，复杂 Markdown（脚注、任务列表嵌套）会退化为字面文本；历史 HTML 仍会误导不看横幅的读者。
- **中性 / 后续义务**：新增 Markdown 结构时先扩渲染器并补 `--selftest` 样例；`00-index.md` 需标注三份 HTML 为 `Deprecated`。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-09 生成物不是事实源 | 是 | 本 ADR 直接落实该条 |
| I-07 文档与实现一致 | 是 | 消除双写漂移 |
| 其他 | 否 | — |

## 复审触发条件

- 文档需要搜索/版本切换（说明需要真正的站点框架，届时评估方案 C 并新开 ADR）；
- 渲染器需要支持的结构类型超过 5 种新增语法；
- 有人提交了对 `documents/**/*.html` 的实质修改（说明横幅没被看到，需要更强提示）。

## 关联

- 需求：NFR-07
- 文档：`00-index.md`、`process/document-versioning.md` §1（哪些文件受版本锁）、`09-operations.md` §2
- 追踪矩阵：NFR-07 行
