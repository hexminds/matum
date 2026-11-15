---
title: ADR-0010 文档门禁用 Python 标准库脚本 + pre-commit
adr_id: ADR-0010
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: false
---

# ADR-0010 文档门禁用 Python 标准库脚本 + pre-commit

## 状态

Accepted（2026-11-15，随 ADR-0001 的治理框架落地）

## 背景

引入受控文档与版本锁（ADR-0001 / `process/document-versioning.md`）后，"文档写错"从此有机械可检的形态：frontmatter 缺字段、`doc_id` 重复、链接指向不存在的文件、ADR 编号断号、索引漏登记、`FR-xx` 引用不存在的需求、追踪矩阵漏行、正文改了版本没升。

这些检查如果靠人看，等于没有。必须在提交前自动跑，并且**失败即拒绝提交**。

## 约束

- 不得引入 Python 第三方包（`pyyaml`、`markdown` 都不允许），也不能要求 Node 生态。
- 必须能在没有网络、没有 `pip install` 的 Windows 上运行。
- 必须可自检（`--selftest`）：门禁本身出错时不能被误认为"文档没问题"。
- 必须与 PowerShell 构建脚本协作，不要求用户切换 shell。
- 版本锁必须与 git HEAD 比对，不能只看工作区。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A Python 标准库脚本（`tools/*.py`）+ `verify.ps1` + `.githooks/pre-commit` | 文本处理强；零依赖；易自检；跨平台 | 需要 Python（仅文档门禁需要） | **采纳** |
| B Node `.mjs` 脚本（同 lucia 的 `scripts/*.mjs`） | 与 lucia 完全一致；仓库已有 Node（生成测试报告） | 无 `package.json` 时需靠全局 Node；YAML 需手写解析（同 A）；团队更熟 Python 文本处理 | 否决（一致性收益小于额外运行时约束） |
| C PowerShell 脚本 | 与构建脚本同语言 | UTF-8 BOM/编码坑多（本仓库 PowerShell 强制 BOM 才能读中文）；正则与文件遍历冗长 | 否决 |
| D 只靠评审，不做机械门禁 | 零成本 | 已证明会漂移（HTML 副本即是证据） | 否决 |

## 决策

1. `tools/check_docs.py`：结构一致性（frontmatter、`doc_id` 唯一、状态合法、相对链接存在、ADR 编号连续且与索引一致、`00-index.md` 覆盖全部文档、`FR/NFR/ADR/T` 引用有效、追踪矩阵覆盖全部 FR/NFR）；带 `--selftest`。
2. `tools/doc_version.py`：对照 `git show HEAD:<path>` 判定"正文改动未升版""一次升两级""只升版未改内容"，并提供 `--bump`；新增文档要求 `version: 0.1`。
3. `verify.ps1`：统一入口，串联两个门禁 + 站点生成检查；`-DocsOnly` 时跳过构建与测试；检测到代码文件改动时拒绝 `-DocsOnly`。
4. `.githooks/pre-commit`：提交前跑 `verify.ps1 -Staged`；失败即拒绝；禁止 `--no-verify`（属红区）。

## 理由

- frontmatter 是"简化 YAML"（仅 `key: value` 与 `[a, b]` 列表），手写解析器 30 行足够，不值得引入 `pyyaml`。
- 版本锁只能靠 git 比对：工作区里的 `version` 本身无法判断"是否已经提交过"，`git show HEAD:path` 是唯一可靠基准。
- `--selftest` 是门禁可信度的前提：它构造临时目录并注入已知错误，验证每条规则真的会报错（否则一条写错的正则会静默放过所有问题）。
- 用 `verify.ps1` 做外壳，是因为构建与测试本来就在 PowerShell 里；让用户在同一个 shell 里跑完所有检查，比"再装一套 Node 工具链"现实。

## 后果

- **正面**：文档漂移从"靠自觉"变成"提交即拦"；规则可测（selftest）；门禁与构建解耦（`-DocsOnly` 让纯文档改动 2 秒内验证完）。
- **负面**：Python 成为文档工作的前置条件（缺失时只能跳过门禁，属于流程违规）；规则过严会误伤（例如合理的内联代码块被当成链接）；`--selftest` 本身需要维护，规则改动必须同步扩自检。
- **中性 / 后续义务**：新增文档必须同时改 `00-index.md`（否则覆盖率检查失败）；新增规则必须补 selftest 用例；`process/document-versioning.md` §5 维护"报错 → 修法"对照表。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-07 文档与实现一致 | 是 | 门禁是其执行手段 |
| I-08 版本锁 | 是 | `doc_version.py` 落地 |
| I-11 需求可追踪 | 是 | 覆盖率检查防止矩阵漏行 |
| I-10 契约变更先有 ADR | 是 | 引用校验防止悬空 ADR 编号 |
| 其他 | 否 | — |

## 复审触发条件

- 门禁单次运行超过 5 秒（说明需要缓存或分片）；
- 出现"合理写法被判违规"导致有人使用 `--no-verify`；
- 需要校验语义级一致性（如文档中的命令行与 `--help` 输出一致），当前只做结构校验。

## 关联

- 需求：NFR-07
- 文档：`process/document-versioning.md`、`process/ai-workflow.md` §7、`09-operations.md` §2、`AGENTS.md` §9
- 追踪矩阵：NFR-07 行
