---
card_id: TC-0115
title: 批准 ADR-0034 并履行批后文档义务（Allocator trait v1 静态单态化契约立项）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-21T21:54:00+08:00
related_fr: [FR-33]
related_adr: [ADR-0034]
related_task: []
---

# TC-0115 批准 ADR-0034 并履行批后文档义务

## 目标

把已起草并获用户确认方向的 `ADR-0034`（显式分配器契约：`Allocator` trait + 静态单态化分派）从 `Proposed` 推进到 `Accepted`，并在同一次提交内完成其"后果 → 中性/后续义务"中属于**文档层**的全部同步项：新增 FR-33、追踪矩阵行、`03`/`05`/`06`/`02` 设计文档登记、`00-index`/`ADR-README` 索引、`ADR-0027` 转 `Superseded`。

**本卡不含任何代码改动**。trait 语法、单态化分派、诊断、双前端实现与测试由后续 ADR + 任务卡另行实施。用户已在 2026-12-21 21:51 拍板"动态擦除不进 v1，等 ADR-0028 复审"，本卡据此确认 ADR-0034 决策 2 的范围边界。

## 依据（原文引用）

- ADR-0034 决策 2：「v1 只有静态单态化……动态擦除（`ptr + vtable`）**不在 v1 范围**，其前置条件是 ADR-0028 就"运行期分派"复审通过并新开 ADR；在此之前不得实现或预留运行期分派路径。」
- ADR-0034 后果 → 中性/后续义务：「获批后须同步：新增 FR（编号由 `03-requirements.md` 按连续性分配，本草案不预设）、`07-traceability.md` 行、`03-requirements.md` 需求表、`05-high-level-design.md` 双前端对照、`06-low-level-design.md` 类型与诊断契约、`02-glossary.md` 术语」「ADR-0027 状态改 `Superseded` 并在正文顶部写明替代者；ADR-0028 局部条款失效须在复审 ADR 中明确。」
- ADR-0034 不变量合规检查 I-08：「本文件新增即 0.1；索引与 ADR-README 同步升版 +0.1。」
- `document-versioning.md` §6：「批量 `Draft → Accepted`：状态变更也算实质修改，需单独 `+0.1` 并单独提交。」
- `document-versioning.md` §7：L2/L3 的 ADR → 需求 → 设计 → 追踪 → 计划 → status 整条链，必须在同一次 `--bump` 批次内完成，然后一次提交收口。

> 偏离说明：任务卡模板要求"验收标准原文引用 `03-requirements.md`"。本卡是**需求立项卡**——FR-33 由本卡首次写入 `03`，故无既有 FR 条款可原文引用；改为原文引用 ADR-0034 决策与后果清单（上文），这是本卡性质的必然偏离，非降标。

## 变更级别与理由

L2：跨多份受控文档、改公开契约记录（ADR 状态 + 需求 + 追踪矩阵 + 设计文档），属 `ai-workflow.md` §2 的跨模块契约变更。不改不变量本身（I-01～I-12 原样保留），故非 L3。L2 需 Accepted ADR 的条件在本卡执行时由 ADR-0034 自身转正满足（元任务，已显式写明）。

## 加载的上下文

- [x] AGENTS.md
- [x] `docs/00-index.md`、`docs/adr/README.md`
- [x] `docs/process/document-versioning.md`、`docs/process/task-card.md`
- [x] `docs/adr/0034-explicit-allocator-trait.md`、`docs/adr/0027-heap-hook-contract.md`
- [x] `docs/03-requirements.md`、`docs/07-traceability.md`、`docs/02-glossary.md`、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`
- [x] `.workbuddy/memory/2026-12-21.md`（八题决策 + 21:51 拍板点）

## 允许改动的文件（白名单）

- `docs/adr/0034-explicit-allocator-trait.md`（Proposed→Accepted，version 0.1→0.2）
- `docs/adr/0027-heap-hook-contract.md`（Accepted→Superseded，version 0.1→0.2）
- `docs/adr/README.md`（两处索引行状态 + version 0.24→0.25）
- `docs/00-index.md`（ADR-0027/0034 索引行 + version 0.26→0.27）
- `docs/03-requirements.md`（新增 FR-33 + version 0.22→0.23）
- `docs/07-traceability.md`（新增 FR-33 行 + version 0.49→0.50）
- `docs/02-glossary.md`（新增 `Allocator`/`静态单态化分派`/`Sized Free` 术语 + version 0.8→0.9）
- `docs/05-high-level-design.md`（双前端能力对照登记 trait v1 目标态 + version 0.8→0.9）
- `docs/06-low-level-design.md`（类型/诊断/命名契约登记 trait v1 目标态 + version 0.34→0.35）
- `.ai/task-cards/TC-0115-*.md`（本卡）
- `.ai/sessions/SESSION-20261221-03.md`（交接补记）、`.workbuddy/memory/2026-12-21.md`（日志）

## 明确禁止

- 不改任何 `src/`、`compiler/src/`、`tests/`、`tools/` 代码或用例——本卡纯文档，不授权实现。
- 不改 ADR-0028 正文——"运行期分派"复审须另开 ADR，本卡只在 ADR-0027 状态段标注"动态擦除待复审"。
- 不改 I-01～I-12 任何不变量；若发现需求与不变量冲突，停手报告。
- 不新建 FR-34 或更高编号；本次只立项 FR-33 一条。
- 不把 v1 目标态写成既有能力（I-07）：所有新增设计段落须标注"目标态/待实现"。
- 不在未授权时 `git commit` / `git push`（本卡收口后另向用户申请）。
- 不写其它仓库、不动跨仓文件。

## 实现要点

1. 先 `python tools/doc_version.py --check` 确认 clean，再一次性 `--bump` 上列 8 份受控文档（ADR-0034/0027/README/00-index/03/07/02/05/06 共 9 份——以实际 bump 输出为准，一张卡只升一轮）。
2. ADR-0034：状态段 Pro→Accepted 并写明批准日期；修正"若 Accepted 后 ADR-0028 局部失效"的表述——静态单态化**不触发** ADR-0028 条款失效，仅动态擦除需复审；把"本草案/未批准/不具约束力/本 ADR 处 Proposed"等措辞改为目标态授权表述；I-10/I-11 检查行与复审触发条件同步更新。
3. ADR-0027：status→Superseded，状态段顶部写明"由 ADR-0034 替代（仅静态单态化契约部分；`malloc`/`realloc`/`free` 保留符号在 win64 宿主仍作兼容实现）"，version +0.1。
4. FR-33：写入 `03` 需求表，内容为 ADR-0034 决策 1～8 的可验收摘要（trait 契约、静态单态化、Sized Free、Result 形状、Arena 参考实现、诊断、8086 拒绝、双前端），优先级按目标态标注，验收标准指向后续任务卡与正/负例；`07` 增一行 FR-33（设计与契约出处指向 ADR-0034 与 05/06 目标态段落，实现位置/测试证据写"待后续 ADR + 任务卡"，状态标"缺口"并在备注写明待办）。
5. `05` 双前端对照表增"Allocator trait（v1 静态单态化）"目标态行；`06` 类型契约/诊断契约/命名契约各增目标态条目（分派在 irgen 消解、未传分配器 `compile_error`、无 `__T` 之外的 vtable 符号）；`02` 术语表增三条。
6. 索引：`00-index.md` 与 `docs/adr/README.md` 的 ADR-0027/0034 行状态同步，`00-index.md` FR-01～FR-32 摘要改为 FR-01～FR-33。
7. 跑 `verify.ps1 -DocsOnly`（无代码改动）全绿；若有代码改动检测报错，据实说明并改用三项门禁分别跑。

## 测试计划（先于实现填写）

- 纯文档任务，无新增/修改用例（`tdd-policy.md` §5 纯文档改动豁免）。
- 红阶段：不适用（无行为变更）。改为门禁前置基线：`python tools/check_docs.py` 与 `python tools/doc_version.py --check` 记录改动前状态（应为 0 error）。
- 绿阶段：改动后 `.\verify.ps1 -DocsOnly` 三项门禁全绿，退出码 0；`check_docs.py --selftest` 规则自检通过。

## 验收

- [ ] 前置：`python tools/check_docs.py`、`python tools/doc_version.py --check` 改动前 0 error（记录命令与输出）
- [ ] ADR-0034 status=Accepted、version=0.2，状态段与正文无残留 Proposed 措辞
- [ ] ADR-0027 status=Superseded、version=0.2，顶部写明替代者
- [ ] FR-33 已写入 `03` 且 `07` 有对应唯一行；编号连续无 FR-34
- [ ] `05`/`06`/`02` 三份设计文档目标态条目已登记且均标注"待实现"
- [ ] `00-index.md` 0.26→0.27、`README.md` 0.24→0.25，索引行状态一致
- [ ] `.\verify.ps1 -DocsOnly` 全绿（记录退出码与三项输出摘要）
- [ ] 受控文档这一轮 `--bump` 只升一次（无连升两级）
- [ ] 提示音：done
- [ ] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `07-traceability.md` FR-33 行（状态"缺口"+ 待办任务指向后续切片）
- [ ] `docs/adr/README.md` 与 `docs/00-index.md` 状态与版本号
- [ ] `.ai/sessions/SESSION-20261221-03.md` 交接补记、`.workbuddy/memory/2026-12-21.md` 决策收口
- [ ] 本卡所列 9 份受控文档同批 `--bump`

## 实际改动 / 偏离项（已完成 2026-12-21T22:02:00+08:00）

- **改动文件（9 受控 + 1 卡）**：`docs/adr/0034-explicit-allocator-trait.md`、`docs/adr/0027-heap-hook-contract.md`、`docs/adr/README.md`、`docs/00-index.md`、`docs/03-requirements.md`、`docs/07-traceability.md`、`docs/02-glossary.md`、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、本卡。
- **版本升级（同批一次 bump）**：0034 0.1→0.2（Accepted）、0027 0.1→0.2（Superseded）、README 0.24→0.25、00-index 0.26→0.27、03 0.22→0.23、07 0.49→0.50、02 0.8→0.9、05 0.8→0.9、06 0.34→0.35。
- **门禁证据**：改前 `check_docs.py` 0 error / `doc_version.py --check` 0 error（73 份）；改后三项 0 error，`gen_docs_site.py` 先生成 76 页再 `--check` 0 error；`verify.ps1 -DocsOnly` 输出 `VERIFY OK（docs-only）`、`EXIT=0`，检测 10 个改动文件、代码/配置/脚本 0 个。
- **偏离项 1**：任务卡模板"验收原文引用 FR"改为引用 ADR-0034 决策/后果清单（本卡为需求立项卡，FR-33 由本卡首建，无既有条款可引）。
- **偏离项 2**：草案状态段原写"ADR-0028 条款按决策 2 局部失效"，转正时纠正为"v1 纯静态单态化不触发 ADR-0028 失效，仅动态擦除启用时另开复审"——与用户 21:51 拍板一致。
- **未解决 / 遗留**：`plan/roadmap.md`、`plan/status.md`、`plan/os-language-plan.md` 三份计划/状态文档仍写"ADR-0027 Accepted"，属 T-19d 实施完成的历史进度陈述，且不在本卡白名单；下一轮进度同步时一并标注 Superseded。
- **提示音**：done（本轮以文字汇报，未实际发声）。
- **提交状态**：未提交 / 未推送，等用户授权。
