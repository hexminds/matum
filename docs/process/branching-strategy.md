---
title: Matum 分支与提交策略
doc_id: BRANCHING
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 分支与提交策略

> 权威依据：`AGENTS.md` §11、`ai-workflow.md` §8、`document-versioning.md`。本文件只补充分支与提交的边界。

## 1. 当前仓库事实

| 项 | 现状 |
| --- | --- |
| 远端 | **已配置**（`origin`: `https://github.com/hexminds/matum.git`） |
| 主分支 | `master`（唯一默认分支） |
| CI | **已启用**（`.github/workflows/ci.yml`；说明见 `operations.md` §5） |
| 门禁 | 本地：`python tools/verify.py` + `.githooks/pre-commit`；远端：GitHub Actions CI |
| 合并权限 | 单人维护；合并主分支属红区动作（`AGENTS.md` §4） |

**当前口径**：虽已启用远端与 CI，目前仍为单人维护期，「提交前必跑 `verify.py`」依旧是本地第一道强制关卡；开放社区前再补齐分支保护、`CODEOWNERS` 与 PR/Issue 模板。

## 2. 分支命名

| 前缀 | 用途 | 命名 | 示例 |
| --- | --- | --- | --- |
| `feat/` | 新功能 | `feat/T-xx-slug` | `feat/T-09-require-modules` |
| `fix/` | 缺陷修复 | `fix/BUG-nnn-slug` | `fix/BUG-001-clean-wildcard` |
| `docs/` | 文档改动 | `docs/TC-nnnn-slug` | `docs/TC-0001-governance` |

规则：一律从最新 `master` 拉取；短命（合并即删）；一张任务卡一个分支；分支名带编号以便与提交、任务卡对应。

**单人维护期的例外**：允许在 `master` 上直接改动，但必须满足：一次提交对应一张任务卡、提交前 `verify.py` 通过、不 force push、不跳过 hook。引入第二名提交者时立即启用分支 + PR（`operations.md` §5）。

## 3. PR 要求（启用远端后生效）

| 项 | 要求 |
| --- | --- |
| 关联编号 | 标题/正文含任务卡与 FR/ADR/T |
| 提交信息 | `<type>(<scope>): <ANCHOR> <subject>`（英文，锚点紧跟冒号后） |
| 门禁 | `verify.py` 全绿 |
| 版本锁 | 受控文档升版对应独立提交，PR 内不得连升两级 |
| 粒度 | 一卡一提交；跨模块拆卡 |
| 合并 | 禁止 force push、禁止删除主分支 |

## 4. 提交粒度与格式

| 规则 | 依据 |
| --- | --- |
| 一张任务卡一次提交 | `ai-workflow.md` §6 |
| 受控文档升版单独一次提交 | I-08 |
| 只改白名单内文件 | `ai-workflow.md` §5 |
| 提交信息带可追溯 ID | `AGENTS.md` §14 |
| 不得 `--no-verify` | `AGENTS.md` §5 红线 |

提交信息示例：

```
feat(ir): 支持结构体按值返回的 sret 落位 [FR-10 / ADR-0003 / T-05]

- irgen 生成隐藏 sret 指针槽
- x64_ir 在调用前压入缓冲区地址
- tests/class 新增 by-value-return 用例
```

## 5. 版本锁与分支协作

受控文档 `version` 与 git HEAD 绑定。冲突时**不得简单选一边**：

| 场景 | 处理 |
| --- | --- |
| rebase 到 master | 以 master HEAD 版本为基准，把本分支修改重应用到 `HEAD + 0.1`，再 `--bump` + `verify` + 单独提交 |
| cherry-pick | 按目标分支 HEAD 重算 `+0.1`，禁止照搬原版本号 |
| 多分支并行 | 同一受控文档尽量不在多分支同时升版 |
| 冲突解决 | 保留正文修改；版本号以目标分支 HEAD 为准重算 |
| 回滚 | `git revert` 让版本继续前进，不篡改历史 |

## 6. Hotfix

依据 `change-control.md` §7。分支用 `fix/BUG-nnn-slug`；允许先提交，24 小时内补办任务卡、影响面、ADR（若需）、文档同步、用例与交接记录。
