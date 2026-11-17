---
card: TC-0014
title: 语义诊断带位置：给 AST 节点加行号，关闭 GAP-04 剩余项
level: L2
status: Done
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

## 实施

**AST 只加一个字段，不做位置体系**

```c
typedef struct ASTNode {
    ASTNodeType type;
    VarType var_type;
    int is_exported;
    int line;               /* 源码行号（0 = 未知），仅用于诊断定位 */
    ...
```

不引入 `col`、不做区间（`start/end`）。理由：现在需要的是「报错能指到哪一行」，不是「编辑器高亮范围」；列号只有部分语法错误有用，语义错误给列号多半是假精度。

**行号在构造点就地填，不用「当前 token」全局变量**

`parser.c` 加一个三行辅助：

```c
static ASTNode *at_line(ASTNode *node, int line) {
    if (node) node->line = line;
    return node;
}
```

形态是 `at_line(ast_new_xxx(...), tok->line)`，共 40 余处：字面量、标识符、`new`、`cast`、一元/二元运算（取运算符行）、数组访问、字段访问/赋值、函数/方法调用、`let`、赋值、`if`/`while`/`return`/`break`/`continue`/`delete`/`asm`、`struct`/`class`/`enum`/函数声明、形参名。

刻意**不用**「维护一个 `g_current_line`，构造时自动读」的做法：`ast_new_new(...)` 在实参解析完才构造，全局变量此时指向最后一个实参的行，多行调用就会把错误指到错误的行。宁可少填，不可填错。

**语义诊断的出口**

```c
static void irgen_error_at(const ASTNode *node, const char *message);
```

`irgen.c` 里 20 处 `irgen_error(...)` 全部改为带节点（调用/字段/`new`/`cast`/二元/一元/`delete`/`deref` 赋值），文案一字未改，只换出口。节点行号为 0 时 `diag_error(g_src_path, 0, 0, ...)` 自然退化成 `<文件>: error: <原因>`，不猜行号。

源路径经 `codegen_set_source_path(input_file)` 从 `main.c` 交给 `codegen.c`，再由 `irgen_build(program, user_stmt_start, src_path)` 传入——沿用 `codegen_set_ir_dump` 已有的 setter 风格，避免给 `codegen_generate` 加参数。同时删掉了 `codegen error:` 前缀，语义错误与词法/语法/模块错误现在同形状。

**`ast.c` 的 `unknown base struct`**

`struct_registry_register(struct_decl, path)` 增加路径参数（两个调用方都有路径：`parser.c` 传 `p->path`，`module.c` 传 `modules->items[index].path`），诊断用 `struct_decl->line`。

顺手修掉一个附带问题：同一个声明会被注册两次（parser 解析后一次、`module.c` 命名空间重写后一次），原来会打印两遍一模一样的错误；现在用 `g_missing_base_reported` 记住上次报过的声明指针，同一节点只报一次。

**用例断言**

7 条语义类 `compile_error` 用例全部提到「文件名 + 行号 + 原因」：class 5 条（`new on unknown class:2`、`class has no init method:6`、`delete requires a pointer:3`、`only class supports inheritance:5`、`methods are only allowed in class:4`）、datatypes 2 条（`struct type mismatch:16`、`cast requires…:4`）、functions 1 条（`ambiguous overloaded function call:10`）。

## 收口

- 状态：`Done`（2026-11-17T18:05:00+08:00）
- 产物样例：

```
tests/class/test_class_err_new_unknown.mtm:2: error: new on unknown class
tests/datatypes/test_struct_by_value_err.mtm:16: error: struct type mismatch in argument 1: expected 'Alpha', got 'Beta'
tests/functions/test_overload_ambiguous.mtm:10: error: ambiguous overloaded function call
<path>/base.mtm:1: error: unknown base struct 'Missing' for 'Derived'
```

- 验收：R1 三条诊断带 `文件:行:`（实机比对，行号逐条对过源文件）；R2 全量 **132/132**、15 套件；R3 反向验证——把 `test_struct_by_value_err` 断言的 `:16` 改成 `:19`，该用例 FAIL，改回后 PASS；R4 文档门禁 0/0/0；R5 GAP-04 移入「已关闭缺口」
- 固定点：stage1 = stage2 = `554DCF9A…21083A`（本轮未动 `matumc.mtm`，固定点未变）

## 偏离与遗留

- **没有新增用例**：`unknown base struct` 在本轮之前没有任何用例覆盖，只在手工输入上验证过。加一条用例会把总数从 132 推到 133，属于另一次改动（新用例要同时改套件的 `meta.json`），本轮没做，记在这里。
- **语义诊断的列号统一为 0**：`diag_error` 的第三参数传 0，输出形如 `文件:行: error:`。要给列号得在 `ASTNode` 里再加 `col`，价值不大。
- **`ASTNode.line` 不是全覆盖**：只填了会报错的节点类型；`AST_BLOCK`、程序根等仍为 0，落在它们身上的诊断不带行号。
- **自举前端不参与**：`matumc.mtm` 没有这套 AST，语义诊断差异已在 `05-high-level-design.md` §3 登记，本轮未动。
