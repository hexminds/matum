---
title: Matum 编译器架构文档
doc_id: DESIGN-ARCH
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-21
source_of_truth: true
---

# Matum 编译器架构文档

**版本：** 1.0
**日期：** 2025-10-25
**项目地址：** `c:\Users\marcv\src\matum`

---

## 目录

1. [设计哲学](#1-设计哲学)
2. [系统架构](#2-系统架构)
3. [编译流程](#3-编译流程)
4. [数据结构](#4-数据结构)
   - 4.1 [C 版本数据结构](#41-c-版本数据结构)
   - 4.2 [自举版本数据结构](#42-自举版本数据结构)
5. [词法分析器](#5-词法分析器)
6. [语法分析器](#6-语法分析器)
7. [代码生成器](#7-代码生成器)
8. [自举流程](#8-自举流程)
9. [运行时系统](#9-运行时系统)
10. [关键实现细节](#10-关键实现细节)

---

## 1. 设计哲学

### 1.1 核心目标

Matum 是一个**自举编译器（Self-hosting Compiler）**，其核心目标是：

- **自举能力**：编译器自身可以用 matum 语言编写，并能成功编译自己
- **最小化依赖**：自举后的编译器不依赖 C 运行时进行源码读取（使用 stdin/stdout）
- **确定性输出**：连续两轮自编译产生完全相同的汇编代码（固定点验证）
- **跨平台后端**：支持 MASM（Windows）和 GAS（Linux）两种汇编方言

### 1.2 设计决策

| 决策 | 选择 | 原因 |
|------|------|------|
| 目标平台 | x86-64 Windows/Linux | 主流桌面/服务器平台 |
| 汇编方言 | MASM + GAS | 覆盖两大主流工具链 |
| 自举 I/O 方式 | stdin/stdout | 避免鸡生蛋问题（文件I/O需要运行时） |
| 函数参数传递 | 前 4 个寄存器、其余栈传递 | 遵循 Windows x64 调用约定 |
| 字符串类型 | String 切片（ptr+len） | 零拷贝、安全 |
| 全局变量初始化 | 支持 `int x = 0;` | 与 C 语言兼容 |

### 1.3 传统遵循

Matum 遵循经典编译器自举的传统做法：

```
阶段 0: C 编译器 (matumc.exe)     ← 用 MSVC/GCC 编译 C 源码
阶段 1: 自举编译器 (stage1.exe)   ← matumc.exe 编译 matumc.mtm
阶段 2: 固定点验证 (stage2.exe)   ← stage1.exe 编译 matumc.mtm
验证:    stage1.asm == stage2.asm  ← SHA256 完全一致
```

---

## 2. 系统架构

### 2.1 项目结构

```
matum/
├── src/                    # C 版本编译器源码
│   ├── main.c              # 入口：命令行解析、文件 I/O、构建流程
│   ├── tokens.c/h          # Token 类型定义
│   ├── lexer.c/h           # 词法分析器
│   ├── parser.c/h          # 语法分析器（递归下降）
│   ├── ast.c/h             # AST 节点定义与操作
│   ├── module.c/h          # 文件模块加载、导出检查与私有符号隔离
│   ├── codegen.c/h         # 代码生成入口（编排：AST → IR → 汇编）
│   ├── codebuf.c/h         # 汇编文本输出缓冲
│   ├── ir/                 # 三地址码（TAC / IR）中间表示
│   │   ├── ir.h/c          #   IR 数据结构、构造与释放
│   │   └── irgen.c/h       #   AST → 三地址码降级（符号/类型/重载解析）
│   ├── backend/            # 目标后端层：汇编方言 + 调用约定 + 平台内建
│   │   ├── backend.h/c     #   Backend 接口（vtable）与后端选择
│   │   ├── x64_common.c/h  #   x86-64 共享类型谓词与发射片段
│   │   ├── x64_ir.c/h      #   IR → x86-64 汇编发射（两种方言共用）
│   │   ├── backend_masm.c  #   Windows x64 MASM 后端（ml64）
│   │   └── backend_gas.c   #   Linux/MinGW GAS 后端
│   ├── utils.c/h           # 工具函数（文件读写等）
│   └── win_masm.c/h        # Windows 平台汇编+链接
├── src/lib/                # 系统库（matum 语言，按库名称导入）
│   ├── stdio.mtm           # 统一 I/O API
│   ├── stdio_win.mtm       # Windows 后端实现
│   ├── stdio_linux.mtm     # Linux 后端实现
│   ├── memory.mtm          # 内存原语与字符串视图
│   ├── buffer.mtm          # 动态容器
│   ├── fileio.mtm          # 文件 I/O
│   └── jsonc.mtm           # JSONC 解析器（import "jsonc";）
├── tests/                  # 测试用例
├── examples/               # 示例程序
├── matumc.mtm              # ★ 自举编译器源码（约3490行）
├── bootstrap.ps1           # 自举验证脚本
├── build.ps1               # C 版本构建脚本
└── matumc_boot.ps1         # 自举编译器包装脚本
```

### 2.2 编译管线

```
源码 (.mtm)
    │
    ▼
┌─────────────┐
│  词法分析器   │  Lexer → Token[]
│  (lexer)     │  识别关键字、标识符、字面量、运算符
└─────────────┘
    │
    ▼
┌─────────────┐
│  语法分析器   │  Parser → AST
│  (parser)    │  递归下降解析，构建抽象语法树
└─────────────┘
    │
    ▼
┌─────────────┐
│ 模块加载器    │  读取 AST 中的 import → 加载依赖模块
│ (module)     │  检查模块名、合并 AST、验证可见性并隔离私有符号
└─────────────┘
    │
    ▼
┌─────────────┐
│  IR 降级器    │  AST → 三地址码（TAC / IR）
│  (irgen)     │  符号收集、类型推断、重载/方法解析、字段偏移
└─────────────┘
    │
    ▼
┌─────────────┐
│  代码生成器   │  IR → .asm / .s
│ (x64_ir)     │  栈槽分配、调用约定、目标方言文本发射
└─────────────┘
    │
    ▼
┌─────────────┐
│  汇编器+链接器 │  ml64/link 或 as/ld
│  (外部工具)   │  → 可执行文件 (.exe)
└─────────────┘
```

### 2.3 双版本架构

Matum 目前包含 C 前端和自举前端两个实现。`module`、`import` / `export` 当前由 C 前端实现，自举前端尚不支持这些语法。

| 特性 | C 版本 (`src/`) | 自举版本 (`matumc.mtm`) |
|------|------------------|------------------------|
| 语言 | C11 | Matum |
| 行数 | ~2500 行 | 约3490 行 |
| 文件 I/O | 支持（fopen/fread） | 不支持（stdin only） |
| 命令行参数 | 支持 | 不支持 |
| 标准库注入 | 自动查找并拼接 | 用户手动包含 |
| 输出目标 | MASM + GAS | 仅 MASM |
| 非十进制整数字面量与 `_` 分隔符 | 支持（i64 范围） | 支持（i32 范围，超出按二进制补码截断） |
| 命名模块与文件模块 `module` / `import` / `export` | 支持 | 尚未支持 |

C 前端会递归解析导入文件，并将模块 AST 合并为一个编译单元；`module name;` 为当前文件指定唯一模块名。这不是独立目标文件或稳定的二进制模块 ABI。自举编译器源码 `matumc.mtm` 属于 `core` 模块。

#### 命名空间隔离

模块名用于隔离各模块的顶层符号：函数、全局变量、数组、结构体/类、枚举都会在合并前改名，形式为 `<规范化模块名>__<原名>`（模块名中的 `.`、`-` 等字符替换为 `_`）。因此两个模块可以定义同名函数、同名类型或同名枚举，互不覆盖；递归调用、方法所属类、字段类型、基类和 `new` 的类型名都会同步改写。

访问其他模块的符号有两种方式：

- 按原名：`import "math.mtm";` 后直接调用该模块 `export` 的函数或变量；若多个导入模块导出同名符号，报 ambiguous 错误。
- 限定名：`import "math.mtm" as m;` 后用 `m.add(...)`、`m.shared`，类型位置用 `m.Point`，枚举变体用 `m.Color.RED`，创建对象用 `new m.Point(...)`。未写 `as` 时默认别名是导入文件的主文件名（去掉 `.mtm`）；同一文件重复导入且别名相同会被合并，别名冲突或别名与本地声明重名会报错。

根模块（用户程序与标准库预置源）不做改名，以保持 `main`、`print` 等入口和运行时符号稳定。类型和枚举通过限定名或唯一导入名解析；模块内私有函数/变量仍只能在本模块内按原名使用，跨模块访问会报 private 错误。

### 2.4 库搜索路径

`import` 支持两种形式，两种都可以追加 `as <别名>`：

- 路径形式：`import "helpers.mtm";`，按导入文件所在目录解析（原有行为）。
- 库名称：`import "stdio";`，不含路径分隔符和扩展名，解析为库搜索路径中的 `<dir>/stdio.mtm`。

库搜索路径按以下顺序构建，先匹配先赢：

1. 命令行 `-L` / `--lib-path <dir>`，可重复；单个值可用 `;`（Windows）或 `:`（POSIX）分隔多个目录。
2. 环境变量 `MATUM_LIB_PATH`，分隔符同上。
3. `--config <file.json>` 配置文件，读取键 `"lib_paths"`（字符串数组）或 `"lib_path"`（字符串）；相对路径相对配置文件所在目录解析。
4. 内置默认值：`src/lib`、`../src/lib`、`../../src/lib`，以及可执行文件旁的 `src/lib`、`../src/lib`、`lib`。

标准库预置源（`stdio.mtm`、`stdio_win.mtm`、`memory.mtm` 等）也按同一搜索路径查找，因此把编译器与 `lib` 安装到任意目录后，只需设置 `MATUM_LIB_PATH`。显式 `MATUM_RUNTIME`（指向 `stdio.mtm` 的完整路径）优先于搜索路径。

`src/lib` 下的模块都是系统库，用户程序和其他库统一按库名称导入，例如 `import "jsonc";`。仓库的 `setup_env.ps1` 会把 `<repo>/src/lib` 追加到 `MATUM_LIB_PATH`，因此在任意工作目录下编译都能解析这些库。

> **名字解析分隔符（ADR-0017，Accepted，已实现）**：`::` 专用于限定名
> （Package / Module / Namespace / 类型 / 别名的静态名字链，如 `m::add`、`matum::memory::Page`、`Color::RED`），
> `.` 专用于成员访问（实例字段与方法，如 `p.x`、`p.sum()`）。判定口径：左侧是「名字/类型」用 `::`，
> 左侧是「值/实例」用 `.`。词法已加 `TOK_SCOPE`、双前端同步解析、存量写法已迁移（T-16 ③ 切片）；
> 旧 `m.add` 写法已升为 error。四层组织模型（Package / Namespace 逻辑层）本身仍属 T-16 后续切片。

---

## 3. 编译流程

### 3.1 C 版本完整流程

```c
// main.c 核心逻辑
int main(int argc, char **argv) {
    // 1. 解析命令行参数
    // 2. 读取输入文件
    // 3. 拼接标准库与用户源码
    // 4. 词法分析、语法分析 → 根 AST
    // 5. 递归加载 import 模块、校验可见性并合并 AST
    // 6. 代码生成 → .asm
    // 7. ml64 汇编 → .obj
    // 8. link 链接 → .exe
}
```

### 3.2 自举版本流程

```matum
// matumc.mtm 的 main()
int main() {
    init_tok_types();          // 初始化 token 类型常量

    // 从 stdin 读取全部源码
    src_len = 0;
    while (1) {
        int ch = getchar();
        if (ch < 0) { break; }
        src_buf[src_len] = ch;
        src_len = src_len + 1;
    }

    lex();                     // 词法分析
    tok_pos = 0;               // 重置 token 位置
    parse_program();           // 解析并生成汇编到 stdout
    return 0;
}
```

### 3.3 调用方式对比

```powershell
# C 版本：直接指定文件
.\matumc.exe input.mtm -o output.exe

# 自举版本：通过管道重定向
Get-Content input.mtm | .\bootstrap\stage2.exe > output.asm
ml64 output.asm && link output.obj ... → output.exe

# 或使用包装脚本
.\matumc_boot.ps1 input.mtm -Assemble
```

---

## 4. 数据结构

### 4.1 C 版本数据结构

#### 4.1.1 Token 结构

```c
// tokens.h
typedef enum {
    TOK_INT, TOK_CHAR, TOK_STRING_TYPE, TOK_VOID, TOK_EXTERN,
    TOK_IF, TOK_ELSE, TOK_WHILE, TOK_RETURN, TOK_CONTINUE, TOK_BREAK,
    TOK_IDENT, TOK_NUMBER, TOK_STRING,
    TOK_PLUS, TOK_MINUS, TOK_STAR, TOK_SLASH, TOK_PERCENT,
    TOK_ASSIGN, TOK_EQ, TOK_NE, TOK_LT, TOK_LE, TOK_GT, TOK_GE,
    TOK_AND, TOK_OR,
    TOK_SEMICOLON, TOK_COMMA, TOK_LPAREN, TOK_RPAREN,
    TOK_LBRACE, TOK_RBRACE, TOK_LBRACKET, TOK_RBRACKET,
    TOK_EOF, TOK_ILLEGAL
} TokenType;

typedef struct {
    TokenType type;
    char     *literal;      // 字面值字符串
    int       line;         // 所在行号
} Token;
```

#### 4.1.2 AST 节点类型

```c
// ast.h
typedef enum {
    AST_PROGRAM,        // 程序根节点
    AST_EXTERN_DECL,    // extern 函数声明
    AST_FUNC_DEF,       // 函数定义
    AST_BLOCK,          // 语句块 { ... }
    AST_VAR_DECL,       // 变量声明 int x [= expr];
    AST_ARRAY_DECL,     // 数组声明 int arr[size]
    AST_ASSIGN,         // 赋值 x = expr
    AST_ARRAY_ASSIGN,   // 数组赋值 arr[i] = expr
    AST_IF,             // if / else
    AST_WHILE,          // while
    AST_RETURN,         // return expr
    AST_CONTINUE,       // continue
    AST_BREAK,          // break
    AST_ASM,            // asm { ... } 内联汇编（原始文本透传）
    AST_EXPR_STMT,      // 表达式语句 func_call();
    AST_BINARY,         // 二元运算 a + b
    AST_UNARY,          // 一元运算 -a
    AST_NUMBER,         // 数字字面量
    AST_STRING,         // 字符串字面量
    AST_IDENT,          // 标识符
    AST_ARRAY_ACCESS,   // 数组访问 arr[i]
    AST_FUNC_CALL,      // 函数调用 f(args)
} ASTNodeType;

typedef enum {
    TYPE_INT, TYPE_CHAR, TYPE_STRING, TYPE_VOID
} VarType;
```

#### 4.1.3 AST 节点结构

```c
typedef struct ASTNode {
    ASTNodeType type;
    VarType var_type;

    // 程序/块级
    struct ASTNode **stmts;
    int stmt_count;

    // 函数定义
    char *func_name;
    VarType func_ret_type;
    struct ASTNode **params;
    VarType *param_types;
    int param_count;
    int *is_array_param;
    struct ASTNode *func_body;

    // 变量声明
    char *var_name;
    struct ASTNode *var_init;      // 初始化表达式或 NULL

    // 数组声明
    char *array_name;
    int array_size;

    // 赋值
    char *assign_name;
    struct ASTNode *assign_expr;

    // 控制流
    struct ASTNode *if_cond, *if_body, *else_body;
    struct ASTNode *while_cond, *while_body;
    struct ASTNode *expr;          // return/expr_stmt 的表达式

    // 表达式
    char *binary_op;
    struct ASTNode *left, *right;
    char *unary_op;
    struct ASTNode *unary_expr;
    char *value;                   // NUMBER/IDENT/STRING 的值

    // 函数调用
    char *call_name;
    struct ASTNode **args;
    int arg_count;
} ASTNode;
```

#### 4.1.4 函数上下文（降级与发射）

降级阶段（`src/ir/irgen.c`）只维护名字与类型信息，不含栈偏移：

```c
// irgen.c 内部结构
typedef struct {
    char name[64];
    char struct_name[64];
    VarType type;
    int is_array;
    int is_param;
    int is_string;
    int array_size;
} GenLocal;

typedef struct {
    GenLocal *locals;
    int count;
    int cap;
    IrFunc *fn;
    VarType ret_type;
    char ret_struct[64];
    int while_depth;
    int while_labels[32][2];  // [start, end] 标签对
} GenCtx;
```

栈槽在发射阶段（`src/backend/x64_ir.c`）按帧布局统一分配：

```c
typedef struct {
    const char *name;
    int  off;         // RBP 负偏移
    int  len_off;     // String 的 len 偏移（off+8）
    VarType type;
    const char *struct_name;
    int  is_array;
    int  is_param;
    int  is_string;
    int  is_sret;
    int  size;
} Slot;
```

#### 4.1.5 全局符号表与字面量池（C 实现）

C 版本的全局符号表（用户函数名、外部函数名、全局变量/数组、枚举常量、函数符号）与字符串/浮点字面量池全部采用**动态扩容**，没有固定条目数上限：

- 每个并行数组拥有独立的容量计数器，通过 `grow_array`（`src/utils.c`）按 2 倍增长；
- 结构体注册表（`ast.c`）与枚举注册表同理；
- 字面量标签（`matum_strN` / `matum_fltN`）单独分配，避免数组扩容后已返回给 AST 的指针失效；
- 容量不足时 `grow_array` 直接终止并报告，而不是像旧实现那样静默丢弃或复用第一条字面量。

> 自举版本（matumc.mtm）仍使用下表所示的固定大小数组。

### 4.2 自举版本数据结构

自举版本（matumc.mtm）用 matum 语言自身的数组模拟了上述 C 数据结构：

#### 4.2.1 Token 存储

```matum
int tok_types[65536];       // token 类型编号
int tok_str_start[65536];   // token 字面值在 str_pool 中的偏移
int tok_line[65536];        // token 所在行号
int tok_count;              // token 总数
int tok_pos;                // 当前位置
```

#### 4.2.2 字符串池

```matum
char str_pool[131072];     // 全局字符串存储
int str_pool_pos;           // 写入位置

// 操作函数：
int str_alloc(char s[])     // 分配字符串，返回偏移
void str_pool_get(int off, char out[])  // 读取字符串
int str_match(int off, char s[])        // 匹配字符串
```

#### 4.2.3 局部符号表

```matum
int loc_count;              // 局部变量数量
int loc_next;               // 下一个栈槽位
int loc_name[512];          // 名称在 str_pool 中的偏移
int loc_type[512];          // 类型: 0=int, 1=char, 2=void, 3=String
int loc_arr[512];           // 是否为数组: 0=否, 1=是
int loc_size[512];          // 数组大小
int loc_off[512];           // RBP 偏移
int loc_param[512];         // 是否为形参
```

#### 4.2.4 全局符号表

```matum
int glob_count;             // 全局变量数量
int glob_name[256];         // 名称偏移
int glob_type[256];         // 类型
int glob_arr[256];          // 是否为数组
int glob_size[256];         // 数组大小
int glob_init[256];         // 初始化值（仅已初始化时有效）
int glob_has_init[256];     // 是否有初始化: 0=无, 1=有
```

#### 4.2.5 函数表

```matum
int fn_count;               // 函数数量
int fn_name[256];           // 函数名偏移
int fn_ret[256];            // 返回类型
int fn_nparams[256];        // 参数个数
int fn_ptype[2048];         // 参数类型 [fn*8 + i]
int fn_parr[2048];          // 参数是否为数组
int fn_builtin[256];        // 是否为内置函数
```

#### 4.2.6 输出缓冲区

```matum
char out_buf[262144];      // 代码段输出 (.code)
char data_buf[131072];     // 已初始化数据段 (.data)
char bss_buf[131072];      // 未初始化数据段 (.data?)
char rodata_buf[262144];   // 只读数据段 (.const)
int out_len, data_len, bss_len, rodata_len;
```

---

## 5. 词法分析器

### 5.1 Token 类型映射

| 类别 | Token | 示例 |
|------|-------|------|
| 关键字 | TOK_INT, TOK_CHAR, TOK_VOID, TOK_STRING_TYPE | `int`, `char`, `void`, `String` |
| 控制流 | TOK_IF, TOK_ELSE, TOK_WHILE, TOK_RETURN... | `if`, `else`, `while`, `return` |
| 标识符 | TOK_IDENT | `main`, `myVar`, `printf` |
| 数字 | TOK_NUMBER | `42`, `0`, `-1`, `0xFF`, `0o17`, `0b1010`, `1_000_000` |
| 字符串 | TOK_STRING | `"Hello"` |
| 运算符 | TOK_PLUS..TOK_OR | `+`, `-`, `*`, `/`, `==`, `&&` |
| 分隔符 | TOK_SEMICOLON..TOK_RBRACKET | `;`, `,`, `(`, `)`, `{`, `}`, `[`, `]` |
| 结束 | TOK_EOF | 文件结束 |

### 5.2 词法规则

```
数字:     [0-9](_?[0-9])* | 0[xX][0-9a-fA-F](_?[0-9a-fA-F])*
          | 0[oO][0-7](_?[0-7])* | 0[bB][01](_?[01])*
标识符:   [a-zA-Z_][a-zA-Z0-9_]*
字符串:   "..." (支持转义 \n, \t, \\, \")
注释:     // 单行注释 (忽略到行尾)
空白:     空格/制表/换行 (跳过)
```

### 5.3 关键字识别

词法分析器先按标识符扫描，然后与关键字表比对：

```c
// C 版本：静态关键字表
static const struct { const char *name; TokenType type; } keywords[] = {
    {"int", TOK_INT}, {"char", TOK_CHAR}, ...
};
```

```matum
// 自举版本：在 init_tok_types() 中设置全局变量
TOK_INT = 1; TOK_CHAR = 2; ...
// lex_ident() 中比较 str_pool 中的名称
```

### 5.4 内联汇编的文本捕获

`asm` 是唯一不由常规关键字表处理的标识符：`read_ident` 识别出 `asm` 后转交 `read_asm_body`，后者跳过空白、要求紧跟 `{`，再按花括号深度扫描直到配对的 `}`，把中间文本整体复制成一个 `TOK_ASM` token。因此：

- 汇编文本中的分号、换行、`#` 等都不会被 matum 词法规则解释；
- `}` 缺失（直到文件结尾仍未闭合）或 `{` 缺失时，词法阶段直接报错；
- 语法分析器只需消费该 token，代码生成阶段原样写入输出缓冲。

---

## 6. 语法分析器

### 6.1 文法概览（EBNF）

```
program       := top_level*
top_level     := extern_decl | var_decl | func_def | array_decl
func_def      := type IDENT '(' params ')' block
params        := param (',' param)* | ε
param         := type IDENT ('[]')?
block         := '{' stmt* '}'
stmt          := var_decl | assign | if_stmt | while_stmt
               | return_stmt | expr_stmt | continue | break | asm_stmt
asm_stmt      := 'asm' ASM_TEXT (';')?
var_decl      := type IDENT ('=' expr)? ';'
               | type IDENT '[' NUMBER ']' ';'
assign        := IDENT '=' expr ';'
               | IDENT '[' expr ']' '=' expr ';'
if_stmt       := 'if' '(' expr ')' block ('else' block)?
while_stmt    := 'while' '(' expr ')' block
expr          := or_expr
or_expr       := and_expr ('||' and_expr)*
and_expr      := cmp_expr ('&&' cmp_expr)*
cmp_expr      := add_expr (('==' | '!=' | '<' | '<=' | '>' | '>=') add_expr)?
add_expr      := mul_expr (('+' | '-') mul_expr)*
mul_expr      := unary (('*' | '/') unary)*
unary         := '-' unary | primary
primary       := NUMBER | STRING | 'null'
               | 'address' '(' expr ')' | 'dereference' '(' expr ')'
               | 'cast' '(' type ',' expr ')'
               | 'to_int_type' '(' expr ')'
               | IDENT ('(' args ')' | '[' expr ']')? | '(' expr ')'
type          := primitive_type | 'pointer' '(' type ')'
```

### 6.2 类型系统

| 类型 | 大小 | 说明 |
|------|------|------|
| `int` | 4 字节 | 有符号 32 位整数 |
| `char` | 1 字节 | Unicode 码点 |
| `String` | 16 字节 | 切片 {ptr, len} |
| `void` | - | 无返回值 |
| `type[]` | 4×N 字节 | 数组（N 个元素） |
| `pointer(T)` | 8 字节 | 指向 `T` 的原始指针（可变 pointee，可写透），可嵌套 |
| `pointer(immut T)` | 8 字节 | 只读原始指针（pointee 不可写透），可空、可算术 |
| `ref(T)` | 8 字节 | 只读引用（不可写透），复用指针降级链路 |
| `mut ref(T)` | 8 字节 | 可变引用（可写透），独占性暂不强制 |

`const` 是正交于上表的「不可重赋值」限定符（`const T`），作用于任意类型的绑定：`const i32`、`const pointer(T)`、`const pointer(immut T)`、`const String` 均允许；`const` 关「绑定能否重赋值」、`immut` 关「pointee 能否写透」，两者正交（ADR-0033）。

指针通过显式操作使用，不使用 `*` 解引用语法：

```matum
let value: i32 = 42;
let p: pointer(i32) = address(value);
print(dereference(p));
dereference(p) = 99;
```

`address(x)` 支持变量、数组和数组元素；数组表达式可作为指向首元素的指针。
指针可与整数做加减，步长按 `T` 的大小缩放；相同非 `void` 指针相减得到
`isize`，比较仅支持 `==` 和 `!=`。`pointer(void)` 是不透明指针，不能解引用或
做指针算术。`null` 表示空指针。

`cast(T, value)` 支持指针与整数类型之间的显式转换。整数/地址转换不会验证地址
有效性，错误地址可能导致崩溃；Matum 当前不做生命周期或借用检查，程序员负责
保证指针在使用期间有效。

`to_i8(value)`、`to_u16(value)`、`to_i64(value)` 等是显式整数转换，
可用名称为 `to_i8`/`to_i16`/`to_i32`/`to_i64`、`to_u8`/`to_u16`/`to_u32`/`to_u64`、
`to_usize`/`to_isize`、`to_int`/`to_byte`/`to_char`。转换先按目标宽度截断，
再按目标类型的符号性解释：有符号目标补符号位，无符号目标补 0。
例如 `to_i8(300) == 44`、`to_u8(-1) == 255`。枚举值按 4 字节有符号整数处理，
可用 `to_number(v)`（等价于 `to_int`）把枚举值显式转换为 `int`，也可用其他 `to_*` 转换。
浮点实参同样可用这些函数转换为整数：`cvttsd2si` / `cvttss2si` 截断取整后再按目标宽度
截断与扩展，因此是**向零取整**（`to_i64(3.99) == 3`、`to_i32(-2.7) == -2`）。
整数或浮点到浮点的显式转换函数尚未实现；指针转换仍使用 `cast`。

整数算术的提升规则：

- rank 低于 32 位的类型提升到 `i32`（`u8`/`u16` 的值域可被 `i32` 完整表示，也提升为有符号 `i32`）；
- `u32` 参与 32 位运算时结果保持无符号（`u32`），与 `i32` 混合时无符号优先；
- 出现 64 位操作数时结果为 `i64`；若存在 `u64`/`usize` 操作数则结果为 `u64`
  （`u32` 与 `i64` 混合时按有符号 `i64`，因为 `i64` 能完整表示 `u32`）；
- 移位的宽度与符号性取决于左操作数，移位数 >= 32 时按 64 位执行；
- 无符号路径下 `/`、`%` 使用 `div`，`>>` 使用 `shr`，比较使用 `setb/setbe/seta/setae` 系列。

读取窄有符号类型时做符号扩展（`u8`/`u16` 做零扩展），因此 `i8` 变量取值 -1 时
加 1 得到 0，两个 `i16` 的 30000 相加在 `i32` 中结果为 60000；`u32` 的
`0 - 1` 回绕为 `4294967295`，赋给 `i64` 时零扩展而不是变成 -1。

`pointer(C)` 上的 `.field` 与 `.method()` 会自动按指针解引用（与 `self` 的派发方式一致），因此无需 `->` 之类的专用语法。

#### 6.2.1 指针与引用并存（ADR-0033）

2026-12-21 之前 Matum 只保留 `pointer(T)`、不引入引用类型；该结论已由 ADR-0033 推翻。现在引用类型与原始指针**并存**，构成四类别名语义：

| 类型 | 可变性 | 可空 | 算术 | 写透 |
|------|--------|------|------|------|
| `ref(T)` | 只读引用 | 否 | 无 | 禁止（`dereference(r) = x` 编译期报错） |
| `mut ref(T)` | 可变引用 | 否 | 无 | 允许 |
| `pointer(T)` | 可变原始指针 | 是（`null`） | 有 | 允许 |
| `pointer(immut T)` | 只读原始指针 | 是（`null`） | 有 | 禁止 |

引入引用的动机（ADR-0033）：在 OS / UEFI / 内核与库代码场景，`pointer(T)` 无法静态表达「只读、借用而非可操纵地址」——出参 / 输入输出参数只能用裸指针，无法区分「借用」与「拥有、可空、可算术的地址」。新增 `ref(T)` / `mut ref(T)`（对齐 Rust `&T` / `&mut T`）与 `pointer(immut T)`（对齐 `*const T`）补齐该表达。

边界与后续义务：

1. **复用指针降级链路**：引用运行时表示与 `pointer(T)` 相同（x64 8 字节地址），不新增 IR 指令，后端零改动。
2. **立即强制的写透禁止是纯类型检查**（等价 C `const T*`），在 irgen 一次性完成，无需借用检查器（I-03）。
3. **暂不强制**：`mut ref(T)` 独占性——留给后续借用检查器，现阶段允许别名可变引用。
4. **已裁定（ADR-0033 决策 8/9/10，2026-12-21）**：引用经 `borrow(x)` / `borrow_mut(x)` 创建（与 `address` 分家，安全操作、要求左值）；解引用显式 `dereference(r)`（作用于 `ref(T)`/`mut ref(T)` 为安全操作、作用于 `pointer(...)` 仍须 `unsafe`，不引入自动解引用）；重绑定默认可重赋值、`const` 禁止。
5. `const` 与 `immut` 正交：`const` 关「绑定能否重赋值」、`immut` 关「pointee 能否写透」，可任意组合（`const pointer(immut T)` = C `const T* const`）。
6. cast 纪律：`pointer(T)` → `pointer(immut T)` 隐式宽化；反向需显式 `cast(pointer(T), p)`。

### 6.3 运算符优先级（从低到高）

```
1. ||          逻辑或
2. &&          逻辑与
3. == != < <= > >=  比较
4. + -         加减
5. * / %       乘除取模
6. - (一元)    取负
```

---

## 7. 代码生成器

### 7.0 代码生成分层（AST → TAC → 汇编）

代码生成分三层，`codegen.c` 只做编排：

1. **`codegen.c`（编排层）**：`irgen_build(program)` 得到 IR，
   `x64_emit_program(ir, target)` 得到汇编文本，失败时返回 NULL。
   不含任何语义或平台分支。
2. **`ir/irgen.c`（AST → 三地址码）**：完成全部语义解析——符号收集
   （函数/重载/全局/枚举/结构体方法）、类型推断、重载与方法的候选打分、
   结构体字段偏移、数组元素大小与指针算术缩放。输出与平台无关的 IR：
   符号保存逻辑名，重载索引/用户函数/外部声明标志随指令携带。
3. **`backend/x64_ir.c`（IR → 汇编）**：以三地址码为输入，完成栈槽分配、
   调用约定落位、x86-64 指令选择，并按 `Backend` 描述的方言发射文本。

**三地址码形态**（`ir/ir.h`）：每条指令至多一个运算符、两个源操作数
（`a`、`b`）、一个目标（`dst`）；操作数为临时变量（`IRV_TEMP`）、局部变量
（`IRV_LOCAL`）、全局符号（`IRV_GLOBAL`）、立即数、字符串/浮点字面量索引、
函数符号与标签。指令集按语义动作划分：数据搬运（MOVE/LOAD/STORE/
LOAD_IND/STORE_IND）、数组与地址（LOAD_ARR/STORE_ARR/ELEM_ADDR/LEA）、
指针算术（PTR_ADD/PTR_SUB/PTR_DIFF）、运算与转换（BINOP/UNOP/CAST/
TOBOOL）、聚合操作（STRUCT_COPY/ZERO_MEM/NEW/DELETE）、控制流
（LABEL/JMP/JZ/RET）、调用（CALL/INTRINSIC）以及 `LOCAL_DECL`（帧布局
声明）与 `ASM`（内联汇编原文透传）。

降级阶段把复杂结构拆成简单三地址动作：结构体按值传参/返回化为地址 +
`STRUCT_COPY`；字段访问化为 `ADD_IMM` 求地址再 `LOAD_IND`；数组访问化为
`ELEM_ADDR` 再间接载入。所有平台相关命名（`mangle_*`）推迟到发射阶段。

`Backend` 结构（`src/backend/backend.h`）提供两种方言的差异：

- ABI 数据表：参数寄存器（32/64 位名）、寄存器槽数、栈上溢出参数基址、
  影子空间大小、I/O intrinsic 的栈帧布局；
- 文本发射钩子：符号命名（mangle）、全局符号寻址、OS I/O 原语、
  程序头/尾、函数标签/结束、数据段指令（.const/.data/.data? 等）。

现有后端：

| 后端 | 文件 | 说明 |
|------|------|------|
| Windows x64 MASM | `backend_masm.c` | ml64，Microsoft x64 ABI（RCX/RDX/R8/R9 + 32 字节影子空间） |
| Linux/MinGW GAS | `backend_gas.c` | GAS Intel 语法，序言按 SysV 寄存器（RDI/RSI/RDX/RCX/R8/R9）。已知限制：call 落位仍按 Microsoft x64 约定，完整 SysV 留待后续 |

新增目标（如 32 位 x86、macOS）只需添加一个新的后端文件并在
`backend_select()` 中登记，`x64_ir.c` 与 `irgen.c` 无需改动；
新增语言特性只需在 IR 指令集与 `irgen.c` 中扩展。

`x64_common.c/h` 存放两后端共享的 x86-64 类型谓词（type_size、
is_float_type 等）与寄存器级发射片段（结构体复制等）；
`codebuf.c/h` 为汇编文本输出缓冲。

### 7.1 目标架构：x86-64 Windows (MASM)

#### 7.1.1 调用约定

```
参数传递:
  第1参数 → RCX (32位: ECX)
  第2参数 → RDX (32位: EDX)
  第3参数 → R8  (32位: R8D)
  第4参数 → R9  (32位: R9D)
  第5+参数 → 栈上 [RSP+32], [RSP+40], ...

返回值:
  整数 → EAX/RAX
  String → RAX(ptr), RDX(len)
  结构体 → 隐藏 sret 指针：调用者把结果缓冲区地址作为第 0 个整数参数传入，
           被调函数返回时 RAX = 该地址

结构体按值参数:
  调用者传入实参地址，被调函数入口按字节复制到自己的栈槽。
  方法调用时 self 仍是第 1 个参数，sret 指针排在 self 之前。
  extern C 函数不支持结构体按值传参/返回（与 Windows C ABI 的寄存器拆分规则不一致）。

栈帧布局:
  高地址 ↓
  [RBP+16]  返回地址
  [RBP+8]   保存的 RBP
  [RBP]     ← RBP 指向这里
  [RBP-8]   局部变量 1
  [RBP-16]  局部变量 2 / String.len
  [RBP-24]  局部变量 3
  ...
  低地址 ↑  RSP
```

#### 7.1.2 函数序言/尾声

```asm
func PROC
    push rbp
    mov rbp, rsp
    sub rsp, N          ; N = 对齐(局部变量大小 + 影子空间, 16)

    ; ... 函数体 ...

    mov rsp, rbp
    pop rbp
    ret
func ENDP
```

#### 7.1.3 内存段划分

```
.code          ; 代码段（函数体）
.data          ; 已初始化数据（带初始值的全局变量）
.data?         ; BSS 未初始化数据（无初始值的全局变量/数组）
.const         ; 只读数据（字符串字面量）
```

### 7.2 代码生成策略

#### 7.2.1 表达式求值

所有表达式计算结果存放在 **EAX** 寄存器中：

```matum
// 加法: a + b
emit_var_addr(left);      ; 加载左操作数地址
mov eax, [rbp - left_off]
mov ecx, [rbp - right_off]
add eax, ecx              ; 结果在 EAX

// 字符串切片: 返回 {RAX=ptr, RDX=len}
lea rax, string_literal
mov edx, string_length
```

#### 7.2.2 变量访问

```
局部标量:  mov eax, [rbp - offset]
局部数组:  lea rax, [rbp - offset]  ; 返回指针
全局标量:  mov eax, [matum_g_name]
String:    mov rax, [rbp - ptr_off]  ; ptr 在 offset
            mov rdx, [rbp - len_off] ; len 在 offset+8
```

#### 7.2.3 函数调用

```matum
; 参数准备 (最多4个)
mov ecx, arg1_value      ; 第1参数
mov edx, arg2_value      ; 第2参数
mov r8d, arg3_value      ; 第3参数
mov r9d, arg4_value      ; 第4参数

; 调用
call function_name

; 清理影子空间 (40字节) + 可能的对齐
add rsp, shadow_size
```

### 7.3 Intrinsic 函数

某些函数由 codegen 直接内联生成，而非普通调用：

| Intrinsic | 功能 | 生成的指令 |
|-----------|------|------------|
| `__write_cp(c)` | 输出 Unicode 码点 | `_write(1, buf, utf8_len)` |
| `__write_byte(b)` | 输出原始字节 | `_write(1, &b, 1)` |
| `__read_byte()` | 读取一个字节 | `_read(0, &b, 1)` |
| `__str_len(s)` | 获取 String 长度 | `mov eax, edx` (从 RDX 取) |
| `__str_slice(s,a,b)` | 子切片 | 计算新 ptr 和 len |

---

## 8. 自举流程

### 8.1 三阶段模型

```
┌─────────────────────────────────────────────────────────────┐
│                     Bootstrap 流程                           │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  Stage 0: C 编译器                                           │
│  ┌──────────┐    ┌──────────┐    ┌──────────┐              │
│  │ MSVC/GCC │───▶│ matumc   │───▶│ matumc   │              │
│  │          │    │ .exe     │    │ .exe     │              │
│  └──────────┘    └──────────┘    └──────────┘              │
│       ▲                              │                      │
│       │ C 源码                       │ 编译 matumc.mtm      │
│  src/main.c                          ▼                      │
│  src/lexer.c                   ┌──────────┐                 │
│  src/parser.c                  │ stage1   │                 │
│  src/codegen.c                 │ .exe     │                 │
│                               └──────────┘                 │
│                                    │                         │
│                                    │ 编译 matumc.mtm         │
│                                    ▼                         │
│                               ┌──────────┐                 │
│                               │ stage1   │                 │
│                               │ .asm     │                 │
│                               └──────────┘                 │
│                                    │                         │
│                              ml64 + link                     │
│                                    │                         │
│                                    ▼                         │
│                               ┌──────────┐                 │
│                               │ stage2   │                 │
│                               │ .exe     │                 │
│                               └──────────┘                 │
│                                    │                         │
│                                    │ 编译 matumc.mtm         │
│                                    ▼                         │
│                               ┌──────────┐                 │
│                               │ stage2   │                 │
│                               │ .asm     │                 │
│                               └──────────┘                 │
│                                                             │
│  ════════════════════════════════════════════════════════  │
│                                                             │
│  固定点验证:                                                 │
│  SHA256(stage1.asm) == SHA256(stage2.asm) ?                 │
│       ✅ YES → 自举成功！stage2.exe 是真正的自举编译器        │
│       ❌ NO  → 两轮输出不一致，存在 bug                       │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

### 8.2 bootstrap.ps1 执行步骤

```powershell
# Step 1: 构建 C 版本编译器
cl /O2 src/*.c /Fe:matumc.exe

# Step 2: 用 C 编译器编译自举源码
matumc.exe matumc.mtm -o bootstrap/stage1.exe

# Step 3: 用 stage1 编译自身，生成汇编
stage1.exe < matumc.mtm > bootstrap/stage1.asm

# Step 4: 汇编 stage1.asm 得到 stage2.exe
ml64 stage1.asm
link stage1.obj ... → stage2.exe

# Step 5: 用 stage2 编译自身，生成汇编
stage2.exe < matumc.mtm > bootstrap/stage2.asm

# Step 6: 比较两份汇编
SHA256(stage1.asm) vs SHA256(stage2.asm)
```

### 8.3 固定点验证的意义

固定点验证通过意味着：

1. **行为确定性**：编译器的输出完全确定，无随机因素
2. **语义一致性**：C 版本和自举版本的编译结果一致
3. **可丢弃 C 依赖**：理论上可以删除 C 源码，只用 matumc.mtm 维护

---

## 9. 运行时系统

### 9.1 标准库架构

```
lib/
├── stdio.mtm          # 统一 API（平台无关）
│   ├── putchar(c)     # 输出字符
│   ├── print_int(n)   # 输出整数
│   ├── print_str(s)   # 输出字符串
│   ├── println()      # 输出换行
│   ├── println(v)     # 输出 int / i64 / f64 / String 后换行（u32 实参选择 i64 重载）
│   ├── print(v)       # 输出 int / i64 / f64 / String（u32 走 i64 重载按无符号十进制；f64 去尾随零，最多 6 位小数）
│   ├── getchar()      # 读取字符
│   └── puts(s)        # 输出字符串+换行
│
├── stdio_win.mtm      # Windows 后端
│   ├── __io_init()    # 初始化控制台 UTF-8
│   ├── __io_putc(c)   # 输出码点
│   ├── __io_putb(b)   # 输出字节
│   └── __io_getb()    # 读取字节
│
└── stdio_linux.mtm    # Linux 后端（类似接口）
```

### 9.2 外部依赖

编译生成的程序链接以下库：

| 库 | 用途 |
|----|------|
| `kernel32.lib` | Windows API (SetConsoleCP, etc.) |
| `libcmt.lib` | C 运行时 (_write, _read, printf) |
| `libvcruntime.lib` | VC++ 运行时 |
| `oldnames.lib` | POSIX 兼容层 |

### 9.3 内置函数注册

自举编译器在启动时注册内置函数：

```matum
void init_builtins() {
    g_main_name = str_alloc_str("main");

    // 这些函数由标准库提供，不需要生成代码
    fn_add(str_alloc_str("str_len"), 0);    fn_builtin[f] = 1;
    fn_add(str_alloc_str("print_str"), 2);   fn_builtin[f] = 1;
    fn_add(str_alloc_str("print_chars"), 2); fn_builtin[f] = 1;
    fn_add(str_alloc_str("print_int"), 2);   fn_builtin[f] = 1;
    fn_add(str_alloc_str("println"), 2);     fn_builtin[f] = 1;
    fn_add(str_alloc_str("print"), 2);       fn_builtin[f] = 1;
    fn_add(str_alloc_str("putchar"), 2);     fn_builtin[f] = 1;
    fn_add(str_alloc_str("getchar"), 0);     fn_builtin[f] = 1;
}
```

---

## 10. 关键实现细节

### 10.1 参数传递（寄存器 / 栈溢出）

前 4 个整数或指针参数通过 RCX、RDX、R8、R9 传递；第 5 个及之后由调用者写入
`[RSP+32]` 起的栈槽，被调函数在序言中从 `[RBP+48]` 起读取。普通函数与方法调用
（`self` 计入第 1 个参数）使用同一规则。

- String 占 2 个整数槽（ptr、len）。
- 结构体按值参数占 1 个槽，槽中保存实参地址，由被调函数在入口复制到自己的栈槽。
- 结构体按值返回额外占用第 0 个整数槽（sret 指针），因此可用的寄存器参数槽相应减少 1。

### 10.2 全局变量初始化

**区分 BSS 和 DATA 段**：

```matum
// 已初始化 → .data 段
int __io_ready = 0;    → .data: DWORD 0

// 未初始化 → .data? 段 (BSS)
int TOK_EOF;            → .data?: DWORD ?

// 数组 → .data? 段
int tok_types[65536];   → .data?: DWORD 65536 DUP (?)
```

**判断逻辑**：
```matum
if (glob_has_init[g] == 1) {
    // 输出到 .data 段，值为 glob_init[g]
} else if (glob_type[g] == 3 || glob_arr[g] == 1) {
    // String 或数组 → .data? 段
} else {
    // 未初始化标量 → .data? 段
}
```

### 10.3 String 切片设计

String 不是以 null 结尾的 C 字符串，而是**胖指针（fat pointer）**：

```
String = { ptr: *u8, len: i32 }

内存布局 (16 字节):
  [offset]     : ptr (8 字节, 指向 UTF-8 数据)
  [offset+8]   : len (4 字节, 字节数)
  [offset+12]  : padding (4 字节对齐)
```

**优势**：
- O(1) 获取长度
- 安全（自带边界）
- 零拷贝子切片

### 10.4 栈帧管理

每个函数的栈帧大小在代码生成时动态计算：

```matum
// 局部变量分配
int alloc_tmp(int bytes) {
    g_frame = g_frame + align8(bytes);
    return g_frame;  // 返回 RBP 负偏移
}

// String 占 16 字节 (ptr + len)
// 普通 int/char 占 8 字节 (对齐)
// 数组占 4*N 字节 (向上对齐到 8)
```

### 10.5 标签和跳转管理

```matum
int g_label;              // 全局标签计数器
int g_loop_depth;         // 当前循环嵌套深度
int g_loop_start[32];     // 各层循环起始标签
int g_loop_end[32];       // 各层循环结束标签

int new_label() {
    g_label = g_label + 1;
    return g_label;
}

void emit_jmp(int l) {
    out_append("    jmp matum_L");
    out_append_int(l);
    out_append("\n");
}
```

---

## 附录 A：文件索引

| 文件 | 行数 | 描述 |
|------|------|------|
| `src/main.c` | ~200 | 入口、命令行解析、构建流程 |
| `src/tokens.c/h` | ~100 | Token 定义 |
| `src/lexer.c/h` | ~330 | 词法分析器 |
| `src/parser.c/h` | ~560 | 语法分析器 |
| `src/ast.c/h` | ~340 | AST 节点 |
| `src/codegen.c/h` | ~40 | 代码生成入口（编排 AST → IR → 汇编） |
| `src/ir/ir.c/h` | ~260 | 三地址码数据结构、构造与释放 |
| `src/ir/irgen.c/h` | ~2000 | AST → 三地址码降级（符号/类型/重载解析） |
| `src/backend/x64_ir.c/h` | ~1770 | IR → x86-64 汇编发射（两种方言共用） |
| `src/codebuf.c/h` | ~50 | 汇编文本输出缓冲 |
| `src/backend/backend.h/c` | ~120 | 目标后端接口（Backend vtable）与后端选择 |
| `src/backend/x64_common.c/h` | ~130 | x86-64 共享类型谓词与发射片段 |
| `src/backend/backend_masm.c` | ~400 | Windows x64 MASM 后端 |
| `src/backend/backend_gas.c` | ~270 | Linux/MinGW GAS 后端 |
| `src/utils.c/h` | ~50 | 工具函数 |
| `src/win_masm.c/h` | ~150 | Windows 汇编+链接 |
| `matumc.mtm` | 1888 | 自举编译器源码 |
| `src/lib/stdio.mtm` | ~120 | 标准 I/O 库 |
| `src/lib/stdio_win.mtm` | ~35 | Windows 后端 |

## 附录 B：测试覆盖

测试套件按目录自动发现（`test.ps1` 递归查找 `tests/*/test.ps1`），每个套件由 `meta.json` 提供中英文名称与排序，用例在套件自己的 `test.ps1` 中声明。

| 套件 | 测试内容 |
|------|---------|
| `basics` | 语法基础、HelloWorld |
| `control_flow` | if/while/break/continue |
| `functions` | 函数定义、调用、重载解析 |
| `arrays` / `strings` | 数组声明与访问、String 切片 |
| `datatypes` | 整数/浮点类型、转换、格式化输出、全局变量 |
| `types` / `class` | 类型系统与类/结构体 |
| `io` / `libpath` | 标准输入输出、库搜索路径 |
| `memory` / `modules` / `jsonc` | 内存库、模块导入、JSONC 解析 |
| `bootstrap` | 自举固定点与自举版本回归 |
| `limits` | 符号表/字面量池规模上限（数百个函数、全局变量、枚举常量与字面量） |
