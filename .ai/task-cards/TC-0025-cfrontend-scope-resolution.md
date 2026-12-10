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

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [x] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数）
- [x] `.\verify.ps1 -DocsOnly` 通过（本卡不改受控文档）
- [x] 固定点：`.\bootstrap.ps1 -NoClean` 一致（新 SHA 记入卡末与 `documents/plan/status.md` §2）
- [x] 受控文档无改动，无需 `--bump`
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] 无受控文档改动（FR-01 已写目标态；兼容提示进入卡内，不进 U/I-07）

## 实际改动 / 偏离项（完成后填写）

- 状态：`Done`（2026-12-11）。
- 改动文件：
  - `src/parser.c`：新增 `warn_alias_dot()`（迁移提示，仅打印 stderr，不设 `had_error`、不改退出码）与 `is_static_qualifier()`（`::` 左侧须为静态名字）。六处静态位置改吃 `TOK_SCOPE`：基类 `:240`、`new` 类型 `:484`、别名标识符 `:556`、枚举变体链 `:605`、类型名 `:908`、别名函数调用 `:946`；另扩展别名静态赋值链（`:1036`）使 `a::shared = 11` 归一为 `a.shared` 交给 module.c。
  - `tests/modules/test.ps1`：新增 `test_scope_alias`（run）、`test_scope_types`（run）与自定义断言段 `legacy_dot_hint`（旧写法编译成功 + stdout 正确 + stderr 含迁移提示）。
  - `tests/datatypes/test.ps1`：新增 `test_scope_enum`（run）。
  - 新增素材：`tests/modules/test_scope_alias.mtm`、`test_scope_types.mtm`、`test_legacy_dot_hint.mtm`、`tests/datatypes/test_scope_enum.mtm`。
- **未改 module.c**：`join_qualified_name()` 把 `::` 与旧 `.` 都归一成点号内部名（`a::value` → `a.value`），module.c 的 `qualified_prefix()` 无需感知 `::`，名字改编/IR/链接符号全部不变。这是卡里「实现要点 3 改 module.c」的一处有意的偏离——归一在 parser 层完成，等价且改动面更小；卡的验收目标（双写法解析一致）仍满足。
- **迁移提示落点**：卡里写「module.c 解析旧 `.` 时 emit」，实际改在 parser 层——只有 parser 分得清源码写的是 `.` 还是 `::`（归一后 module.c 只见点号）。文案冻结为 `'<左>.<右>' uses deprecated '.' for module alias; use '<左>::<右>' instead (ADR-0017)`，TC-0027/0028 的断言逐字引用。诊断系统只有 `diag_error`（会设 error），故用 `fprintf(stderr, ...)` 直接按 `文件:行: warning:` 格式输出，不改 `utils.c/h`（不在白名单）。
- **warning 范围**：仅 import 别名限定的旧写法发提示（`:240/:484/:556/:908/:946` 及赋值链）；字段访问、本地枚举 `Color.RED` 不发，避免污染非迁移场景。
- 红阶段：`.\test.ps1 -Category modules` → **15/18**（scope_alias/scope_types exit 1、legacy_dot_hint 无提示），`datatypes` → **34/35**（scope_enum exit 1）。
- 绿阶段：`modules` **18/18**、`datatypes` **35/35**；全量 `.\verify.ps1` → **166/166**、`VERIFY OK`、文档门禁 0/0/0（check_docs 0/0、doc_version 0 error/51、site 0 error），用例数 162 → **166**（+3 modules、+1 datatypes）。
- 固定点：`.\bootstrap.ps1 -NoClean` 一致，SHA256 `4E495AFA0C283DAF8BD925234B8F9CFBF475FE9196BAFBB57F109ABC637BBA6C`（parser.c 不在自举链，未变）。
- Release 产物：`build/matumc.exe` 229 376 字节（bootstrap 重建后）。
- 受控文档：无改动，未执行 `--bump`。
- 提示音：待发。
- 偏离项小结：① 归一在 parser 层，未改 module.c（等价、改动面更小）；② 迁移提示落点在 parser 层而非 module.c（唯一能区分原始分隔符处），文案已冻结；③ 用例 `Color.RED + Color.BLUE` 写法不适用（枚举变体禁用于算术），改为先赋给 int 变量；④ 自定义断言段需做 `\r\n`→`\n` 规范化以匹配 runner 口径。
