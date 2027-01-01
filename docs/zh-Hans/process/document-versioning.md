---
title: Matum 文档版本与提交锁规范
doc_id: DOC-VERSION
version: 0.7
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 文档版本与提交锁（Document Version Lock）

**权威依据**：`charter.md` I-08、ADR-0010。本文件是"版本号怎么升、什么时候必须提交"的唯一出处。

> **一句话规则**：文档 `version` 升一次 → 内容改完 → `git commit` → 才允许再升下一次。

## 1. 适用范围

| 范围 | 受版本锁 | 说明 |
| --- | --- | --- |
| `docs/**/*.md`（含 ADR、计划、流程、参考，不含 `docs/zh-Hans/`） | ✅ | 必须带 frontmatter `version`；所有新增受控文档默认以英文为唯一事实源（存量历史中文文档不动） |
| `docs/zh-Hans/**/*.md`（中文译文镜像） | ❌ | 豁免版本锁；中英文 `doc_id`/`adr_id` 统一以英文为准，只改中文译文无需升版，直接对齐英文源的 `version` 与 `last_reviewed` |
| `AGENTS.md` | ✅ | 同 `docs/**` |
| `.ai/sessions/*`、`tracking/task-cards/*`、`tracking/bug-log.md` | ❌ | 靠文件名与提交历史追溯 |
| 根 `README.md`、`CONTRIBUTING.md`、`CHANGELOG.md`、`docs/index.html` | ❌ | 派生摘要/入口，受同步约束但不承载契约 |
| `tools/*`、`src/*`、`tests/*` | ❌ | 由 git 与 `development-status.md` 管理 |
| `docs/**/*.html`（历史副本） | ❌ | 已 `Deprecated`，不维护（ADR-0011） |

新增受控文档必须从 `version: 0.1` 起。

## 2. 版本号规则

- 格式 `major.minor`：`0.1 → 0.2`；`major` 保留给里程碑级重写。
- **每次实质修改恰好 +0.1**，同时更新 `last_reviewed`（`--bump` 自动完成）。
- 禁止回退、禁止跳号、禁止手工把 `0.1` 改成 `0.3`。
- `version` 是契约状态，不是"改动重要程度"评分——改一句话也要升。
- **区分文档修订锁与产品 SemVer**：受控文档 `version`（`0.1 → 0.2`）是提交修订锁；编译器/工具链产品发布版本由仓库根 `CMakeLists.txt`（`project(matumc VERSION 0.1.0)`）与 `CHANGELOG.md` 按 SemVer（`MAJOR.MINOR.PATCH`）管理，与文档修订锁各自独立。

## 3. 状态机

```
   clean(工作区版本 == HEAD 版本)
        │  python tools/doc_version.py --bump <files...>
        ▼
   pending(版本 = HEAD + 0.1，仅工作区)
        │  改正文 → python tools/verify.py → git add → git commit
        └──────────────────────────────────────────▶ clean
```

- `clean`：只有此时允许 `--bump`。
- `pending`：`--bump` 会拒绝并列出待提交文件。
- 连升两级（HEAD `0.1`、工作区 `0.3`）无论是否用 `--bump`，`--check` 与 pre-commit 都会报错。
- 新增文档（HEAD 无记录）不占 `pending` 名额，可与其它文档的 `+0.1` 同批提交。

## 4. 标准操作 SOP

```powershell
# 0. 确认 clean
python tools/doc_version.py --check

# 1. 一次性升级本轮要改的所有受控文档（一次提交只调用一次）
python tools/doc_version.py --bump docs/requirements.md docs/traceability.md

# 2. 修改正文；新增文档手工写 version: 0.1

# 3. 校验（文档一致性 + 版本跃迁 + 站点）
python tools/verify.py --docs-only

# 4. 提交（pre-commit 自动再跑一遍）
git add -A
git commit -m "docs(req): <简述> [FR-xx / ADR-NNNN / T-xx]"
```

## 5. 报错与修法对照

| 报错 | 含义 | 修法 |
| --- | --- | --- |
| `存在未提交的版本升级` | 处于 `pending` 又调 `--bump` | 先完成并提交本轮，再开新一轮 |
| `连续升级版本而未提交` | HEAD 与工作区差 ≥ 2 级 | 把中间版本单独提交；或从 `git show HEAD:path` 恢复后重做 |
| `文档内容已变更但未升级版本` | 改了正文没升版 | `--bump <file>` 后重新 `git add` |
| `内容未变却改动了版本` | 只改版本号 | 补正文修改，或把版本改回 HEAD 值 |
| `新增受控文档的初始版本必须为 0.1` | 新文件带了别的版本 | 改为 `0.1` |
| `仓库尚无提交，版本锁无法比对 HEAD` | 无基线 | 先做一次基线提交 |

## 6. 边界与例外

- **批量 `Draft → Accepted`**：状态变更也算实质修改，需单独 `+0.1` 并单独提交。
- **Hotfix**：允许先提交修复，但受控文档仍遵守版本锁；补办同步时开新一轮 `+0.1`。
- **rebase / merge 冲突**：不得简单选一边。以目标分支 HEAD 为基准，把本分支修改重应用到 `HEAD + 0.1`，并在交接记录说明。
- **纯文档改动**：跳过构建与测试（`tdd-policy.md` §5），但 `check_docs.py` 与版本锁**不豁免**。
- **回滚**：用 `git revert` 让版本继续 `+0.1` 前进，不篡改历史让版本倒退。

## 7. 与变更控制的关系

`change-control.md` §5 的同步顺序末尾是"提交"。本规范把这一步变成**强制闸门**：L2/L3 的 ADR → 需求 → 设计 → 追踪 → 计划 → status 整条链，必须在同一次 `--bump` 批次内完成，然后一次提交收口。
