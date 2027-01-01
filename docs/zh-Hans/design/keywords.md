---
title: Matum 语言关键字参考
doc_id: DESIGN-KEYWORDS
version: 0.13
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# Matum 语言关键字参考

**版本：** 1.1
**日期：** 2026-10-29
**源文件后缀：** `.mtm`

---

## 目录

- [Matum 语言关键字参考](#matum-语言关键字参考)
  - [目录](#目录)
  - [1. 类型关键字](#1-类型关键字)
    - [1.1 原始整数类型](#11-原始整数类型)
    - [1.2 浮点类型](#12-浮点类型)
    - [1.3 其他原始类型](#13-其他原始类型)
    - [1.4 向后兼容别名](#14-向后兼容别名)
    - [1.5 引用与只读指针类型](#15-引用与只读指针类型)
  - [2. 控制流关键字](#2-控制流关键字)
    - [2.1 内联汇编 `asm`](#21-内联汇编-asm)
  - [3. 声明关键字](#3-声明关键字)
  - [4. 内存管理关键字](#4-内存管理关键字)
    - [4.1 new：堆分配与 init 构造](#41-new堆分配与-init-构造)
    - [4.2 delete：释放堆对象](#42-delete释放堆对象)
  - [5. 运算符](#5-运算符)
    - [5.1 算术运算符](#51-算术运算符)
    - [5.2 比较运算符](#52-比较运算符)
    - [5.3 位运算符](#53-位运算符)
    - [5.4 逻辑运算符](#54-逻辑运算符)
    - [5.5 赋值运算符](#55-赋值运算符)
    - [5.6 整数宽度与符号](#56-整数宽度与符号)
    - [5.7 显式转换](#57-显式转换)
  - [6. 分隔符](#6-分隔符)
  - [7. 字面量](#7-字面量)
    - [7.1 数字字面量](#71-数字字面量)
    - [7.2 字符串字面量](#72-字符串字面量)
    - [7.3 布尔字面量](#73-布尔字面量)
  - [8. 注释](#8-注释)
  - [9. 语法概览](#9-语法概览)
    - [9.1 程序结构](#91-程序结构)
    - [9.2 变量声明](#92-变量声明)
    - [9.3 函数定义](#93-函数定义)
    - [9.4 完整示例](#94-完整示例)
  - [附录：关键字速查表](#附录关键字速查表)

---

## 1. 类型关键字

### 1.1 原始整数类型

| 关键字 | 含义 | 大小（字节） | 值范围 | x86-64 MASM 类型 |
|--------|------|:---:|---------|-------------------|
| `i8`   | 8 位有符号整数 | 1 | -128 ~ 127 | BYTE |
| `i16`  | 16 位有符号整数 | 2 | -32,768 ~ 32,767 | WORD |
| `i32`  | 32 位有符号整数 | 4 | -2,147,483,648 ~ 2,147,483,647 | DWORD |
| `i64`  | 64 位有符号整数 | 8 | -2⁶³ ~ 2⁶³-1 | QWORD |
| `u8`   | 8 位无符号整数 | 1 | 0 ~ 255 | BYTE |
| `u16`  | 16 位无符号整数 | 2 | 0 ~ 65,535 | WORD |
| `u32`  | 32 位无符号整数 | 4 | 0 ~ 4,294,967,295 | DWORD |
| `u64`  | 64 位无符号整数 | 8 | 0 ~ 2⁶⁴-1 | QWORD |

**示例：**

```matum
function main(): int {
    let a: i8 = 127;
    let b: i16 = 32000;
    let c: i32 = -100000;
    let d: i64 = 99999999999;
    let e: u8 = 255;
    let f: u16 = 65535;
    let g: u32 = 2147483647;
    let h: u64 = 9223372036854775807;
    return 0;
}
```

### 1.2 浮点类型

| 关键字 | 含义 | 大小（字节） | 精度 | x86-64 MASM 类型 |
|--------|------|:---:|------|-------------------|
| `f32`  | 单精度浮点数（IEEE 754 binary32） | 4 | ~7 位有效数字 | DWORD |
| `f64`  | 双精度浮点数（IEEE 754 binary64） | 8 | ~15 位有效数字 | QWORD |

**示例：**

```matum
function circle_area(radius: f64): f64 {
    return 3.141592653589793 * radius * radius;
}
```

**隐式转换**：浮点与整数、`f32` 与 `f64` 之间在 `let` 初始化、赋值、数组元素赋值、`return` 和函数实参位置按目标类型自动转换；混合宽度二元运算把操作数统一到较宽一侧（`f64` 优先）。浮点比较与 `&&` / `||` 的结果是 `i32` 的 `1` / `0`。

**字面量宽度推断**：带指数或小数位超过 7 位的浮点字面量按 `f64`，否则取可精确表示的最窄宽度（优先 `f32`）；与目标类型不同时自动转换。

### 1.3 其他原始类型

| 关键字 | 含义 | 大小（x86-64） | 说明 |
|--------|------|:---:|------|
| `bool`  | 布尔值 | 1 | 值为 `0`（假）或 `1`（真）；没有 `true` / `false` 字面量 |
| `byte`  | 字节 | 1 | `u8` 的别名，语义上表示原始字节数据 |
| `usize` | 无符号指针大小整数 | 8 | x86-64 上为 64 位，用于数组索引、大小 |
| `isize` | 有符号指针大小整数 | 8 | x86-64 上为 64 位，用于指针差值 |
| `void`  | 空类型 | — | 仅用于函数返回类型，表示无返回值 |

**示例：**

```matum
function is_even(n: i32): bool {
    if (n % 2 == 0) {
        return 1;
    }
    return 0;
}

function first_byte(data: byte[]): byte {
    return data[0];
}
```

### 1.4 向后兼容别名

| 别名 | 等价于 | 说明 |
|------|--------|------|
| `int`    | `i32`  | 32 位有符号整数，兼容旧代码 |
| `char`   | `i8`   | 8 位有符号整数，兼容旧代码 |
| `byte`   | `u8`   | 8 位无符号整数 |
| `word`   | `u16`  | 16 位无符号整数 |
| `dword`  | `u32`  | 32 位无符号整数 |
| `qword`  | `u64`  | 64 位无符号整数 |
| `short`  | `i16`  | 16 位有符号整数 |
| `long`   | `i64`  | 64 位有符号整数 |
| `String` | —      | 字符串类型（内置） |
| `string` | —      | 字符串类型（`String` 的小写形式） |

这些名称与对应的定宽整数类型具有相同的类型身份；使用别名不会创建新的整数类型。

### 1.5 引用与只读指针类型

| 关键字 | 含义 | 大小（x86-64） | 说明 |
|--------|------|:---:|------|
| `ref(T)` | 只读引用 | 8 | 不可写透（`dereference(r) = x` 编译期报错）；运行时为 8 字节地址，复用指针降级链路；对齐 Rust `&T` |
| `mut ref(T)` | 可变引用 | 8 | 可写透；独占性暂不强制（留给后续借用检查器）；对齐 Rust `&mut T` |
| `pointer(immut T)` | 只读原始指针 | 8 | 可空、可算术、不可写透；`immut` 只出现在 `pointer(...)` 类型实参内，不单独成类型；对齐 Rust `*const T` / C `const T*` |
| `const T` | 通用 const 限定符 | — | 不可重赋值 / 不可重绑定（`const i32`、`const pointer(T)`、`const pointer(immut T)`、`const String`）；不改变运行时表示；与 `immut`（pointee 只读）正交 |

**示例：**

```matum
function read_count(c: pointer(immut i32)): i32 {
    return dereference(c);
}

let x: i32 = 10;
let r: ref(i32) = borrow(x);          // 只读引用，不可写透
let m: mut ref(i32) = borrow_mut(x);  // 可变引用，可写透
dereference(m) = 20;               // 合法：mut ref 可写透
// dereference(r) = 20;            // 编译期报错：cannot write through read-only reference

const answer: i32 = 42;            // const 绑定，初始化后不可重赋值
// answer = 43;                    // 编译期报错：cannot assign to const variable
```

**约束与纪律：**

- `immut` 只允许出现在 `pointer(...)` 实参内；`immut i32`、`mut ref(immut T)`、`pointer(immut immut T)` 编译报错。
- `const const T`（重复 const）编译报错。
- cast 纪律：`pointer(T)` → `pointer(immut T)` 隐式宽化；反向需显式 `cast(pointer(T), p)`。
- 引用创建：`borrow(x)` → `ref(T)`、`borrow_mut(x)` → `mut ref(T)`（安全操作，要求 `x` 为左值，`borrow_mut` 要求非 `const` 绑定；与 `address` 的「取地址」语义分家）。
- 解引用：`dereference(r)` 作用于 `ref(T)`/`mut ref(T)` 为安全操作；作用于 `pointer(...)` 仍须 `unsafe`。
- 重绑定：引用默认可重赋值（`r = other`），`const ref(T)`/`const mut ref(T)` 不可。
- 冲突/重复形式报错，诊断文案双前端一致。

---

## 2. 控制流关键字

| 关键字 | 语法 | 说明 |
|--------|------|------|
| `if` | `if (条件) { ... }` | 条件分支 |
| `else` | `if (...) { ... } else { ... }` | else 分支，紧跟 `if` 之后 |
| `while` | `while (条件) { ... }` | 循环，条件为真时重复执行 |
| `match` | `match 枚举变量 { 变体(绑定...) => 表达式, _ => 表达式 }` | 枚举模式匹配（ADR-0038：变体解构、可选标量负载绑定、`_` 通配、穷尽性检查；纯表达式，可作语句加 `;`） |
| `return` | `return 表达式;` | 从函数返回，带返回值 |
| `errdefer` | `errdefer 语句` / `errdefer { ... }` | 仅限返回 `Result` 形状的函数体；与 `defer` 共享 LIFO 栈，仅在 `?`/`Err`/动态 `Err` 返回时执行，`Ok` 路径零指令跳过（ADR-0058） |
| `break` | `break;` | 跳出当前 `while` 循环 |
| `continue` | `continue;` | 跳过当前迭代，进入下一次循环 |
| `asm` | `asm { ... }` | 内联汇编，花括号内文本原样交给目标汇编器 |

**示例：**

```matum
function sum_to(n: i32): i32 {
    let total: i32 = 0;
    let i: i32 = 0;
    while (i < n) {
        if (i == 5) {
            break;
        }
        total = total + i;
        i = i + 1;
    }
    return total;
}
```

### 2.1 内联汇编 `asm`

`asm { ... }` 把花括号内的文本**原样**插入到当前函数的代码流中，由目标汇编器（Windows: MASM / Linux: GAS）负责语法检查。语法：

```matum
asm {
    ; 这里写目标平台汇编，可以包含多条指令
};
```

- 结尾的分号可省略。
- 花括号按深度配对（允许内部嵌套 `{ }`）；直到文件结尾仍未闭合时报 `unterminated asm block`，`asm` 后缺少 `{` 时报 `expected '{' after asm`。
- 汇编文本与平台强相关：同一段代码不能在 MASM 与 GAS 之间通用，需要按平台分别编写。
- 全局变量在 Windows/MASM 后端中导出为 `matum_g_<变量名>`，可在汇编中直接引用：

```matum
let value: i32;

function main(): int {
    asm {
        mov eax, 1234
        mov dword ptr [matum_g_value], eax
    };
    print(value);   // 1234
    return 0;
}
```

- 局部变量位于栈帧中，偏移由编译器分配，当前不提供稳定的引用方式；内联汇编主要用于直接操作全局变量、调用系统接口或编写启动代码片段。
- 自举版本编译器（`matumc.mtm`）暂不支持 `asm`。

---

## 3. 声明关键字

| 关键字 | 语法 | 说明 |
|--------|------|------|
| `module` | `module name;` | 声明当前源文件的模块名；名称允许点分段，段内仅允许字母、数字、`_`、`-`；每个文件最多一次且必须位于文件开头 |
| `function` | `function name(参数: 类型, ...): 返回类型 { ... }` | 定义函数 |
| `extern` | `extern function name(参数: 类型, ...): 返回类型;` | 声明外部函数（由链接器提供实现） |
| `extern`（数据，已实现） | `[#[linker_symbol]] extern let [immut] name: 类型;`（仅顶层、无初值、不改名的外部数据符号） | ADR-0047，S1+S4 由 TC-0162、S2（`immut` 只读与 `#[linker_symbol]` 纯地址符号）由 TC-0168 在 C11 与 L2 双前端落地；读写与 `address()` 取址须在 `unsafe` 内，8086-rom 显式拒绝 |
| `let` | `let name: 类型 [= 表达式];` | 声明局部或全局变量 |
| `struct` | `struct Name { field: 类型; ... }` | 定义值类型结构体（无方法、无继承） |
| `linear` | `linear struct Name { ... }` / `linear enum Name { ... }` / `linear type Name[T] = struct { ... }` | 线性资源类型标记（ADR-0059）：聚合传染、禁隐式 Copy 与裸全局变量、三态消费检查、`defer`/`errdefer` 联动；`unsafe` 内配零指令原语 `linear_into_raw`/`linear_from_raw` |
| `class` | `class Name [: Base] { field: 类型; function ... }` | 定义类（可有方法与 `init`，支持单继承） |
| `enum` | `enum Name { A, B = 3 }` | 定义枚举；变体按 4 字节有符号整数表示 |
| `import` | `import "path.mtm" [as alias];` / `import "name" [as alias];` | 导入模块：路径形式按导入文件所在目录解析；库名称形式在库搜索路径中查找 `<dir>/name.mtm`；导出符号可按原名使用，也可用 `alias::symbol` 限定访问（旧 `alias.symbol` 已升为 error，见 ADR-0017） |
| `export` | `export function ...` / `export let ...` | 将顶层函数或变量公开给导入方；默认私有 |

> **分隔符规则（ADR-0017，Accepted，已实现）**：`.` 的四种角色已拆开——
> `::` 专用于限定名（别名限定 `m::add`、namespace `matum::memory::Page`、枚举变体 `Color::RED`），
> `.` 专用于成员访问（`p.x`、`p.sum()`）。判定口径：左侧是「名字/类型」用 `::`，左侧是「值/实例」用 `.`。
> 词法已有 `TOK_SCOPE`（`::` 优先于单冒号），存量写法已迁移（TC-0027）。四层组织模型（Package/Namespace
> 逻辑层）本身仍属 T-16 后续切片，本段只说明分隔符规则，不宣称四层模型已落地。

**示例：**

```matum
// 外部函数声明（示例：具体符号由链接器提供）
extern function strlen(s: pointer(byte)): usize;
```

模块示例：

```matum
module app.v2_core-test;

import "math.mtm" as m;
import "math.mtm";

function main(): int {
    print(m.add(20, 22));
    print(add(1, 2));
    return 0;
}
```

`math.mtm`：

```matum
module core.math-2;

export function add(a: i32, b: i32): i32 {
    return a + b;
}
```

模块名由一个或多个非空段组成，以 `.` 分隔；段内仅允许 `0-9`、`a-z`、`A-Z`、`_`、`-`，不允许开头/结尾的点或连续点。模块名必须在同一次编译加载的模块图中唯一；未写名称的文件保持匿名模块。Matum 编译器的自举源码 `matumc.mtm` 声明为 `module core;`。每个文件仅加载一次；循环导入、重复模块名、别名冲突和访问模块私有符号都会报错。

### 3.1 声明属性（`#[...]`）

属性写在顶层声明之前（`#[name]` 或 `#[name(arg)]`），同一声明前的多个属性依次解析：

| 属性 | 目标 | 语义与状态 |
|------|------|------------|
| `#[layout(C)]` / `#[layout(auto)]` / `#[layout(packed)]` | `struct` / `class` | 字段布局模式：自然对齐 / 自有字段按对齐降序稳定排序 / 字段对齐 1 紧凑打包；挂错目标报 `layout attribute must precede a struct or class` |
| `#[packed]` | `struct` / `class` | `#[layout(packed)]` 的等价简写别名（ADR-0049，TC-0161 已落地），与 `#[layout(...)]` 共用模式槽，后写覆盖先写；非目标报 `layout attribute must precede a struct or class` |
| `#[align(N)]` | `struct` / `class` | 类型对齐下限（ADR-0049，TC-0161 已落地）：N 必须是 `{1,2,4,8,16}` 中的整数字面量，否则报 `align attribute requires N to be a power of two between 1 and 16`；字段偏移不变，`align_of` 取 `max(基础对齐, N)`，`size_of` 补齐到 `align_of` 整数倍；非目标报 `align attribute must precede a struct or class` |
| `#[must_use]` / `#[must_use("原因")]` | `function` / `extern` / `struct` / `class` | 返回值/类型未使用告警标记 |
| `#[naked]` | `function` / `unsafe` | 裸机函数序言不自动插入（ADR-0023，FR-30） |
| `#[interrupt]` | `function` / `unsafe` | 中断返回函数（返回类型须 `void`，ADR-0023） |

未在上述表中的属性名报 `unknown attribute '<name>'`。裸 `struct` 默认布局（未写 `#[layout(...)]`）字段对齐为自然字段对齐（嵌套 struct 取子 struct `total_align`），`size_of` 最小为 8（ADR-0049，C11 与 L2 已由 TC-0161 统一到该口径）。

每个模块的顶层符号（函数、全局变量、数组、结构体/类、枚举）在合并时会加上模块名前缀做隔离，因此不同模块可以定义同名符号。跨模块访问有两种写法：

- 按原名：导入模块的 `export` 符号可直接使用，例如 `add(20, 22)`；多个导入模块导出同名符号时报 ambiguous 错误。
- 限定名：`import "math.mtm" as m;` 后使用 `m.add(...)`、`m.shared`；类型写作 `m.Point`，枚举变体写作 `m.Color.RED`，构造写作 `new m.Point(...)`。

未写 `as` 时默认别名是导入路径的主文件名去掉 `.mtm` 的部分（非字母数字字符替换为 `_`）。同一文件多次导入且别名相同会被合并；不同模块使用同一别名、或别名与本模块顶层声明重名会报错。根模块保持原符号名，以维持 `main`、`print` 等入口和运行时符号。限定名写法要求对应的 `import` 语句出现在使用之前（与常规的“导入置顶”写法一致）。

导入路径有两种写法：含路径分隔符或扩展名的值按相对文件路径解析（相对于声明 `import` 的文件目录）；不含分隔符、冒号和点的裸名称（如 `import "stdio";`）按库搜索路径解析为 `<dir>/stdio.mtm`。库搜索路径由 `-L/--lib-path`、`MATUM_LIB_PATH` 环境变量、`--config` JSON 配置（`"lib_paths"` / `"lib_path"`）和内置默认目录依次组成，详见 architecture.md §2.4。

函数可以用不同的参数类型重载同一个名称。例如标准库提供 `print(int)`、`print(i64)`、`print(f64)` 和 `print(String)`；调用时根据实参类型选择匹配的函数，无法唯一选择时会报编译错误。整数实参按「类型相同最优，其次宽度差最小」打分；当实参是 32 位宽的无符号整数（`u32`，以及若 `usize` 与 32 位指针同宽的情况）时，不会选择 32 位及更窄的有符号参数，因为 `[0, 2^32)` 无法被这些类型表示，会改变数值——此时优先选择更宽的有符号目标。`print(i64)` 覆盖 `i64`、`u64`、`usize`、`isize` 实参（按有符号十进制输出），也覆盖 `u32` 实参（零扩展后按无符号十进制输出，`4294967295` → `4294967295`）。`print(f64)` 按最小可读格式输出：最多 6 位小数、去掉尾随零、整数值不带小数点（`3.14` → `3.14`、`3.0` → `3`）；`|x| >= 1e16` 改用科学计数法（`1e+16`），`nan` / `inf` / `-inf` 按字面输出。`f32` 实参隐式转成 `f64` 后输出。`println` 具有相同的重载集合。

---

## 4. 内存管理关键字

类实例默认是**栈上的值类型**（`let c: Counter;` 直接在栈帧中预留整块对象）。`new` 在**堆**上创建对象，`delete` 释放它；只有来自 `new` 的对象位于堆上，才需要（并且只能由）`delete` 释放。

### 4.1 new：堆分配与 init 构造

| 形式 | 说明 |
|------|------|
| `new ClassName(args)` | 分配 `sizeof(ClassName)` 字节并清零，再以新对象为 `self` 调用 `init(args)` |
| `new ClassName` | 只分配并清零，不调用 `init` |

- 表达式类型为 `pointer(ClassName)`，通常写作 `let p: pointer(ClassName) = new ClassName(...);`。
- `ClassName` 必须是已定义的类（`struct` 不支持 `new`），否则报错 `new on unknown class`。
- 写了 `()` 时：类若定义了 `init`，实参个数必须与 `init` 的参数个数（不含 `self`）一致，否则报 `wrong number of arguments to new`；类若没有 `init` 却传了参数，报 `class has no init method to accept constructor arguments`。
- 分配到的内存会被清零，因此 `init` 未赋值的字段初值为 `0`。

**示例：**

```matum
class Point {
    x: int;
    y: int;

    function init(px: int, py: int): void {
        self.x = px;
        self.y = py;
    }

    function sum(): int {
        return self.x + self.y;
    }
}

function main(): int {
    let p: pointer(Point) = new Point(3, 4);
    print(p.sum());   // 7
    p.x = 10;         // 自动解引用，等价于 dereference(p).x = 10
    print(p.x);       // 10
    delete p;         // 释放堆对象
    return 0;
}
```

指针类型上的 `.field` 与 `.method()` 会自动解引用，因此无需 `->` 之类的专用语法。

### 4.2 delete：释放堆对象

| 形式 | 说明 |
|------|------|
| `delete p;` | 释放 `p` 指向的堆内存（底层调用 `free`） |

- `p` 必须是 `pointer(T)` 类型；对非指针执行 `delete` 会报错 `delete requires a pointer`。
- `delete` 只做类型检查，不校验指针是否真的来自 `new`；对 `address(栈变量)` 得到的指针执行 `delete` 属未定义行为。
- 类没有析构函数，`delete` 不会自动清理其内部再分配的资源（如嵌套的 `new`），需由程序员在 `delete` 前手动处理。
- Matum 不提供 GC；堆内存由 `new` / `delete` 手动管理。

---

## 5. 运算符

### 5.1 算术运算符

| 运算符 | 名称 | 示例 | 说明 |
|--------|------|------|------|
| `+` | 加法 | `a + b` | 整数/浮点加法 |
| `-` | 减法 | `a - b` | 整数/浮点减法 |
| `*` | 乘法 | `a * b` | 整数/浮点乘法 |
| `/` | 除法 | `a / b` | 整数截断除法或浮点除法 |
| `%` | 取模 | `a % b` | 整数取余 |
| `-` | 取负 | `-a` | 一元取负 |

### 5.2 比较运算符

| 运算符 | 名称 | 示例 | 结果类型 |
|--------|------|------|----------|
| `==` | 等于 | `a == b` | `i32` / `i64` |
| `!=` | 不等于 | `a != b` | `i32` / `i64` |
| `<`  | 小于 | `a < b` | `i32` / `i64` |
| `<=` | 小于等于 | `a <= b` | `i32` / `i64` |
| `>`  | 大于 | `a > b` | `i32` / `i64` |
| `>=` | 大于等于 | `a >= b` | `i32` / `i64` |

数值比较的结果类型与运算宽度一致：32 位运算返回 `i32`，64 位运算返回 `i64`，值为 `1`（真）或 `0`（假）。只有指针比较返回 `bool`。条件判断按非零为真处理。

### 5.3 位运算符

| 运算符 | 名称 | 示例 | 说明 |
|--------|------|------|------|
| `&` | 按位与 | `a & b` | 整数按位与 |
| `\|` | 按位或 | `a \| b` | 整数按位或 |
| `^` | 按位异或 | `a ^ b` | 整数按位异或 |
| `~` | 按位取反 | `~a` | 一元，仅限整数 |
| `<<` | 左移 | `a << n` | 移位数 ≥ 32 时按 64 位执行 |
| `>>` | 右移 | `a >> n` | 无符号 64 位类型逻辑右移，有符号类型算术右移 |

### 5.4 逻辑运算符

| 运算符 | 名称 | 示例 | 说明 |
|--------|------|------|------|
| `&&` | 逻辑与 | `a && b` | 短路求值 |
| `\|\|` | 逻辑或 | `a \|\| b` | 短路求值 |

### 5.5 赋值运算符

| 运算符 | 名称 | 示例 | 等价于 |
|--------|------|------|--------|
| `=` | 赋值 | `x = 5` | — |

### 5.6 整数宽度与符号

- 64 位整数类型（`i64`、`u64`、`usize`、`isize`）的算术、比较、移位按 64 位执行；只要有一个操作数是 64 位，结果就提升为 64 位（含无符号操作数时按 `u64` / `usize` 语义）。
- 当参与运算的是 64 位无符号类型（`u64`、`usize`）时，除法、取模、比较和右移使用无符号语义。
- 窄于 32 位的整数在运算中提升为 `i32`：有符号类型按符号扩展，无符号类型按零扩展。
- `u32` 参与 32 位运算时保持 `u32`；与 `i32` 混合时按无符号处理。
- 较窄的有符号值赋给 64 位变量时会被符号扩展，高位不会被清零。
- 移位数大于等于 32 时按 64 位执行；32 位移位会把计数按 31 掩码，不再作为语义使用。
- 整数运算按结果宽度做二进制补码回绕，不做运行期溢出检查。

### 5.7 显式转换

不存在隐式数值转换：不同位宽、不同符号属性的整数之间必须显式转换（浮点相关转换是例外，见 [1.2 浮点类型](#12-浮点类型)）。

| 形式 | 说明 |
|------|------|
| `to_i8(x)` / `to_i16(x)` / `to_i32(x)` / `to_i64(x)` | 截断到目标有符号宽度 |
| `to_u8(x)` / `to_u16(x)` / `to_u32(x)` / `to_u64(x)` | 截断到目标无符号宽度 |
| `to_usize(x)` / `to_isize(x)` | 转换到目标平台指针宽度 |
| `to_int(x)` / `to_byte(x)` / `to_char(x)` | 转换到兼容别名类型 |
| `to_number(x)` | 枚举 → `int`，等价于 `to_int(x)` |
| `cast(T, x)` | 指针类型之间的转换 |

```matum
let a: i8 = to_i8(300);          // 44
let b: u8 = to_u8(-1);           // 255
let c: i64 = to_i64(4294967295); // 64 位目标不截断
let n: int = to_number(Color.GREEN);
let p: pointer(byte) = cast(pointer(byte), q);
```

整数与浮点之间的显式转换函数（`to_f32` / `to_f64` 等）尚未实现；浮点与整数之间的隐式转换见 [1.2 浮点类型](#12-浮点类型)。

---

## 6. 分隔符

| 符号 | 名称 | 用途 |
|------|------|------|
| `;`  | 分号 | 语句结束 |
| `,`  | 逗号 | 函数参数/参数列表分隔 |
| `(` `)` | 圆括号 | 表达式分组、函数调用 |
| `{` `}` | 花括号 | 代码块、函数体 |
| `[` `]` | 方括号 | 数组声明、数组访问 |
| `::` | 双冒号 | 限定名分隔符：Package / Module / Namespace / 类型 / 别名的静态名字链（`m::add`、`matum::memory::Page`、`Color::RED`）；见 ADR-0017（Accepted，已实现：词法 `TOK_SCOPE` + 双前端解析 + 存量迁移；旧 `m.add` 写法已升为 error） |
| `=>` | 粗箭头 | `match` 臂模式与结果表达式的分隔符（ADR-0038） |
| `?` | 后缀错误传播 | 作用于 `Result(T,E)` 形状（`Ok`/`Err` 各 1 负载）表达式：`Ok` 取负载继续，`Err` 执行 `defer` LIFO 后早退返回（ADR-0039，非关键字） |

---

## 7. 字面量

### 7.1 数字字面量

```
42          // 十进制整数
1_000_000   // 数字分隔符（只能位于数字之间）
0o17        // 八进制（前缀大小写均可：0O777）
0xFF        // 十六进制（前缀大小写均可：0X2A）
0b1010      // 二进制（前缀大小写均可：0B11）
0x7FFF_FFFF_FFFF_FFFF  // 十六进制 64 位最大值，允许 _ 分隔
```

> 整数字面量支持十进制、`0x`/`0X` 十六进制、`0o`/`0O` 八进制和 `0b`/`0B` 二进制；数字之间可插入 `_` 作为分隔符，
> 但不能出现在数字开头、结尾或连续出现（`1__0`、`1_` 均为编译错误）。
> 前缀后至少需要一位有效数字，
> 出现非法数字（如 `0b102`、`0o8`、`0x1G`）会报词法错误。
> 十六进制/八进制/二进制字面量前不允许直接加负号（`-0xFF`、`-0o17`、`-0b1010` 均为编译错误），
> 需要负数时写成 `0 - 0xFF`。
> 超出 32 位有符号范围（`-2147483648` ~ `2147483647`）的整数字面量按 `i64` 处理；
> 字面量上限为 `i64` 可表示范围。

### 7.2 字符串字面量

用双引号包围，支持转义序列和 Unicode：

```
"hello"
"line1\nline2"          // 换行
"tab\there"             // 制表符
"quote\"inside"         // 双引号
"back\\slash"           // 反斜杠
"你好世界"               // 直接 UTF-8
"\u4F60\u597D"          // Unicode 转义（你好）
"\U0001F680"            // Unicode 转义（🚀）
```

| 转义序列 | 含义 |
|----------|------|
| `\n` | 换行 (LF) |
| `\t` | 水平制表符 |
| `\r` | 回车 (CR) |
| `\"` | 双引号 |
| `\\` | 反斜杠 |
| `\uXXXX` | Unicode 码点（4 位十六进制） |
| `\UXXXXXXXX` | Unicode 码点（8 位十六进制） |

### 7.3 布尔字面量

没有 `true` / `false` 关键字，布尔值以整数 `1` / `0` 表达：

```matum
let flag: bool = 1;   // 真
flag = 0;             // 假
```

---

## 8. 注释

```matum
// 这是单行注释
let x: i32 = 42; // 行末注释
```

> 仅支持 `//` 单行注释，不支持 `/* */` 多行注释。

---

## 9. 语法概览

### 9.1 程序结构

```matum
// 外部函数声明（示例：具体符号由链接器提供）
extern function strlen(s: pointer(byte)): usize;

// 全局变量
let g_count: i32 = 0;

// 函数定义
function main(): int {
    // 局部变量
    let x: i32 = 10;
    // 语句
    print(x);
    return 0;
}
```

### 9.2 变量声明

```matum
let 变量名: 类型;              // 未初始化
let 变量名: 类型 = 表达式;     // 带初始化
let 数组名: 类型 [大小];       // 数组声明
```

### 9.3 函数定义

```matum
function 函数名(参数名1: 类型1, 参数名2: 类型2): 返回类型 {
    // 函数体
    return 返回值;
}
```

### 9.4 完整示例

```matum
// print 由预置库（stdio.mtm）提供，无需声明。

function is_prime(n: i32): bool {
    if (n < 2) { return 0; }
    let i: i32 = 2;
    while (i * i <= n) {
        if (n % i == 0) { return 0; }
        i = i + 1;
    }
    return 1;
}

function main(): int {
    let count: i32 = 0;
    let n: i32 = 2;
    while (n < 100) {
        if (is_prime(n)) {
            print(n);
            count = count + 1;
        }
        n = n + 1;
    }
    print(count);
    return 0;
}
```

---

## 附录：关键字速查表

| 关键字 | 类别 | 大小 |
|--------|------|:---:|
| `bool` | 类型 | 1B |
| `byte` | 类型 | 1B |
| `i8` | 类型 | 1B |
| `i16` | 类型 | 2B |
| `i32` | 类型 | 4B |
| `i64` | 类型 | 8B |
| `u8` | 类型 | 1B |
| `u16` | 类型 | 2B |
| `u32` | 类型 | 4B |
| `u64` | 类型 | 8B |
| `f32` | 类型 | 4B |
| `f64` | 类型 | 8B |
| `usize` | 类型 | 8B |
| `isize` | 类型 | 8B |
| `int` | 别名→i32 | 4B |
| `char` | 别名→i8 | 1B |
| `String` / `string` | 类型 | — |
| `void` | 类型 | — |
| `function` | 声明 | — |
| `extern` | 声明 | — |
| `let` | 声明 | — |
| `struct` | 声明 | — |
| `linear` | 类型/资源声明 | 线性资源标记（ADR-0059） |
| `class` | 声明 | — |
| `enum` | 声明 | — |
| `module` | 模块 | — |
| `import` | 模块 | — |
| `export` | 模块 | — |
| `new` | 内存 | — |
| `delete` | 内存 | — |
| `address` | 内建函数 | — |
| `dereference` | 内建函数 | — |
| `borrow` | 内建函数 | — |
| `borrow_mut` | 内建函数 | — |
| `cast` | 内建函数 | — |
| `to_i8` ~ `to_u64` | 内建函数 | — |
| `to_usize` / `to_isize` | 内建函数 | — |
| `to_int` / `to_byte` / `to_char` | 内建函数 | — |
| `to_number` | 内建函数 | — |
| `if` | 控制流 | — |
| `else` | 控制流 | — |
| `while` | 控制流 | — |
| `match` | 模式匹配 | — |
| `return` | 控制流 | — |
| `errdefer` | 错误早退清理 | 仅限 `Result` 函数（ADR-0058） |
| `break` | 控制流 | — |
| `continue` | 控制流 | — |
| `asm` | 内联汇编 | — |
