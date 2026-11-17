---
card: TC-0013
title: 诊断格式统一：文件:行[:列]: error: 原因（T-07）
level: L2
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-17T16:19:14+08:00
related_requirements: [FR-24, NFR-06]
related_adr: []
related_risks: [RISK-14]
---

# TC-0013 诊断格式统一

## 背景

`06-low-level-design.md` §6 的诊断契约要求「文件路径、行号、原因描述」三件套，但实现只做到一半：

- 词法/语法错误只有行号列号，**没有文件名**：`parse error at line 3 col 11: invalid binary literal '0b102'`。一个 `import` 链里报错时，用户看不出是哪个文件。
- 模块错误只有一句 `module error: ...`，文件名藏在句子里或干脆没有：`module error: symbol 'x' is private`。
- 语义错误（`ast.c` / `irgen.c`）连位置都没有：`codegen error: new on unknown class`。
- 自举前端的格式又是第三种：`lexer error: invalid hexadecimal literal at line 3`，且输出走 stdout。

`07-traceability.md` 的 GAP-04 记的就是这件事：`compile_error` 用例的断言颗粒度不齐，多数只断言一句话，行号没进断言——格式没统一之前，行号断言写了也不稳定。

## 目标

1. 有源位置可用的诊断统一为 `<文件>:<行>:<列>: error: <原因>`；没有列号时 `<文件>:<行>: error: <原因>`。
2. 文件与列号缺失时逐级降级（`<文件>: error: …`），不得输出没有原因的描述。
3. 不提供源位置的工具链/命令行错误（找不到配置文件、`ml64` 超时等）保持 `error: <原因>`，不硬造一个假位置。
4. 自举前端与 C 前端同一形状，差异登记到 `05-high-level-design.md` §3。
5. 把一档 `compile_error` 用例的断言从「一句话」提到「文件名 + 行号 + 原因」（GAP-04 的收口口径）。

## 范围（白名单）

- `src/utils.c` / `src/utils.h`：新增统一出口 `diag_error(file, line, col, fmt, ...)`
- `src/lexer.c` / `src/lexer.h`：`Lexer` 增加 `path` 字段，`lexer_new(source, path)`
- `src/parser.c` / `src/parser.h`：`Parser` 增加 `path` 字段，`parser_new(tokens, count, path)`，24 处诊断改出口
- `src/module.c`：18 处诊断改出口并带上所属模块路径；`parse_module_source` 传路径
- `src/main.c`：三处调用点补路径，`parse_source_to_ast` 增加 `path` 参数
- `matumc.mtm`：新增 `diag_begin(line)`，三处诊断改为同一形状
- `tests/basics/test.ps1`、`tests/asm/test.ps1`、`tests/modules/test.ps1`：8 条断言行号
- 文档：`05-high-level-design.md` §3、`06-low-level-design.md` §6、`07-traceability.md` GAP-04、`plan/roadmap.md` T-07、`plan/status.md`

不允许改动：`src/ir/*`、`src/backend/*`、`src/ast.c`、`src/ast.h`、`src/platform/*`、`tests/scripts/test_runner.ps1`、其他套件。

## 验收标准

| # | 判据 | 检查方式 |
| --- | --- | --- |
| R1 | 词法/语法错误带 `文件:行:列` | 手工编译坏输入，肉眼比对 |
| R2 | 模块错误带 `文件:`，且不再重复「in '<file>'」 | 编译 `modules/*` 的 8 条错误用例 |
| R3 | 自举前端输出同一形状 | `bootstrap/stage1.exe` 编译坏输入 |
| R4 | 全量测试不回归 | `.\test.ps1` |
| R5 | 自举固定点仍自洽 | `.\bootstrap.ps1 -NoClean` |
| R6 | 加固后的断言行号真的能失败 | 故意改错行号，确认用例转红 |

## 实际做法

**统一出口**（`src/utils.c`）：

```c
void diag_error(const char *file, int line, int col, const char *fmt, ...);
```

按 `file[:line[:col]]: error: <原因>` 拼前缀；`file` 为空时退化为 `line:col: error:`，`line <= 0` 时退化为 `error: <原因>`。原因文本不带换行，由函数补。

**路径如何到达诊断点**：`Lexer` 与 `Parser` 各加一个不拥有所有权的 `path` 指针。`main.c` 传用户输入路径与 `runtime_path`（`src/lib/stdio.mtm`），`module.c` 传 `canonical_path`。这样 `import` 链里的每个文件都有自己的名字，不需要全局变量。

**消息体保留原来的中文/英文措辞**，只去掉 `parse error at line %d col %d: ` 这类自带定位的前缀——`ExpectErrors` 断言的是原因片段，措辞不动就不会连环改用例。

**模块错误的冗余去除**：原先 `module error: unknown type 'x' in '<file>'` 的尾部路径与新的前缀重复，改成 `'<file>': error: unknown type 'x'`；只有「对方模块」的路径（private 定义处、duplicate 的另一份）才留在原因里。

**自举前端**（`matumc.mtm`）：新增

```
function diag_begin(line: int): void {
    if (src_name[0] != 0) { print_chars(src_name, 0); print_str(":"); }
    print_int(line);
    print_str(": error: ");
}
```

`src_name` 由 `read_file_arg` 的汇编部分填好（dword 步长、零结尾），`print_chars` 正好按零结尾打印，所以文件名不需要额外拷贝。三处诊断（非法数字字面量、`expect_tok`、负数前缀进制字面量）改为 `diag_begin(行号)` + 原因。

## 收口

- 状态：`Done`（2026-11-17T16:19:14+08:00）
- 产物样例：

```
tests/basics/test_invalid_literal.mtm:3:11: error: invalid binary literal '0b102'
C:\...\tests\modules\cycle_a.mtm: error: circular import
bootstrap/stage1.exe 对同一输入： ...\s1bad.mtm:2: error: invalid hexadecimal literal
```

- 验证：R1–R6 全过；全量 **132/132**、15 套件；固定点 stage1 = stage2 = `554DCF9A…21083A`（因 `matumc.mtm` 源码变化而更新，自洽性不变）
- GAP-04 关掉一半：8 条用例已断言行号，剩余未断言的是语义类（见「已知边界」）

## 偏离与遗留

- **顺序偏离**：本轮先实施后补卡。`AGENTS.md` §3 要求 L2 先有 `Confirmed` 卡片再动手，实际是我在用户选定「做 T-07」后直接进入实现。卡按实际内容回填，未伪造前置确认。
- **语义诊断没有位置**：`ast.c` 的「unknown base struct」与 `irgen.c` 的 `codegen error: ...`（`new on unknown class`、结构体实参类型不匹配、重载歧义）走的是 AST/IR 层，而 `ASTNode` **没有行号字段**。要补位置得先给 AST 节点加 `line` 并在 parser 里逐节点填，属另一次改动（涉及 `ast.h`、`parser.c` 全量构造点）。已登记在 GAP-04 的剩余项里。
- **通道差异未统一**：C 前端诊断走 stderr，自举前端走 stdout（`print_str` 即 `printf`）。形状统一了，通道没统一——`matumc.mtm` 没有 stderr 通道，要改得动它的汇编前置代码。
- **列号只在词法/部分语法错误里有**：`parser.c` 有 6 处只记行号，未补列。
