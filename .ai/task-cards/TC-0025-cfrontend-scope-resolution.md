---
card_id: TC-0025
title: C 前端支持 :: 静态限定链与 . 成员链，兼容期给迁移提示
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-11
related_fr: [FR-01]
related_adr: [ADR-0017]
related_task: [T-16]
---

# TC-0025 C 前端 :: 静态限定链与 . 成员链

## 目标

让 C 前端在表达式与类型位置正确解析 `::` 静态限定链（别名限定、类型名、`new` 跨模块类型、
`class` 跨模块基类、枚举变体），并把 `.` 收敛为成员访问专用。迁移期按 ADR-0017 D3
保留旧 `m.name` 的兼容解析，但必须给出 `::` 迁移提示。

依赖：TC-0024（`TOK_SCOPE` 已存在）必须先 Done。

## 依据（原文引用）

- FR-01：「……目标态（ADR-0017，未实现）新增 `::` token 专用于限定名、`.` 专用于成员访问」。
- ADR-0017 D1：「`::` 是命名空间/限定名的唯一分隔符……`.` 是成员访问的唯一分隔符……判定口径：分隔符左侧是「名字/类型」用 `::`，左侧是「值/实例」用 `.`」。
- ADR-0017 D3：名字解析中 `::` 链只解析静态名字；现有 `m.name` 形式迁移期内可保留兼容，但必须在诊断中给出 `::` 迁移提示，兼容行为不得进入 I-07 正式描述。
- ADR-0017 D2：`module` 声明的名称格式与 `import` 路径语法不变，`module app.v2_core-test;` 中的 `.` 不动。

## 变更级别与理由

**L2**：改 parser 与 module 名字解析的公开语法契约与诊断集合；触及 FR-01、RISK-01 双前端一致性。
ADR-0017 已 `Accepted`；本卡是 T-16 切片 S1。

## 加载的上下文

- [x] AGENTS.md
- [x] `documents/adr/0017-namespace-and-member-separators.md` D1/D2/D3
- [x] `src/parser.c`（`:230` `:484` `:556` `:569` `:871` `:946` `:989` 各 `.` 解析点）
- [x] `src/module.c:577` `qualified_prefix()`
- [x] `tests/modules/test_namespace_alias.mtm`、`test_namespace_types.mtm`、`tests/datatypes/test_enum*.mtm`
- [x] `documents/03-requirements.md` FR-01

## 允许改动的文件（白名单）

- `src/parser.c`（五类静态限定位置改吃 `TOK_SCOPE`；成员链保留 `TOK_DOT`）
- `src/module.c`（`qualified_prefix()` 拆 `::`；兼容路径解析旧 `.`）
- `src/parser.h`（若需新增诊断辅助函数）
- `tests/modules/`、`tests/datatypes/`：新增 `::` 用例 + 旧写法迁移提示断言用例

## 明确禁止

- 不得改 `src/tokens.h`/`src/lexer.c`（属 TC-0024）。
- 不得改 `module` 声明名与 `import` 路径中的 `.`（ADR-0017 D2）。
- 不得迁移存量 `.mtm` 源码写法（属 TC-0027）；不得改自举前端（属 TC-0026）。
- 不得删除兼容路径（属 TC-0028）；不得改 IR、调用约定、名字改编规则。

## 实现要点

1. 静态链判定口径统一：分隔符左侧是名字/类型 → `::`，左侧是值/实例 → `.`；不要用 `enum_registry_lookup` 猜测 `.` 的语义。
2. 五个静态位置逐处处理：基类（`:240`）、`new` 类型（`:484`）、别名标识符（`:556`）、类型名（`:871`）、别名函数调用（`:946`）；枚举变体（`:569`）归静态链。
3. `module.c:577` 的 `strchr(name, '.')` 改为优先拆 `::`；兼容路径解析旧 `.` 时emit迁移提示（沿用现有诊断格式 `文件:行[:列]: error/warning: 原因`）。
4. 兼容提示文案在本卡冻结，TC-0027/0028 的断言必须逐字引用；提示只写「建议迁移到 `::`」，不得改变语义或退出码。
5. 字段访问链（`:989`）与方法调用保持 `TOK_DOT` 不变。

## 测试计划（先于实现填写）

- 新增用例：`modules` 套 `::` 别名调用/类型/枚举变体各 1 条；`datatypes` 套 `Color::RED` 1 条；旧 `a.value()` 1 条断言迁移提示。
- 红阶段命令与预期失败：`.\test.ps1 -Category modules` → 新 `::` 用例 FAIL（parser 把 `::` 判为意外 token）。

## 验收

- [ ] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [ ] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数）
- [ ] `.\verify.ps1 -DocsOnly` 通过（本卡不改受控文档）
- [ ] 固定点：`.\bootstrap.ps1 -NoClean` 一致（新 SHA 记入卡末与 `documents/plan/status.md` §2）
- [ ] 受控文档无改动，无需 `--bump`
- [ ] 提示音：done / attention
- [ ] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] 无受控文档改动（FR-01 已写目标态；兼容提示进入卡内，不进 U/I-07）

## 实际改动 / 偏离项（完成后填写）

<待实现>
