---
card_id: TC-0119
title: 修复 git 套件夹具非幂等导致同进程二次运行 commit 失败（BUG-021）
level: L1
status: Confirmed
owner: funnyddq
created: 2026-12-21T23:30:00+08:00
related_fr: []
related_adr: [ADR-0020]
related_task: []
---

# TC-0119 修复 git 套件夹具非幂等（BUG-021）

## 目标

修复 BUG-021：`tests/git/test.ps1` 的动态夹具每次运行都复用同一 `New-TestWorkDir`（`tests/_test_tmp/git-<PID>`）下的 `repo.git`，同进程第二次进入时 `git commit -m "fixture"` 命中 `nothing to commit` 并以 exit=1 抛错。夹具在创建 `$Repo` 前先清掉上次残留的仓库目录，使其对同 PID 二次运行幂等。

**本卡不做**：不改 `tests/scripts/test_runner.ps1` 的 `New-TestWorkDir` 语义（其它套件依赖目录持久/缓存语义）；不改 `verify.ps1` 的 `-Bootstrap` 判定口径；不处理 L2 全量套件 19 条既有差异（属 L2 功能对齐缺口，另见交接记录）。

## 授权

用户 `2026-12-21T23:29:10+08:00` 指令「继续修复」，承接 BUG-021（缺陷台账仅剩的 `Open` 条目），授权按建议修法开工。

## 依据

- `.ai/bug-log.md` BUG-021（Open，中；git 套件夹具非幂等，`verify.ps1 -Bootstrap` 的 L2 全量复验第二次 `git commit` 报错）。
- 复现：同一 PowerShell 进程连续调用两次 `tests/git/test.ps1`，第一次 8/8，第二次 `git commit failed (exit=1)`。
- 建议修法：`tests/git/test.ps1` 第 33 行 `New-Item ... $Repo` 之前先清理已存在的 `$Repo`。

## 允许改动的文件（白名单）

- `tests/git/test.ps1`（夹具清理 `$Repo`）
- `.ai/bug-log.md`（BUG-021 Open → Fixed、汇总表同步）
- `.ai/task-cards/TC-0119-*.md`（本卡）
- `.ai/sessions/SESSION-20261221-06.md`（本轮交接）

**禁止**：改 `tests/scripts/test_runner.ps1`、`verify.ps1`；削弱断言/减少用例；提交/推送（本轮未授权版本控制写）。

## 验收标准

- [x] 红阶段（修前）：同进程连跑两遍 git 套件，第一遍 8/8，第二遍抛 `git commit failed (exit=1)`。
- [x] 绿阶段（修后）：同进程连跑两遍 git 套件，两遍均 8/8；`.\test.ps1 -Category git -NoReport` → 8/8（exit=0）。
- [x] `.\verify.ps1` 全绿（C11 469/469 + 文档三项 0 error）。
- [x] `.\verify.ps1 -Bootstrap` 中 L2 全量复验的 git 套件 **8/8 PASS**（原失败点消失）；整条命令仍因 L2 既有 19 条非 git 失败（`ir_ssa` 14、`functions` 3、`basics/scope_token_lex` 1、`limits/test_many_symbols` 1）返回 `test-l2`，与本卡修复无关，已如实记录。
- [x] BUG-021 状态 `Open → Fixed`，汇总表同步。

## 完成记录

- **完成时间**：`2026-12-21T23:34:22+08:00`
- **改动**：`tests/git/test.ps1` 在 `New-Item ... $Repo` 前新增 `if (Test-Path -LiteralPath $Repo) { Remove-Item -LiteralPath $Repo -Recurse -Force }`（含 BUG-021 注释）。
- **验证**：同进程双跑 git 套件 8/8 + 8/8（修前第二遍 `git commit failed (exit=1)`）；`test.ps1 -Category git -NoReport` 8/8；`verify.ps1` VERIFY OK 469/469；`verify.ps1 -Bootstrap` 中 L2 git 8/8，但整体仍 `VERIFY FAILED：test-l2`（19 条既有 L2 差异，非本卡引入）。
- **未完成/遗留**：`verify.ps1 -Bootstrap` 要整体变绿还需解决 L2 全量 19 条既有差异或另行确立 L2 复验的判定口径；已超出 BUG-021 范围，未擅改门禁。
- **状态**：TC-0119 Confirmed（完成记录 Completed）；BUG-021 Fixed。未提交（本轮未授权版本控制写）。
