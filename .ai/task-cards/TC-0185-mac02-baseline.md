---
card_id: TC-0185
title: MAC-02 固化 macOS 测试基线并对照 Windows 基线命令
level: L1
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-25, NFR-03]
related_adr: [ADR-0054]
related_task: []
---

# TC-0185 MAC-02 固化 macOS 测试基线并对照 Windows 基线命令

## 目标

按 `docs/plan/macos-hosted-target-plan.md` 的 `MAC-02` 切片，在不改任何用例、不新增 `skip`、不放宽断言的前提下，在本机 macOS 执行全量测试并把失败清单按套件归类写入 `docs/plan/status.md`（§2.1），同时写明 Windows 对照基线的复现命令，供后续 `MAC` 切片逐片对照「不倒退」。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-02`：「未改任何用例；产出可复现的 macOS 失败清单与 Windows 基线命令说明（写入 `status.md`）」。
- `docs/plan/macos-hosted-target-plan.md` §5 P0：「**MAC-02**：固化可复现基线：Windows 侧记录全量通过口径；macOS 侧记录当前失败套件归类（只记录、不改断言），后续每个切片对照不倒退。」
- `docs/plan/macos-hosted-target-plan.md` §2.2 失败归因表（按套件归类依据）。
- `docs/plan/status.md` 维护规则：运行数字只写实测值并注明日期；`status.md` ≤ 24 KB。

## 变更级别与理由

**L1**：只改文档（`docs/plan/status.md` 的基线小节）与 `.ai/` 记录，不改实现、不改测试用例与断言、不改公开契约；`ADR-0054` 已在 `TC-0184` 转 `Accepted`。

## 加载的上下文

- [x] `AGENTS.md` §5、§7、§13
- [x] `docs/plan/macos-hosted-target-plan.md` §2、§4、§5
- [x] `docs/plan/status.md`
- [x] `tools/test.py`、`tests/scripts/test_runner.py`

## 允许改动的文件（白名单）

- `docs/plan/status.md`（§1 指针条、§2 未验证面 macOS 行、新增 §2.1；与 `TC-0184` 同批共用本文件唯一一次 `+0.1`）
- `.ai/task-cards/TC-0185-mac02-baseline.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261227-12.md`、`.ai/sessions/INDEX.md`

## 明确禁止

- 不改 `tests/**`、`src/**`、`compiler/**`、`tools/**`（基线只记录，不修用例、不修实现）。
- 不新增 `skip`、不删用例、不放宽断言；不改 `results.json` / `report.html`。
- 不把 macOS 写成「已支持」；不引用未实测的数字。
- 未获授权不执行 `git add` / `git commit` / `git push`。

## 设计方案（五要素）

1. **改动点与文件**：`docs/plan/status.md` 新增 §2.1「macOS 测试基线（MAC-02 / TC-0185，2026-12-27 实测，未改任何用例）」，列出环境、命令、套件级通过/失败归类与归因索引、Windows 对照基线命令；§1 加一行指针条；§2 macOS 行同步。`.ai/` 记录卡与会话。
2. **技术取向**：只固化「可复现命令 + 实测结果 + 归类」三件事；失败清单按套件聚合（全绿 / 部分通过 / 0 通过是否属应），不逐用例抄写（逐用例输出由 `python3 tools/test.py` 现场可复现）；失败归因只引用既有计划表，不在基线里预测修复顺序。
3. **兼容性与影响面**：纯文档，无代码、产物、CLI、固定点影响；`status.md` 体积仍须 ≤ 24 KB（超限由 `TC-0184` 的归档动作配合解决，本卡不重复计一次升版）。
4. **被否决方案与理由**：
   - **方案 B：为 macOS 基线新建独立文档（如 `docs/plan/macos-baseline.md`）**——`MAC-02` 验收明确要求写入 `status.md`，且新增受控文档要登记索引与追踪矩阵，扩大范围。
   - **方案 C：在测试运行器里捕获 `Exec format error` 后继续跑完其余用例得到「完整」失败数**——会改变测试框架行为并影响 Windows 基线口径（`tests/scripts/test_runner.py` 属 `MAC-03`/`MAC-11` 范围）；`MAC-02` 明确「只记录、不改断言、不改用例」，先固化现状。
5. **验证方式与期望值来源**：红/绿即「改前无基线文档 / 改后基线可复现」；`python3 tools/test.py` 实测输出作为数字唯一来源；`python3 tools/verify.py --docs-only` 作为文档门禁；Windows 对照基线为已在 `status.md` §1（TC-0182 条）记录的命令与口径。

## 测试计划（先于实现填写）

- 无新增/修改用例（`MAC-02` 要求不改任何用例）。
- 取证命令：`python3 tools/test.py`（退出码应为 1，失败数与归类按实测记录）；`python3 tools/verify.py --docs-only`（退出码 0）。

## 验收

- [x] 未改任何用例/断言/`skip`
- [x] `python3 tools/test.py` 实跑并产出套件级归类（写入 `status.md` §2.1）
- [x] Windows 对照基线命令说明写入 `status.md` §2.1
- [x] `python3 tools/verify.py --docs-only` → `VERIFY OK（docs-only）`
- [x] 任务卡状态 `Done`，会话交接记录

## 需要同步的文档

- [x] `docs/plan/status.md`（§2.1，与 TC-0184 同批共用一次 `+0.1`）
- [x] `.ai/task-cards/INDEX.md`、`.ai/sessions/SESSION-20261227-12.md`、`.ai/sessions/INDEX.md`

## 实际改动 / 偏离项（完成后填写）

- **实际改动**：`docs/plan/status.md` 新增 §2.1（环境 / 命令 / 46 套件结果归类 / 归因索引 / Windows 对照基线命令）。
- **实测证据**：`python3 tools/test.py` → `Total: 323 | Passed: 246 | Failed: 77 | Wall: 30.3s`，`exit=1`；全绿 8 套件、部分通过 6 套件、0 通过 32 套件（30 套件首个 `run` 用例触发 `OSError: [Errno 8] Exec format error` 中止；`compiler_pkg` 0/20；`x64_os` 0/1）。
- **偏离项**：无（未改任何用例；`status.md` 只升一次版，与 `TC-0184` 同批）。
- **未验证面**：本机为 macOS，Windows 对照基线未在本轮重跑（引用 `status.md` §1 既有实测记录）；基线随 `MAC-03`～`MAC-11` 推进必然变化，届时按切片更新 §2.1。
- **提示音**：done
