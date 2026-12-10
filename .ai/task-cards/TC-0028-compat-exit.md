---
card_id: TC-0028
title: 兼容期收口：旧 . 限定名升为错误，目标态文档转正
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-11
related_fr: [FR-01, FR-29]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-16]
---

# TC-0028 兼容期收口与目标态转正

## 目标

按 ADR-0017 D3 的迁移期约定，在存量迁移完成后取消 `m.name` 的兼容解析，使旧写法报错；
并把 keywords/术语表/architecture 中标注「目标态，未实现」的分隔符规则转为现状，
同步追踪矩阵与路线图 T-16 ③ 切片状态，关闭 ADR-0016 D1.3 复审触发条件。

依赖：TC-0027（存量迁移完成，扫描剩余旧限定为 0）必须先 Done。

## 依据（原文引用）

- ADR-0017 D3：「现有 `m.name` 形式在迁移期内可保留兼容别名解析，但必须在诊断中给出 `::` 迁移提示，且该兼容行为不得进入 U/I-07「文档与实现一致」的正式描述——最终目标形态以本 ADR 为准」。
- ADR-0017 负面后果 3：「迁移期内需维护兼容解析路径，增加名字解析复杂度；兼容期结束条件须在 T-16 切片中明确」。
- ADR-0016 复审触发条件 D1.3：「名称解析出现无法消解的二义性：`::` 与现有 `.` 共存导致限定名、成员访问、枚举变体三者无法唯一判定」（本卡以定案规则关闭）。
- `01-charter.md` I-07：文档与实现一致。

## 变更级别与理由

**L2**：取消兼容解析改变公开语法契约（旧写法从提示升为错误），并同步多份受控文档；
触及 I-07，需按 `process/change-control.md` 一轮同步。ADR-0017 已 `Accepted`。

## 加载的上下文

- [x] AGENTS.md
- [x] `documents/adr/0017-namespace-and-member-separators.md` D3、ADR-0016 D1.3
- [x] `documents/design/keywords.md` §3/§6、`documents/02-glossary.md`、`documents/design/architecture.md` §2.4
- [x] `documents/07-traceability.md` FR-01、`documents/plan/roadmap.md` T-16
- [x] `src/parser.c`、`src/module.c` 的兼容分支

## 允许改动的文件（白名单）

- `src/parser.c`、`src/module.c`（移除兼容解析分支，旧 `.` 静态限定改为诊断错误）
- `tests/modules/`：新增旧写法 `compile_error` 用例（断言报错与迁移提示）
- 受控文档一轮同步：`documents/design/keywords.md` §3/§6、`documents/02-glossary.md`、`documents/design/architecture.md` §2.4、`documents/07-traceability.md`、`documents/plan/roadmap.md`、`documents/plan/status.md`
- `.ai/task-cards/README.md`（本卡状态）、`.ai/sessions/` 新一篇

## 明确禁止

- 不得改 `module` 名与 `import` 路径中的 `.`；不得改对象成员访问 `.`（ADR-0017 D1/D2）。
- 不得改 IR、调用约定、名字改编规则；不得改链接层。
- 不得引入 Package 清单/依赖解析实现（属 T-16 ①，需另开卡与 ADR）。
- 不得顺手改「目标态」以外的文档表述。

## 实现要点

1. 兼容退出条件在本卡明确为：**存量扫描剩余 0 且 TC-0027 全绿后**，旧 `m.name` 静态写法从「迁移提示」升为 `error`，文案沿用已冻结的提示措辞，退出码非 0。
2. 双前端同步移除兼容分支（C 前端与 `matumc.mtm`），再复验固定点。
3. 文档转正只改「目标态，未实现」标注与 T-16 ③ 状态；FR-01 描述从「目标态」改为现状口径。
4. ADR-0016 D1.3 在复审段标注「已由 ADR-0017 定案并在 TC-0028 收口」。
5. 本卡不授权 T-16 ①/②/④ 切片（Package、Module 多文件、标准库命名空间）。

## 测试计划（先于实现填写）

- 新增用例：`tests/modules/` 旧写法 `compile_error` 1～2 条（断言错误文案与退出码）。
- 红阶段命令与预期失败：`.\test.ps1 -Category modules` → 新 `compile_error` 用例 FAIL（旧写法仍 exit 0）。

## 验收

- [ ] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [ ] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数）
- [ ] `.\verify.ps1` 通过（有代码改动，不得用 `-DocsOnly`）
- [ ] `.\bootstrap.ps1 -NoClean` 固定点一致，新 SHA 记入卡末与 `documents/plan/status.md` §2
- [ ] 三道文档门禁：`check_docs`、`doc_version --check`、`gen_docs_site --check` 全绿
- [ ] 受控文档已 `--bump`，本卡只升一轮 +0.1
- [ ] 提示音：done / attention
- [ ] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `documents/design/keywords.md` §3/§6、`documents/02-glossary.md`、`documents/design/architecture.md` §2.4（目标态 → 现状）
- [ ] `documents/07-traceability.md` FR-01、`documents/plan/roadmap.md` T-16 ③、`documents/plan/status.md`
- [ ] 本轮 bump 的全部受控文档清单写入卡末

## 实际改动 / 偏离项（完成后填写）

<待实现>
