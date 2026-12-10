---
card_id: TC-0028
title: 兼容期收口：旧 . 限定名升为错误，目标态文档转正
level: L2
status: Done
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

- [x] 红阶段：`.\\test.ps1 -Category modules -NoReport` → 17/20（3 FAIL：`compat_exit_base`/`compat_exit_new_type`/`legacy_dot_hint`）
  - 首轮红只 1 FAIL（两条 compile_error 因 ExpectErrors 未含 `error:` 前缀、旧 warning 文本误匹配成「假绿」），修正断言后 3 条真红。
- [x] 绿阶段：`.\\test.ps1 -Category modules -NoReport` → 20/20；全量 `.\\verify.ps1` → **169/169 `VERIFY OK`**
- [x] `.\\verify.ps1` 通过（有代码改动，未用 `-DocsOnly`）
- [x] `.\\bootstrap.ps1 -NoClean` 固定点一致：`C441531D…0494F`（与 TC-0026/0027 相同，自举前端未改）；已记卡末与 status.md
- [x] 三道门禁：`check_docs` 0/0、`doc_version --check` 0 error/51、`gen_docs_site --check` 0 error 全绿
- [x] 受控文档已 `--bump`（8 份，清单见下），每份只升一轮 +0.1
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `documents/design/keywords.md` §3/§6、`documents/02-glossary.md`、`documents/design/architecture.md` §2.4（目标态 → 现状）
- [ ] `documents/07-traceability.md` FR-01、`documents/plan/roadmap.md` T-16 ③、`documents/plan/status.md`
- [ ] 本轮 bump 的全部受控文档清单写入卡末

## 实际改动 / 偏离项（完成后填写）

- **兼容退出**：`src/parser.c` 的 `warn_alias_dot` → `error_alias_dot`，`fprintf(stderr, "%s:%d: error: ...")` + `p->had_error = 1`；5 处调用点（基类 :271 / `new` 类型 :519 / 别名标识符 :596 / 类型名 :918 / 别名函数调用 :1000）全改。文案沿用冻结措辞，仅前缀 `warning:`→`error:`（用户 2026-12-11 决策）。
- **自举前端未改**（用户决策）：卡的「双前端同步移除兼容分支」在自举前端无承载对象——`matumc.mtm` 无 alias 概念、不存在旧 `m.name` 静态限定；TC-0026 的 `is_sep()` 过渡解析保留，`stage1_scope_fields` 不动，固定点 `C441531D…0494F` 不变。
- **补修 TC-0027 扫描遗漏 4 处**：`test_namespace_alias.mtm` 的 `ns_b.value()`/`ns_b.shared`（无 `as` 导入的模块名限定，前轮扫描器只认 `import as X` 别名而漏掉）、`test_scope_types.mtm` 的 `a.color()`/`b.color()`（前轮作为双写法对照保留）。这 4 处属存量迁移遗漏，在本卡一并修正（未扩大范围）。
- **新增用例**：`test_compat_exit_base.mtm`、`test_compat_exit_new_type.mtm`（旧基类/new 类型写法 error）；`legacy_dot_hint` 断言段由「exit 0 + warning」改写为「exit≠0 + error 文案」。
- **测试**：红 modules 17/20 → 绿 20/20 → 全量 **169/169 `VERIFY OK`**（167→169，+2）；门禁 0/0/0。
- **文档转正（8 份受控文档，每份 +0.1）**：`design/keywords.md` 0.2→0.3、`02-glossary.md` 0.3→0.4、`design/architecture.md` 0.2→0.3、`07-traceability.md` 0.17→0.18、`03-requirements.md` 0.8→0.9、`plan/roadmap.md` 0.19→0.20、`adr/0016-...md` 0.2→0.3（D1.3 复审段标注 TC-0028 收口）、`plan/status.md` 0.44→0.45。
- **转正边界**：只转正「分隔符规则」的目标态标注；四层模型整体（Package/Namespace 逻辑层、UC-07、FR-29、roadmap ①②④）仍标「目标态，未实现」，属 T-16 后续切片，未动。roadmap T-16 ③ 标 Done，整体仍待办。
- **未提交**：本轮代码/测试 6 文件 + 8 份受控文档 + 卡/README/会话记录；本地 ahead 5 笔未推送。
- T-16 ③（分隔符迁移）至此收口；T-16 ①②④（Package / Module 多文件 / 标准库命名空间）需另开卡与 ADR。
