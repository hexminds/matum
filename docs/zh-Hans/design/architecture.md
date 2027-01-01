---
title: Matum 编译器架构文档
doc_id: DESIGN-ARCH
version: 0.6
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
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
├── tools/                  # Python 3 构建、测试、自举与门禁脚本（build/test/bootstrap/verify.py）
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

> 实现细节已拆出至 [`docs/implementation/compiler-internals.md`](../../implementation/compiler-internals.md) §1。

## 4. 数据结构

> 实现细节已拆出至 [`docs/implementation/compiler-internals.md`](../../implementation/compiler-internals.md) §2。

## 5. 词法分析器

### 5.1 Token 类型映射

> 实现细节已拆出至 [`docs/implementation/compiler-internals.md`](../../implementation/compiler-internals.md) §3。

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

> 实现细节已拆出至 [`docs/implementation/compiler-internals.md`](../../implementation/compiler-internals.md) §3。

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

> 实现细节已拆出至 [`docs/implementation/compiler-internals.md`](../../implementation/compiler-internals.md) §4（权威阶段与 ABI 契约见 [`docs/low-level-design.md`](../low-level-design.md)）。

## 8. 自举流程

> 执行步骤与脚本（`python tools/bootstrap.py`）已拆出至 [`docs/implementation/compiler-internals.md`](../../implementation/compiler-internals.md) §5，完整操作手册见 [`docs/reference/bootstrap-guide.md`](../../reference/bootstrap-guide.md)。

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

> 实现细节已拆出至 [`docs/implementation/compiler-internals.md`](../../implementation/compiler-internals.md) §6。

## 10. 关键实现细节

> 已全部迁出至 [`docs/implementation/compiler-internals.md`](../../implementation/compiler-internals.md) §6（参数传递、全局初始化、`String` 切片、栈帧与标签管理）。

## 附录：文件索引与测试覆盖

> 源码地图见 [`docs/getting-started.md`](../../getting-started.md) §3，最新测试覆盖与运行数字见 [`docs/development-status.md`](../../development-status.md) 与 [`docs/traceability.md`](../../traceability.md)。

