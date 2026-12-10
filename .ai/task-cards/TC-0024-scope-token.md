---
card_id: TC-0024
title: 词法层新增 TOK_SCOPE（::），双冒号优先于单冒号
level: L2
status: Done
owner: funnyddq
created: 2026-12-11
related_fr: [FR-01]
related_adr: [ADR-0017]
related_task: [T-16]
---

# TC-0024 词法层新增 TOK_SCOPE（::）

## 目标

在 C 前端词法层引入 `::` token，使双冒号先于单冒号识别；单冒号 `:` 的既有用途
（继承、类型标注、字段类型）行为完全不变。本卡**只改词法**，不改名字解析语义——
`::` 的解析规则由 TC-0025 承接。

## 依据（原文引用）

- FR-01：「词法分析：关键字、标识符、运算符、分隔符、`//` 注释与空白跳过……目标态（ADR-0017，未实现）新增 `::` token 专用于限定名、`.` 专用于成员访问」。
- `documents/adr/0017-namespace-and-member-separators.md` D3：「`src/lexer.c` 需新增 `TOK_SCOPE`（`::`）：两个连续冒号必须优先识别为 `::`，单冒号 `:` 仍用于类型标注与三元/标签等既有用途；`:::` 视为 `::` + `:` 两个 token」。
- `documents/design/keywords.md` §6 分隔符表（目标态）。

## 变更级别与理由

**L2**：改词法 token 集与 `--tokens` 快照契约，触及 FR-01 验收条款与双前端一致性（RISK-01）。
ADR-0017 已 `Accepted`，授权词法改动；本卡是其 T-16 切片 S0。

## 加载的上下文

- [x] AGENTS.md
- [x] `documents/adr/0017-namespace-and-member-separators.md` D3
- [x] `documents/03-requirements.md` FR-01、`documents/design/keywords.md` §6
- [x] `src/tokens.h`、`src/tokens.c`、`src/lexer.c:495-520`
- [x] `tests/scripts/test_runner.ps1`（`--tokens` 快照字段）

## 允许改动的文件（白名单）

- `src/tokens.h`（分隔符组新增 `TOK_SCOPE`）
- `src/tokens.c`（`tok_type_name` 增 `::` 分支）
- `src/lexer.c`（`:507` 附近加双字符识别）
- `tests/basics/`：新增 `::` / `:` / `:::` 的 `--tokens` 快照用例

## 明确禁止

- 不得改 `src/parser.c`、`src/module.c`（属 TC-0025）。
- 不得改任何 `.mtm` 源码或既有测试的期望输出。
- 不得改自举前端（属 TC-0026）；不得引入第三方依赖。

## 实现要点

1. `TOK_SCOPE` 追加在分隔符组内 `TOK_COLON` 之后，不打乱既有 token 数值顺序。
2. lexer 在 `case ':'` 前先判 `peek(lex) == ':'`：`::` 吞两字符，否则维持单冒号分支。
3. 快照断言三种输入：`a::b`（SCOPE）、`a:b`（COLON）、`a:::b`（SCOPE + COLON）。
4. 本卡完成后 `::` token 已被识别但 parser 尚不消费它——这是预期的中间态，不得在本卡里顺手加解析。

## 测试计划（先于实现填写）

- 新增用例：`tests/basics/` 的 token 快照 1 条，含 `::`、`:`、`:::` 三种输入。
- 红阶段命令与预期失败：`.\test.ps1 -Category basics` → 新用例 FAIL（`::` 被切成两个 `TOK_COLON`）。

## 验收

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [x] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数）
- [x] `.\verify.ps1 -DocsOnly` 通过（本卡不改受控文档）
- [x] `.\bootstrap.ps1 -NoClean` 固定点一致；新 SHA 记入卡末与 `documents/plan/status.md` §2（若固定点结果发生变化）
- [x] 受控文档无改动，无需 `--bump`
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] 无受控文档改动（FR-01 已在 ADR-0017 转 Accepted 时写入目标态）

## 实际改动 / 偏离项（完成后填写）

- 状态：`Done`（2026-12-11）。
- 改动文件：
  - `src/tokens.h`（`TOK_SCOPE` 追加在 `TOK_COLON` 之后）
  - `src/tokens.c`（`tok_type_name` 返回 `"SCOPE"`）
  - `src/lexer.c`（`case ':'` 内先判 `peek == ':'`，`::` 吞两字符；`:::` → `SCOPE + COLON`）
  - `tests/basics/test.ps1`（新增自定义 token dump 断言段，因默认 runner 只记录不校验）
  - `tests/basics/test_scope_token.mtm`（`colon`/`scope`/`triple` 三行快照源）
- 红阶段：`.\test.ps1 -Category basics -NoReport` → **10/11（1 FAIL）**，`scope_token_lex` SCOPE=0。
- 绿阶段：`.\test.ps1 -Category basics -NoReport` → **11/11**；全量 `.\test.ps1 -NoReport` → **162/162**（16 套件）。
- `.\verify.ps1` → **VERIFY OK**（check_docs 0/0、doc_version 0 error/51、site 0 error、162/162）。
- 固定点：`.\bootstrap.ps1 -NoClean` 一致，SHA256 `4E495AFA0C283DAF8BD925234B8F9CFBF475FE9196BAFBB57F109ABC637BBA6C`
  （与 TC-0022 相同——本卡只加词法 token，`matumc.mtm` 未使用 `::`，产物不变，符合预期）。
- 受控文档：无改动，未执行 `--bump`。
- 提示音：done。
- 偏离项：
  1. 红阶段初版文案写 `want 1`，绿阶段前改为 `want 2`；断言逻辑自始要求 2 个 SCOPE，仅显示文案修正。
  2. `test_scope_token.mtm` 因 parser 尚未消费 `::`（按设计属 TC-0025）会在 parse 阶段报错，该用例仅通过 `--tokens` dump 断言，不走标准 run/compile_error 判定。
  3. 首次全量测试出现 4 个 libpath FAIL，根因是系统 `%TEMP%` 创建临时目录被环境拒绝；将 `TMP/TEMP` 指向 `tests/_test_tmp` 后 162/162 全绿，非本卡引入的回归。
