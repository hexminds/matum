---
card_id: TC-0199
title: MAC-14 收口复验与两平台口径记录（含 ADR-0054 决策 6 冲突裁定）
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-20, NFR-03]
related_adr: [ADR-0054]
related_task: [T-06]
---

# TC-0199 MAC-14 收口复验与两平台口径记录

## 目标

按 `docs/plan/macos-hosted-target-plan.md` §4 `MAC-14` 与 §5 P4，对 macOS 宿主执行收口复验并记录两平台实测口径与仍未验证面。基线实测发现 `--bootstrap` 的 C11 全量、L2 12 模块固定点全绿，但 L2 编译器全量复验有 60 条已知 L2 宿主缺口，导致 `verify.py --bootstrap` 输出 `VERIFY FAILED`，未达计划/ADR-0054 决策 6 的 `VERIFY OK`。**用户已裁定路线 A**：保持 ADR-0054 决策 6 与 `verify.py` 门禁不变，本卡只做复验记录与缺口登记（`BUG-083`），60 条 L2 宿主缺口另立 L2/L3 清零任务卡逐条修复后再复验 `VERIFY OK`。不得放宽测试、不新增 skip、不修改判据。

## 依据（原文引用）

- `docs/03-requirements.md` FR-20：「macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受：Tatum `macho64` + Darwin 运行时），按 `plan/macos-hosted-target-plan.md` 的 `MAC` 切片实施中，未落地前不宣称可用」
- `docs/03-requirements.md` NFR-03：「macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受），实施中、未落地前不宣称可用」
- `docs/plan/macos-hosted-target-plan.md` §4 MAC-14 行：「收口复验与交接记录（`.ai/sessions/`、`plan/status.md` 实测数字）」；验收判据：「`python3 tools/verify.py --bootstrap` 在 macOS 输出 `VERIFY OK`；Windows 全量基线不下降；`plan/status.md` 记录两平台实测口径」
- `docs/plan/macos-hosted-target-plan.md` §6 验收标准 2：「macOS：`python3 tools/verify.py --bootstrap` 输出 `VERIFY OK`（文档/协作门禁 + C11 全量 + L2 12 模块固定点 + L2 全量 0 Failed 复验）。」
- `docs/adr/0054-macos-x86-64-hosted-target.md`（Accepted）决策 6：「**双前端**：`compiler/src/main.mtm` 与 `codegen_x64.mtm` 增加按宿主选择 Darwin 目标的分支；L2 12 模块固定点与 `tools/verify.py --bootstrap` 在 macOS 上必须全绿。」
- `docs/adr/0054-macos-x86-64-hosted-target.md` 复审触发条件：「首次在 macOS 上执行 `python3 tools/test.py --compiler build/debug/matumc` 出现任何失败且回归到 `MAC-07`/`MAC-11` 范围外无法归因」「`tools/verify.py --bootstrap` 在 macOS 上连续两次固定点不一致（12 模块 SHA-256 漂移）」——当前固定点一致，**未触发 ADR 自动复审条款**，但决策 6 的 `VERIFY OK` 判据未达成。

## 基线实测（2026-12-28T17:13:56+0800，改前）

命令：`python3 tools/verify.py --bootstrap`（本机 macOS 11.7.11，Python 3.10，6 workers）

| 阶段 | 结果 |
| --- | --- |
| 文档/协作门禁 | `check_docs` 0 error、`doc_version` 0 error（106 份）、索引一致、`context-budget ok`、`docs_site` 0 error |
| Release 构建 | 通过 |
| C11 全量（47 套件） | **760 PASS / 0 FAIL**（Wall 162.5s） |
| L2 12 模块固定点 | `L2 BOOTSTRAP FIXED-POINT OK`（Stage2==Stage3 SHA-256 `180C905B08800332B7898101942A69932793247B4BBF84D00A201CD8F27ADCF8`） |
| L2 编译器全量复验（0 Failed 门禁） | **542 PASS / 60 FAIL**（602 例，Wall 111.6s）→ `VERIFY FAILED：L2 编译器全量复验失败` |

60 条失败按套件归类（与 MAC-11 登记的 539/60 基线相比，总数 +3 为 MAC-12 新增 `hosted_smoke` 3/3 全通过，失败数未变）：
`registry` 8、`abi` 8、`rom8086` 9、`git` 7、`extern_let` 6、`fetch` 5、`checksum` 4、`l2_tmp_isolation` 3、`freestanding` 2、`os_primitives` 2、`asm` 1、`compiler_pkg` 1、`defer` 1、`multimod` 1、`stack_phase` 1、`x64_os` 1（合计 60）。

根因均为 L2 编译器自身宿主差异（沿用 Win64 MASM 模型与 `cmd`/`\`、`.exe` 路径、Win32 垫片空桩、部分 C11 特性未覆盖），非 C11 前端回归；按 `AGENTS.md` 红线 2 不得以 skip/放宽断言换取通过。

## 裁定结果与后续拆分

- 现状：`verify.py --bootstrap` 在 macOS 未达 `VERIFY OK`；ADR-0054 决策 6 与 `macos-hosted-target-plan.md` §4/§6 的判据要求全绿。
- **用户裁定（2026-12-28）：路线 A**——保持 ADR-0054 决策 6 与 `verify.py` 门禁不变，不修订判据；本卡只完成 MAC-14 的复验记录与缺口登记，60 条 L2 宿主缺口另立 L2/L3 清零任务卡逐条修复，全部清零后复跑 `python3 tools/verify.py --bootstrap` 达 `VERIFY OK` 才算 MAC-14 终态达成。本卡状态记为复验记录完成，终态判据保持 `attention`（待清零卡）。
- 缺口按根因建议拆分为后续任务卡（仅为建议，不属本卡范围，精确清单见 `BUG-083`）：① L2 包管理/工具链 Windows 路径与命令 27 条（`checksum`/`fetch`/`git`/`registry`/`l2_tmp_isolation`）；② L2 沿用 Win64 MASM 代码生成模型 27 条（`abi`/`extern_let`/`freestanding`/`rom8086`/`x64_os`/`multimod`）；③ L2 垫片/运行时与 IR 标记差异 5 条（`compiler_pkg`/`defer`/`stack_phase`/`os_primitives`）；④ L2 内联汇编实现差异 1 条（`asm`）。实际拆分以清零卡五要素方案为准。

## 变更级别与理由

**L1**：只做复验、缺口登记与文档/交接同步，不改编译器/测试/门禁判定与 ADR 决策。后续 L2 宿主缺口清零属 **L2/L3**，须另开任务卡与技术前置（必要时 ADR），不在本卡白名单内。

## 加载的上下文

- [x] AGENTS.md（§1、§2、§3、§5、§12）
- [x] docs/00-index.md
- [x] docs/03-requirements.md（FR-20 / NFR-03）
- [x] docs/adr/0054-macos-x86-64-hosted-target.md（决策 6、复审触发条件）
- [x] docs/plan/macos-hosted-target-plan.md（§4 MAC-14、§5 P4、§6）
- [x] docs/plan/status.md、docs/plan/risks.md
- [x] docs/process/change-control.md、task-card.md、definition-of-ready.md、tdd-policy.md、document-versioning.md
- [x] tools/verify.py（§bootstrap 分支）

## 允许改动的文件（白名单）

- `docs/plan/status.md`（+0.1，MAC-14 复验快照、两平台口径与 60 条 L2 缺口登记）
- `docs/07-traceability.md`（+0.1，FR-20 / NFR-03 补 `--bootstrap` 当前状态映射）
- `.ai/bug-log.md`（新增 `BUG-083` 汇总 L2 宿主缺口及汇总行）
- `.ai/task-cards/TC-0199-mac14-closeout-verification.md`
- `.ai/sessions/SESSION-20261228-11.md`（及两个 `INDEX.md`、`docs/site/` 生成物）

**明确不在白名单**：`docs/adr/0054-macos-x86-64-hosted-target.md`、`docs/plan/macos-hosted-target-plan.md`、`docs/09-operations.md`、`tools/verify.py`、`tools/test.py`、`src/`、`compiler/`、`tests/`。

## 明确禁止

- 不得修改 `tools/verify.py`、`tools/test.py` 或任何测试断言以绕过 L2 全量 0 Failed 门禁（红线 2、7）。
- 不得新增 `skip`、放宽断言、手改 `results.json`。
- 不得在未获明确批准时改动 `docs/adr/0054-macos-x86-64-hosted-target.md` 的决策 6 或新开 ADR 修订它。
- 不得 `git commit` / `git push` / 建分支（须用户单独授权）。
- 不得编辑 `tatum` 等兄弟仓（红线 11）。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：`docs/plan/status.md` 插入 MAC-14 实测快照（C11 760/0、L2 固定点一致、L2 复验 542/60 与两平台口径）；`docs/07-traceability.md` FR-20 / NFR-03 行补 `--bootstrap` 当前状态与 `BUG-083` 映射；`.ai/bug-log.md` 新增 `BUG-083` 汇总 60 条 L2 宿主缺口（按套件/用例/根因类登记，状态 `Open`）；`.ai/sessions/SESSION-20261228-11.md` 交接记录与后续清零卡建议。
2. **技术取向**：纯文档与交接收口，复用既有 `tools/verify.py --bootstrap` 判定链，不新增工具、门禁豁免或判据修订；60 条失败以「套件 + 用例 + 根因类」写入 `BUG-083`，作为后续 L2 清零卡逐条消项的唯一清单。
3. **兼容性与影响面**：C11 全量 760/0、L2 固定点 SHA-256、Windows/Linux 分支均零改动；ADR-0054 决策 6 与 `macos-hosted-target-plan.md` §4/§6 判据保持原样；FR-20/NFR-03 仍为「实施中，未落地前不宣称可用」；`verify.py --bootstrap` 在 macOS 仍如实返回失败（不掩盖缺口），待 L2 清零卡完成后复验。
4. **被否决方案与理由**：① 否决「在 `verify.py` 的 macOS 分支跳过 L2 全量 0 Failed 复验」——违反红线 2/7 与 ADR-0054 决策 7；② 否决「把 60 条失败当作测试写错批量改期望」——根因在 L2 编译器宿主能力，属真实缺口；③ 否决「修订 ADR-0054 决策 6 降低判据」——用户已裁定路线 A，保持原判据；④ 否决「顺手在本卡修 60 条」——跨模块 L2/L3 工程，远超 MAC-14 L1 收口范围（红线 4）。
5. **验证方式与期望值来源**：`python3 tools/verify.py --bootstrap` 复核 C11 全量 0 FAIL + L2 固定点一致 + L2 复验 60 FAIL（与基线逐条一致，不新增失败）；`python3 tools/check_docs.py` 与 `python3 tools/doc_version.py --check` 双绿；`gen_ai_index.py` 与 `gen_docs_site.py` 通过。期望值来源：`macos-hosted-target-plan.md` §4/§6、ADR-0054 决策 6 与本次实测基线。Windows 全量基线本机不可实跑，按既有 CI/Windows 记录引用并登记覆盖缺口。

## 测试计划（先于实现填写）

- 新增 / 修改的用例：无（本卡不改测试与代码）。
- 红阶段命令与预期失败：`python3 tools/verify.py --bootstrap` → 已实测 `VERIFY FAILED：L2 编译器全量复验失败`（542 PASS / 60 FAIL）。
- 绿阶段定义：依裁定路线确定——路线 B 以「复验结果与基线逐条一致 + 文档门禁双绿」为收口；路线 A 以「`VERIFY OK`」为收口。

## 验收

- [x] 用户裁定路线 A（2026-12-28）
- [x] 复验命令与实测数字已记录（`python3 tools/verify.py --bootstrap` → exit 1；C11 760/0、L2 固定点 OK、L2 542/60；60 条清单见 `BUG-083`）
- [x] 两平台口径与仍未验证面已写入 `docs/plan/status.md` 与交接记录；`BUG-083` 已登记
- [x] 文档门禁双绿、索引与站点已重建
- [x] 提示音：done → attention（本卡复验记录完成；MAC-14 终态判据 `VERIFY OK` 待 L2 宿主缺口清零后复验）
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `docs/plan/status.md`（+0.1）
- [ ] `docs/07-traceability.md`（+0.1）
- [ ] `.ai/bug-log.md`（`BUG-083`）
- [ ] `.ai/sessions/SESSION-20261228-11.md`

## 实际改动 / 偏离项（完成后填写）

- **改动文件**：`docs/plan/status.md` 0.184、`docs/07-traceability.md` 0.100、`.ai/bug-log.md`（`BUG-083`）、本卡、`.ai/sessions/SESSION-20261228-11.md`，以及两个 `INDEX.md` 与 `docs/site/` 生成物。
- **复验证据**：`python3 tools/verify.py --bootstrap` → 文档门禁全过、Release 构建通过、C11 全量 760/0（Wall 162.5s）、L2 固定点 OK（SHA-256 `180C905B...ADCF8`）、L2 全量复验 542/60（602 例，Wall 111.6s）→ `VERIFY FAILED`；60 条逐条清单与四类根因登记于 `BUG-083`。
- **偏离项**：无（严格按路线 A 执行，未改 ADR-0054 判据、未改 `verify.py`、未跳过或放宽任何测试）。
- **未达成项 / 后续**：MAC-14 终态判据 `VERIFY OK` 待 L2 宿主缺口清零卡完成后复验；Windows 全量基线本机不可实跑，待 Windows `verify.py --bootstrap` 复核；GitHub `macos-15-intel` runner 云端实跑待 push 后验证。
- **提示音**：done → attention。
