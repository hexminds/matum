---
card: TC-0014
title: 语义诊断带位置：给 AST 节点加行号，关闭 GAP-04 剩余项
level: L2
status: Confirmed
owner: AI 协作（WorkBuddy）
created: 2026-11-17T16:52:00+08:00
related_requirements: [FR-24, NFR-06]
related_adr: []
related_risks: []
---

# TC-0014 语义诊断带位置

## 背景

TC-0013 把词法/语法/模块三类诊断统一成 `<文件>:<行>[:<列>]: error: <原因>`，但**语义层仍没有位置**：

```
$ matumc tests/class/test_class_err_new_unknown.mtm
codegen error: new on unknown class
$ matumc tests/datatypes/test_struct_by_value_err.mtm
codegen error: struct type mismatch in argument 1: expected 'Alpha', got 'Beta'
$ matumc tests/functions/test_overload_ambiguous.mtm
codegen error: ambiguous overloaded function call
$ matumc ast.c 的 unknown base struct
error: unknown base struct 'X' for 'Y'
```

根因是 `ASTNode`（`src/ast.h:79`）**没有行号字段**：parser 解析时手上有 `Token->line`，但创建节点后没有存下来，下游（`ast.c` 的结构体继承检查、`irgen.c` 的类型/重载检查）只能报一句原因。

这就是 `07-traceability.md` GAP-04 的剩余项，也是 `06-low-level-design.md` §6 里写明的已知缺口。

## 目标

1. `ASTNode` 增加 `int line`（0 表示未知）。
2. parser 在**会产生语义诊断的节点**上填行号：标识符/字面量/函数调用/`new`/字段访问/结构体与类声明/函数定义/变量声明/赋值/`return`。不追求「每个节点都有行号」，追求「报错时能拿到最近的正确行号」。
3. `irgen.c` 的诊断改为带位置：新增 `irgen_error_at(node, fmt, ...)`，`irgen_build` 增加源文件路径参数（现在 `irgen_build(program, user_stmt_start)` 完全不知道文件是谁）。
4. `ast.c` 的「unknown base struct」用声明节点的行号 + 路径（路径同样需要传进来，或在 `ast_program_*` 入口登记）。
5. 三条已登记的语义错误（`new on unknown class`、结构体实参类型不匹配、重载歧义）必须能输出 `文件:行: error: 原因`；其余 irgen 诊断在有节点可用时同样带位置，拿不到节点时保持 `error:`（不伪造行号）。
6. GAP-04 收口：语义类 `compile_error` 用例的断言也提到「文件名:行:」。

## 范围（白名单）

- `src/ast.h`（加字段）、`src/ast.c`（路径登记 + unknown base struct 带位置）
- `src/parser.c`（填行号；不改语法行为）
- `src/ir/irgen.c`、`src/ir/irgen.h`（`irgen_build` 签名、`irgen_error_at`）
- `src/main.c`（传路径）
- `tests/class/test.ps1`、`tests/datatypes/test.ps1`、`tests/functions/test.ps1`（断言收紧）
- `documents/06-low-level-design.md` §6（删掉「语义层无位置」的现状说明）、`documents/07-traceability.md`（GAP-04 关闭）、`documents/plan/roadmap.md`、`documents/plan/status.md`
- `.ai/` 本卡与会话记录

不允许改动：`src/lexer.*`、`src/module.c` 的既有诊断（TC-0013 刚定稿）、`matumc.mtm`（自举前端没有这套 AST，差异已在 §3 登记）、`src/backend/*`、其他套件。

## 风险与规避

| 风险 | 规避 |
| --- | --- |
| 给几百个构造点加行号会引入笔误，且难以审查 | 只填「会报错的那几类节点」，每类一处，改动可数 |
| `irgen_build` 签名变化会影响调用方 | 只有 `main.c` 一处调用，且 `irgen.h` 同步 |
| 行号填错比不填更糟 | 断言里写死真实行号；抽查时故意把断言改错，确认会 FAIL（TC-0013 的口径） |
| 改动面大导致回归难归因 | 一次只做「字段 + irgen 位置」，`ast.c` 的结构体继承检查作为第二步；每步全量跑 |

## 验收标准

| # | 判据 | 检查方式 |
| --- | --- | --- |
| R1 | 三条语义诊断带 `文件:行:` | 手工编译三个用例，比对输出 |
| R2 | 全量不回归 | `.\test.ps1`（132/132） |
| R3 | 断言能红 | 故意写错行号，用例 FAIL 后改回 |
| R4 | 文档门禁全绿 | `check_docs` / `doc_version` / `docs_site` |
| R5 | GAP-04 关闭 | `07-traceability.md` 的状态改为「关闭」并写明覆盖范围 |

## 收口

- 状态：`Confirmed`（2026-11-17T16:52:00+08:00，用户选定「GAP-04 收尾」）
- 实现尚未开始：本轮在 TC-0013 收口后立卡，代码改动留到下一步，避免长会话末尾动 AST 结构。
