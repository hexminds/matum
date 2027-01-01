---
card_id: TC-0184
title: MAC-01 批准 ADR-0054 并统一 macOS x86_64 hosted 目标口径
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-20, NFR-03]
related_adr: [ADR-0054]
related_task: []
---

# TC-0184 MAC-01 批准 ADR-0054 并统一 macOS x86_64 hosted 目标口径

## 目标

按 `docs/plan/macos-hosted-target-plan.md` 的 `MAC-01` 切片，将 `ADR-0054`（macOS x86_64 作为一等 hosted 目标：Tatum Mach-O + Darwin 运行时）由 `Proposed` 转为 `Accepted`，并同步 `01-charter.md`、`03-requirements.md`、`07-traceability.md`、`09-operations.md`、`plan/risks.md`、`plan/status.md`、`00-index.md` 与 `adr/README.md`，使全仓对「macOS 是否支持」只有一种口径：**已立项、实施中、未落地前不得宣称可用**。本卡只做决策与文档，不改任何实现代码与测试用例。

> 授权依据：上一轮交接（`SESSION-20261227-11`）写明「`ADR-0054` 仍为 `Proposed`，待用户批准后按 `plan/macos-hosted-target-plan.md` 的 `MAC-01` 起实施」；用户本轮指令「继续开发」即对该路径的批准，据此转 `Accepted`。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-01` 验收判据：「ADR-0054 `Accepted`；文档门禁双绿；charter 与 operations 对『macOS 是否支持』不再自相矛盾」。
- `docs/plan/macos-hosted-target-plan.md` §1.4：「必须先有 `Accepted` 状态的 `ADR-0054` 才能改实现代码（`I-10`）」。
- `docs/01-charter.md` §5 `I-07` / `I-08` / `I-10`：未实现项不得写成既有能力；受控文档正文改动 `version` +0.1 同批提交；L2/L3 变更需 Accepted ADR。
- `docs/03-requirements.md` FR-20：「……macOS/Mach-O 不在范围」；NFR-03：「跨平台：Windows x64 与 Linux x86_64；……macOS/Mach-O 未实现」。
- `docs/09-operations.md` §1 环境表：「macOS | 不在 TC-0130 验收范围，尚未验证」。
- `docs/adr/README.md` §2 状态机：`Proposed → Accepted` 经用户批准。

## 变更级别与理由

**L2**：解除「macOS/Mach-O 不在范围」的范围性表述、改变宪章 §3.2 Non-goals 与需求 FR-20/NFR-03 的支持面口径，属公开契约与架构决策状态变更；按判不准取高一级处理。`ADR-0054` 即本卡的 Accepted ADR。

## 加载的上下文

- [x] `AGENTS.md`
- [x] `docs/plan/macos-hosted-target-plan.md`
- [x] `docs/adr/0054-macos-x86-64-hosted-target.md`
- [x] `docs/01-charter.md` §3、§5、§8
- [x] `docs/03-requirements.md` FR-20、NFR-03
- [x] `docs/07-traceability.md` FR-20、FR-30、NFR-03、GAP-01

## 允许改动的文件（白名单）

- `docs/adr/0054-macos-x86-64-hosted-target.md`
- `docs/adr/README.md`
- `docs/00-index.md`
- `docs/01-charter.md`
- `docs/03-requirements.md`
- `docs/07-traceability.md`
- `docs/09-operations.md`
- `docs/plan/risks.md`
- `docs/plan/status.md`
- `docs/plan/development-log.md`（仅在 `status.md` 触碰 24 KB 预算时归档旧快照）
- `.ai/task-cards/TC-0184-mac01-adr-0054-accepted-docs.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261227-12.md`、`.ai/sessions/INDEX.md`

## 明确禁止

- 不改 `src/**`、`compiler/**`、`tests/**`、`tools/**`、`CMakeLists.txt`、`CMakePresets.json`（`MAC-06` 起才动实现；`MAC-02` 另卡）。
- 不新增或修改不变量，不改 `AGENTS.md`，不删除任何受控文档。
- 不在任何文档中把 macOS 目标写成「已支持 / 已实现 / 已验证可用」（P-04 / I-07）。
- 不新增 `skip`、不改测试断言与测试结果。
- 未获授权不执行 `git add` / `git commit` / `git push`。

## 设计方案（五要素）

1. **改动点与文件**
   - `docs/adr/0054-macos-x86-64-hosted-target.md`：`status: Proposed → Accepted`、`version: 0.1 → 0.2`，状态行与文末追踪矩阵行同步。
   - `docs/adr/README.md`：ADR-0054 索引行状态改为 `Accepted（2026-12-27 用户批准，L2/L3；按 MAC-01/TC-0184 起实施）`。
   - `docs/00-index.md`：ADR-0054 行同步，`version` +0.1。
   - `docs/01-charter.md`：§3.1 范围加入 macOS x86_64 hosted 目标（实施中）；§3.2 Non-goals 移除 macOS/Mach-O（保留 32 位 x86、ARM）；§8 平台段统一为「已立项、实施中、未落地前不宣称可用」；`version` +0.1。
   - `docs/03-requirements.md`：FR-20 与 NFR-03 将「macOS/Mach-O 不在范围 / 未实现」改为「macOS x86_64 hosted 目标（ADR-0054，实施中，未落地前不宣称可用）」，关联列补 ADR-0054；`version` +0.1。
   - `docs/07-traceability.md`：FR-20、FR-30、NFR-03、GAP-01 行同步 ADR-0054 口径与状态；`version` +0.1。
   - `docs/09-operations.md`：§1 环境表 macOS 行改为「已立项（ADR-0054）实施中，尚未验证可用」；`version` +0.1。
   - `docs/plan/risks.md`：新增 `RISK-27`（macOS 切片期间支持面失真/波及既有平台）；`version` +0.1。
   - `docs/plan/status.md`：§2 未验证面 macOS 行同步；§1 增加 MAC-01 收口条目（仅文档门禁实测）；`version` +0.1。
   - `.ai/`：本卡、`SESSION-20261227-12` 与两份 INDEX 重建。
2. **技术取向**：纯决策记录与受控文档口径同步。口径统一为三态措辞「已立项（ADR-0054）/ 实施中（MAC 切片）/ 未落地前不得宣称可用」；只改与 macOS 支持面直接相关的句子，其余「macOS 未实现」类陈述（若仍为真）保持不动，遵循最小改动面；受控文档按版本锁逐篇 `--bump` 一次（+0.1），`last_reviewed` 由工具更新为当日。
3. **兼容性与影响面**
   - 仅文档；不改代码、生成物、CLI、测试与固定点，Windows/Linux 既有行为零变化。
   - 需求口径变化：FR-20 / NFR-03 的支持面从「不含 macOS」扩为「macOS x86_64 hosted 已立项实施中」；宪章 §3.2 从 Non-goals 移出 macOS/Mach-O，但未落地前仍按 P-04 标注未实现。
   - 其他仍写「macOS 未实现」的文档（`05-high-level-design.md`、`reference/toolchain-capabilities.md` 等）与新口径不矛盾（均为未落地状态），留待实现切片（MAC-07/13）同步，不扩大本卡白名单。
   - 文档预算：`status.md` 接近 24 KB 上限，新增条目后复测；超限则将最旧快照归档至 `development-log.md`。
4. **被否决方案与理由**
   - **方案 B：不改 ADR 状态，先开平台层代码任务卡**——违反 `plan` §1.4 与 `I-10`（未获 Accepted ADR 改实现属违规），且支持面口径继续自相矛盾。
   - **方案 C：直接把 macOS 写进支持矩阵为「已支持」**——违反 P-04 / I-07（未实现不得写成既有能力），并与 macOS 实测基线（执行类套件失败）矛盾。
   - **方案 D：只改 ADR 状态，不动 charter/requirements**——不满足 `MAC-01` 验收「charter 与 operations 不再自相矛盾」，且宪章 §3.2 会把已批准目标继续列为 Non-goal。
5. **验证方式与期望值来源**
   - 红阶段（改前）：`ADR-0054` 为 `Proposed`，`docs/01-charter.md` §3.2 列 macOS/Mach-O 为 Non-goal，`docs/09-operations.md` §1 写「不在 TC-0130 验收范围」——三者与「继续路线 A」互相矛盾（`grep` 原文可证）。
   - 绿阶段（改后）：`grep` 显示 ADR-0054 `status: Accepted`、`01-charter.md` §3.2 不再列 macOS、`09-operations.md` 不再写「不在验收范围」；全部受控文档口径一致（无「macOS 不在范围」类表述）。
   - 文档门禁：`python3 tools/verify.py --docs-only` → `VERIFY OK（docs-only）`（`check_docs` 0 error、`doc_version` 0 error、`gen_ai_index` OK、`check_context_budget` ok、`gen_docs_site --check` 0 error）。
   - 期望值来源：各工具自身退出码与输出；不引用运行数字快照。

## 测试计划（先于实现填写）

- 无代码与用例改动（纯文档/决策记录）；回归守卫为文档门禁与 `grep` 口径检查（见上）。
- 红阶段命令：`grep -n "status: Proposed" docs/adr/0054-*.md`、`grep -n "macOS" docs/01-charter.md docs/09-operations.md`（改前输出旧口径）。
- 绿阶段命令：`python3 tools/verify.py --docs-only`（exit 0）与上述 `grep`（新口径）。

## 验收

- [x] 红阶段：记录改前 ADR 状态与三处矛盾口径
- [x] `ADR-0054` 转 `Accepted` 并 `+0.1`；charter/requirements/operations/risks/status/index/traceability 同步
- [x] `python3 tools/verify.py --docs-only` → `VERIFY OK（docs-only）`
- [x] 受控文档逐篇 `--bump`（各 +0.1，一次提交）
- [x] `python3 tools/gen_ai_index.py` 已更新索引
- [x] 任务卡状态更新为 `Done` 并补「实际改动 / 偏离项」
- [x] 未验证面如实记录（本卡不含实现与测试运行）

## 需要同步的文档

- [x] `docs/adr/0054-macos-x86-64-hosted-target.md`、`docs/adr/README.md`、`docs/00-index.md`
- [x] `docs/01-charter.md`、`docs/03-requirements.md`、`docs/07-traceability.md`、`docs/09-operations.md`
- [x] `docs/plan/risks.md`、`docs/plan/status.md`
- [x] `.ai/task-cards/INDEX.md`、`.ai/sessions/SESSION-20261227-12.md`、`.ai/sessions/INDEX.md`

## 实际改动 / 偏离项（完成后填写）

- **实际改动**：见会话 `SESSION-20261227-12` 与 `git diff --stat`（ADR-0054 `Accepted` + 7 篇受控文档口径同步 + RISK-27）。
- **红阶段证据（改前）**：`ADR-0054` frontmatter `status: Proposed`；`01-charter.md` §3.2 列「32 位 x86、macOS/Mach-O、ARM 后端」为 Non-goal；`09-operations.md` §1 macOS 行「不在 TC-0130 验收范围，尚未验证」。
- **绿阶段证据（改后）**：`python3 tools/verify.py --docs-only` → `VERIFY OK（docs-only）`（exit 0）；`grep` 复核旧口径 0 处。
- **偏离项**：无。
- **未验证面**：macOS 目标实现与执行类测试不在本卡范围（`MAC-02` 起逐片推进）；本卡不改变 macOS 上测试基线。
- **提示音**：done
