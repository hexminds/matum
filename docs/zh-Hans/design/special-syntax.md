---
title: Matum 特殊语法参考
doc_id: DESIGN-SPECIAL-SYNTAX
version: 0.4
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# Matum 特殊语法参考

本文档梳理 matum 语言中**所有「特殊语法」**：属性、特殊标点、字面量特殊形式、泛型括号差异、引用/指针类型构造、内建伪函数、上下文关键字、`extern` 形态与语句级特殊语法。

> **阅读前提**：本文件是**速查参考**，不是事实源。语法规则的唯一真值来源是 [src/lexer.c](../../../src/lexer.c) 与 [src/parser.c](../../../src/parser.c)，语义佐证见 [keywords.md](./keywords.md)、[design.md](./design.md) 与 [docs/adr/](../../../docs/adr/) 下对应 ADR。任何一处与源码冲突，**以源码为准**。
> 每条语法末尾都标注了 `tests/` 下真实存在的**正 / 负用例路径**，可直接对照运行验证行为。

## 目录

- [§0 状态标注约定](#0-状态标注约定)
- [§1 `#[...]` 属性语法](#1--属性语法)
- [§2 特殊标点](#2-特殊标点)
- [§3 字面量特殊形式](#3-字面量特殊形式)
- [§4 泛型括号差异](#4-泛型括号差异)
- [§5 引用与指针类型构造](#5-引用与指针类型构造)
- [§6 内建伪函数与类型运算](#6-内建伪函数与类型运算)
- [§7 上下文关键字与类型别名](#7-上下文关键字与类型别名)
- [§8 `extern` 语法形态](#8-extern-语法形态)
- [§9 语句级特殊语法](#9-语句级特殊语法)
- [附录：一页速查表](#附录一页速查表)

## §0 状态标注约定

| 标注 | 含义 |
| --- | --- |
| ✅ 已实现 | 当前源码（C11 宿主前端）与测试均落地 |
| 🚧 部分实现 | 仅部分切片落地，或仅单前端支持 |
| 📋 计划中 | ADR 已冻结契约，但尚未实现 |

「双前端」指 C11 宿主前端（`src/`）与 L2 自举前端（`src/lib/*.mtm`）；同一语法在两前端可能进度不同，正文会单独注明。

---

## §1 `#[...]` 属性语法

属性以 `#[` 开头、`]` 结尾，附着在下一个声明之前，用于改变声明的外部行为或布局。当前共 **10 种**属性，均以 `#[name]` 或 `#[name(arg)]` 形式出现，大小写敏感，作用目标经解析器逐项校验（错挂目标直接报错）。

### §1.0 属性速查表

| 属性 | 作用目标 | 参数 | 说明 |
| --- | --- | --- | --- |
| `#[layout(mode)]` | `struct` / `class` | `auto` / `C` / `packed` | 内存布局模式 |
| `#[packed]` | `struct` / `class` | 无 | `#[layout(packed)]` 简写 |
| `#[align(N)]` | `struct` / `class` | `N ∈ {1,2,4,8,16}` | 显式对齐 |
| `#[must_use]` / `#[must_use("…")]` | `function` / `extern` / `struct` / `class` | 可选字符串原因 | 返回值不可丢弃 |
| `#[naked]` | `function` | 无 | 无函数序言/尾声，须 `void` 返回 |
| `#[interrupt]` | `function` | 无 | 中断处理函数，须 `void` 返回 |
| `#[panic_handler]` | `function`（须 `unsafe`） | 无 | panic 处理器，签名 `(msg: String): void` |
| `#[linker_symbol]` | `extern let` | 无 | 外部链接符号（裸符号名，不加模块前缀） |
| `#[section("name")]` | 函数定义 / 全局变量定义 | 字符串 | 自定义目标节区 |
| `#[export_name("name")]` | 函数定义 / 全局变量定义 | 字符串 | 对外导出符号名 |

### §1.1 `#[layout(mode)]` / `#[packed]` ✅

控制 `struct` / `class` 的内存布局。

- **子形式**：`#[layout(auto)]`、`#[layout(C)]`、`#[layout(packed)]`；`#[packed]` 是 `#[layout(packed)]` 的简写。
- **约束**：只能挂在 `struct` / `class` 之前；挂到函数、枚举等目标会报错。

```matum
#[layout(C)]
struct Point { x: i32, y: i32 }      // C 布局，字段顺序即内存顺序

#[packed]
struct Tight { a: u8, b: i32 }        // 紧凑布局，无填充

#[layout(auto)]
class Vec { ... }                      // auto 布局（默认）
```

- **使用场景**：与 C 互操作时用 `C` 布局保证字段偏移一致；内存受限/二进制格式解析时用 `packed` 消除填充。
- **测试**：正例 [layout_modes.mtm](../../../tests/layout/layout_modes.mtm)、[packed_align.mtm](../../../tests/layout/packed_align.mtm)；负例 [err_invalid_layout.mtm](../../../tests/layout/err_invalid_layout.mtm)、[err_layout_on_func.mtm](../../../tests/layout/err_layout_on_func.mtm)、[err_packed_on_func.mtm](../../../tests/layout/err_packed_on_func.mtm)。

### §1.2 `#[align(N)]` ✅

给 `struct` / `class` 指定显式对齐字节数。

- **子形式**：`#[align(N)]`，`N` 必须是 1、2、4、8、16 之一（2 的幂）。
- **约束**：只能挂在 `struct` / `class` 之前；非法 `N` 报错。

```matum
#[align(16)]
struct SIMD { x: f64, y: f64, z: f64, w: f64 }   // 16 字节对齐

#[align(8)]
struct Aligned { a: i32, b: i64 }
```

- **使用场景**：SIMD 向量、原子操作、DMA 缓冲区等要求对齐的场景。
- **测试**：正例 [packed_align.mtm](../../../tests/layout/packed_align.mtm)；负例 [err_align_bad_n.mtm](../../../tests/layout/err_align_bad_n.mtm)、[err_align_nonint.mtm](../../../tests/layout/err_align_nonint.mtm)、[err_align_zero.mtm](../../../tests/layout/err_align_zero.mtm)、[err_align_on_enum.mtm](../../../tests/layout/err_align_on_enum.mtm)、[err_align_on_func.mtm](../../../tests/layout/err_align_on_func.mtm)。

### §1.3 `#[must_use]` / `#[must_use("reason")]` ✅

标记返回值「不可丢弃」：调用后不消费结果会触发诊断。

- **子形式**：`#[must_use]`（无原因）与 `#[must_use("原因")]`（带字符串说明）。
- **约束**：可挂 `function` / `extern` / `struct` / `class`；挂到 `void` 返回的函数报错。

```matum
#[must_use("this Result must be handled")]
function parse(s: String): i32 { ... }

#[must_use]
struct Handle { id: i32 }
```

- **使用场景**：`Result`、文件句柄、锁等「不处理返回值即埋雷」的 API，强制调用方显式消费。
- **测试**：正例 [must_use_ok.mtm](../../../tests/must_use/must_use_ok.mtm)；负例 [err_discard_func.mtm](../../../tests/must_use/err_discard_func.mtm)、[err_discard_struct.mtm](../../../tests/must_use/err_discard_struct.mtm)、[err_must_use_void.mtm](../../../tests/must_use/err_must_use_void.mtm)、[err_must_use_target.mtm](../../../tests/must_use/err_must_use_target.mtm)。

### §1.4 `#[naked]` ✅

生成「裸函数」：不自动生成函数序言（prologue）与尾声（epilogue），寄存器保存/恢复完全由函数体内的内联汇编负责。

- **子形式**：`#[naked]`，无参数。
- **约束**：只能挂 `function`，且要求返回类型为 `void`；函数体必须是内联汇编。

```matum
#[naked]
unsafe function isr_stub(): void {
    asm {
        ; 手动保存寄存器、处理、恢复
        iretq
    }
}
```

- **使用场景**：中断向量入口、异常处理 stub、需要精确控制寄存器与栈帧的低层代码。
- **测试**：正例 [naked_x64.mtm](../../../tests/functions/naked_x64.mtm)；负例 [err_naked_non_asm.mtm](../../../tests/functions/err_naked_non_asm.mtm)、[err_naked_not_unsafe.mtm](../../../tests/unsafe/err_naked_not_unsafe.mtm)。

### §1.5 `#[interrupt]` ✅

标记中断处理函数，返回时生成对应的中断返回指令（如 `iretq`）。

- **子形式**：`#[interrupt]`，无参数。
- **约束**：只能挂 `function`，且要求返回类型为 `void`；不能与 `#[naked]` 同时使用。

```matum
#[interrupt]
unsafe function keyboard_isr(): void {
    pic_eoi(1);
}
```

- **使用场景**：x64 裸机目标下的 IDT 中断处理例程（ISR）。
- **测试**：负例 [err_interrupt_non_void.mtm](../../../tests/functions/err_interrupt_non_void.mtm)、[err_interrupt_not_unsafe.mtm](../../../tests/unsafe/err_interrupt_not_unsafe.mtm)；中断路径综合用例见 [s3c_interrupt.mtm](../../../tests/rom8086/s3c_interrupt.mtm)。

### §1.6 `#[panic_handler]` ✅

声明 panic 处理器，接管 `panic(...)` 的默认终止行为。

- **子形式**：`#[panic_handler]`，无参数。
- **约束**：只能挂 `function`，签名必须是 `unsafe function (msg: String): void`；**全程序至多一个**，重复声明报错。

```matum
#[panic_handler]
unsafe function on_panic(msg: String): void {
    print("panic: ");
    print(msg);
    print("\n");
}

function main(): i32 {
    panic("oops");
    return 0;
}
```

- **使用场景**：裸机/无宿主环境下自定义 panic 输出（写显存、日志、死循环）；宿主环境下缺省处理器打印 `panic: <msg>` 后终止。
- **测试**：正例 [custom_handler.mtm](../../../tests/panic/custom_handler.mtm)、[panic_default.mtm](../../../tests/panic/panic_default.mtm)、[freestanding_handler_asm.mtm](../../../tests/panic/freestanding_handler_asm.mtm)；负例 [err_not_unsafe.mtm](../../../tests/panic/err_not_unsafe.mtm)、[err_sig.mtm](../../../tests/panic/err_sig.mtm)、[err_duplicate.mtm](../../../tests/panic/err_duplicate.mtm)、[err_position.mtm](../../../tests/panic/err_position.mtm)、[err_panic_args.mtm](../../../tests/panic/err_panic_args.mtm)、[err_panic_type.mtm](../../../tests/panic/err_panic_type.mtm)。

### §1.7 `#[linker_symbol]` ✅

标记外部数据符号：声明引用一个裸链接符号名（不加模块名字改编前缀）。

- **子形式**：`#[linker_symbol]`，无参数。
- **约束**：只能挂在 `extern let` 声明之前。

```matum
#[linker_symbol]
extern let kernel_end: pointer(u8);
```

- **使用场景**：引用链接器脚本导出的符号（如 `kernel_end`、`__heap_start`），这些符号不在源语言里定义。
- **测试**：正例 [s2_immut_and_linker_symbol.mtm](../../../tests/extern_let/s2_immut_and_linker_symbol.mtm)；负例 [err_extern_let_linker_attr_misplaced.mtm](../../../tests/extern_let/err_extern_let_linker_attr_misplaced.mtm)。

### §1.8 `#[section("name")]` ✅（C11 + L2）

把函数或全局变量放入自定义节区。

- **子形式**：`#[section("name")]`，字符串字面量。
- **名称规则**（源码校验）：非空、≤ 127 字节、不得是默认节（`.text`/`.data`/`.bss`/`.rodata`/`.rdata`/`.const`）、首字符（或首个 `.` 之后）必须是字母或 `_`、不得含内部点号、仅允许字母/数字/`_`。
- **约束**：只能挂在**函数定义**或**全局变量定义**之前（声明不允许）；重复属性报错。

```matum
#[section(".mytext")]
function hot_path(): i32 { ... }

#[section(".mydata")]
let global_counter: i32 = 0;
```

- **使用场景**：裸机链接脚本分区、热代码/冷代码分离、只读数据段定制。
- **测试**：`tests/abi/` 套件（[test.py](../../../tests/abi/test.py) 生成的正/负例），覆盖合法名称、默认节拒绝、内部点号、错挂目标、重复属性、跨模块前缀绕过等。

### §1.9 `#[export_name("name")]` ✅（C11 + L2）

覆盖对外导出符号名，绕过模块名改编。

- **子形式**：`#[export_name("name")]`，字符串字面量。
- **名称规则**：非空、≤ 127 字节、首字符字母或 `_`、仅允许字母/数字/`_`。
- **约束**：只能挂在**函数定义**或**全局变量定义**之前；**不得**与 `private` / `package` 可见性同时使用（会强制导出）；重复属性报错。

```matum
#[export_name("main")]
function my_entry(): i32 { ... }

#[export_name("g_count")]
let count: i32 = 0;
```

- **使用场景**：FFI/链接器约定需要固定符号名（如 `main`、C 库符号）时，绕过 `<模块>__<原名>` 改编。
- **测试**：`tests/abi/` 套件（[test.py](../../../tests/abi/test.py)），覆盖函数/全局导出名、跨模块前缀绕过、组合属性、可见性冲突、重复导出符号、8086-rom 拒绝等。

---

## §2 特殊标点

### §2.1 `::`（命名空间作用域解析）✅

`::` 是命名空间路径分隔符，用于限定命名空间与类型路径（ADR-0017：`::` 限定命名空间、`.` 访问成员）。

- **出现位置**：`module` / `namespace` 声明、`use` 导入、跨模块类型/函数限定名。

```matum
module os::kernel;                  // 模块路径
namespace io::fs;                   // 命名空间路径
use os::kernel::alloc;              // use 导入
let x: std::collections::Vec(i32);  // 限定类型
```

- **使用场景**：模块系统、命名空间分层、跨模块引用。
- **测试**：[tests/modules](../../../tests/modules)、[tests/multimod](../../../tests/multimod)、[test_scope_enum.mtm](../../../tests/datatypes/test_scope_enum.mtm)。

### §2.2 `.`（成员访问）✅

`.` 访问结构体字段或方法。历史上 `.` 曾被当作命名空间分隔符使用，现已被 `::` 取代；**使用 `.` 访问跨模块限定名会报错**。

```matum
let p = Point { x: 1, y: 2 };
let n = p.x;           // 字段访问
let s = obj.to_str();  // 方法调用
```

- **测试**：[test_struct.mtm](../../../tests/datatypes/test_struct.mtm)、[test_class_basic.mtm](../../../tests/class/test_class_basic.mtm)。

### §2.3 `=>`（match 分支箭头）✅

`=>` 仅在 `match` 表达式中出现，分隔「模式」与「分支结果表达式」。

```matum
match r {
    Ok(v) => v,
    Err(e) => 0,
}
```

- **测试**：见 §9.5 match。

### §2.4 `?`（后缀错误传播）✅

`?` 是后缀运算符（ADR-0039 S3），作用于 `Result` 值：`Ok(v)` 解包为 `v`，`Err(e)` 则从当前函数提前返回 `Err(e)`。

```matum
function f() -> Result(i32, String) {
    let v = try_read()?;   // 出错立即返回 Err
    return Ok(v + 1);
}
```

- **约束**：`?` 所在函数返回类型须为 `Result`，且 `Err` 类型可向上传播；与 `defer` 组合时按 LIFO 顺序执行清理。
- **测试**：正例 [test_qmark_aggregate_payload.mtm](../../../tests/generics/test_qmark_aggregate_payload.mtm)、[test_qmark_aggregate_box.mtm](../../../tests/generics/test_qmark_aggregate_box.mtm)；负例 [err_qmark_err_type_mismatch.mtm](../../../tests/generics/err_qmark_err_type_mismatch.mtm)、[err_qmark_aggregate_err_mismatch.mtm](../../../tests/generics/err_qmark_aggregate_err_mismatch.mtm)。

### §2.5 `!`（仅 `!=`）✅

`!` 不是独立的取反运算符，仅作为 `!=`（不等比较）的一部分出现；单独写 `!expr` 会报错。逻辑取反使用 `~` 之外的方式表达。

```matum
if a != b { ... }
```

---

## §3 字面量特殊形式

### §3.1 字符串转义（仅 7 种）✅

字符串字面量 `"..."` 支持的转义序列**只有** 7 种（源码 `read_string` 实现）：

| 转义 | 含义 |
| --- | --- |
| `\n` | 换行 |
| `\t` | 制表符 |
| `\r` | 回车 |
| `\\` | 反斜杠 |
| `\"` | 双引号 |
| `\uXXXX` | Unicode 码点（4 位十六进制） |
| `\UXXXXXXXX` | Unicode 码点（8 位十六进制） |

```matum
let s = "line1\nline2\ttab\u4e2d\u6587";
```

> ⚠️ 不支持 `\0`、`\xNN`、`\a`、`\b`、`\f`、`\v` 等其它语言的常见转义——遇到会按字面处理或报错，勿照搬 C/Rust 习惯。
- **测试**：[test_string.mtm](../../../tests/strings/test_string.mtm)、[test_unicode.mtm](../../../tests/strings/test_unicode.mtm)。

### §3.2 无字符字面量 ✅

matum **没有** `'x'` 字符字面量语法。`char` 是类型关键字（映射到 1 字节整数类型），不是字面量前缀。需要字节值时用整数 `u8`/`byte` 字面量表示。

### §3.3 整数字面量 ✅

- **前缀**：`0x` 十六进制、`0o` 八进制、`0b` 二进制；十进制无前缀。
- **数字分隔符**：`_` 仅允许出现在**两个数字之间**（不能开头、结尾或连续出现）。

```matum
let a = 0xFF;         // 十六进制
let b = 0o17;         // 八进制
let c = 0b1010;       // 二进制
let d = 1_000_000;    // 数字分隔符
```

- **后缀**：`i128` / `u128` 类型后缀（TC-0164 / ADR-0050）。

```matum
let big = 123456789012345678901234567890i128;
let ubig = 340282366920938463463374607431768211455u128;
```

> ⚠️ 一元负号 **不能** 直接作用于十六/八/二进制字面量：`-0x10` 报错，须写 `0 - 0x10`。
- **测试**：[test_i128_s3_arith.mtm](../../../tests/datatypes/integer/test_i128_s3_arith.mtm)、[test_i128_s3_mem.mtm](../../../tests/datatypes/integer/test_i128_s3_mem.mtm)、[test_i128_s3_abi.mtm](../../../tests/datatypes/integer/test_i128_s3_abi.mtm)。

### §3.4 浮点字面量 ✅

浮点字面量支持 `_` 数字分隔符（规则同整数），允许小数与指数形式。

```matum
let pi = 3.14159;
let big = 1_000_000.5;
```

### §3.5 `null` 字面量 ✅

`null` 是空指针字面量，可赋给指针类型。

```matum
let p: pointer(u8) = null;
if p == null { ... }
```

---

## §4 泛型括号差异

matum 的泛型在不同场景使用**不同括号**，是最常见的踩坑点（ADR-0028）。

| 场景 | 括号 | 示例 |
| --- | --- | --- |
| 泛型函数定义/声明的类型参数 | 方括号 `[T]` | `function id[T](x: T): T` |
| 类型别名/结构体的类型实参 | 圆括号 `(T)` | `type Vec(T)`、`Vec(i32)` |
| turbofish（显式指定类型实参） | **不存在** | — |

### §4.1 泛型函数（方括号 `[T]`）✅

类型参数置于函数名之后、值参数圆括号之前，用方括号；可带 trait 约束 `T: Trait`。

```matum
function id[T](x: T): T { return x; }

function max[T](a: T, b: T): T { return if a > b { a } else { b }; }

// 带 trait 约束（ADR-0035）
function sum[T: Add](a: T, b: T): T { ... }
```

- **测试**：[tests/generics](../../../tests/generics)。

### §4.2 类型别名与类型实参（圆括号 `(T)`）✅

类型别名与具体类型的实例化使用圆括号。

```matum
type Pair(A, B) = struct { first: A, second: B };   // 别名用 (T)

let p: Pair(i32, String) = ...;                      // 实参用 (T)
let v: Vec(i32) = ...;
```

- **测试**：[test_imported_struct_type_arg.mtm](../../../tests/generics/test_imported_struct_type_arg.mtm)、[err_infer_type_arg.mtm](../../../tests/generics/err_infer_type_arg.mtm)。

### §4.3 无 turbofish ✅

matum **没有** Rust 的 `::<T>`（turbofish）语法，显式类型实参统一用圆括号 `(T)`。

---

## §5 引用与指针类型构造

matum 提供双轨制的引用与裸指针类型，用**类型构造器 + 圆括号**表达（部分语法 ADR-0033 仍为 Proposed，但解析与基础测试已落地）。

### §5.1 类型构造器 ✅

| 形式 | 含义 |
| --- | --- |
| `ref(T)` | 共享（只读）引用 |
| `mut ref(T)` | 可变引用 |
| `pointer(T)` | 可变裸指针 |
| `pointer(immut T)` | 只读裸指针（`immut` 仅允许出现在 `pointer(...)` 内） |
| `const T` | 顶层 `const` 限定 |

```matum
let r: ref(i32) = borrow(x);
let m: mut ref(i32) = borrow_mut(x);
let p: pointer(u8) = null;
let q: pointer(immut u8) = ...;
let c: const i32 = 42;
```

> ⚠️ `immut` 单独出现（如 `immut i32`）会报错，必须包在 `pointer(...)` 内；`mut` 后面必须紧跟 `ref`。
- **测试**：正例 [test_ref_basics.mtm](../../../tests/refs/test_ref_basics.mtm)、[test_ref_borrow.mtm](../../../tests/refs/test_ref_borrow.mtm)；负例 [err_immut_standalone.mtm](../../../tests/refs/err_immut_standalone.mtm)、[err_mut_ref_immut.mtm](../../../tests/refs/err_mut_ref_immut.mtm)、[err_pimmut_immut.mtm](../../../tests/refs/err_pimmut_immut.mtm)。

### §5.2 一元运算 `address` / `dereference` / `borrow` / `borrow_mut` ✅

这些是**一元运算符**，用圆括号包裹操作数（非 C 的 `&`/`*` 符号）。

```matum
let a = address(x);          // 取地址（裸指针）
let v = dereference(p);      // 解引用裸指针（unsafe）
let r = borrow(x);           // 共享借用
let m = borrow_mut(x);       // 可变借用
```

- **约束**：`dereference` 解引用裸指针须在 `unsafe` 上下文（ADR-0032）；`borrow`/`borrow_mut` 有借用规则约束（不能借用常量、不能通过 `mut ref` 修改不可变对象等）。
- **测试**：正例 [test_ref_borrow.mtm](../../../tests/refs/test_ref_borrow.mtm)；负例 [err_deref_ptr_unsafe.mtm](../../../tests/refs/err_deref_ptr_unsafe.mtm)、[err_deref_pimmut_unsafe.mtm](../../../tests/refs/err_deref_pimmut_unsafe.mtm)、[err_borrow_nonlvalue.mtm](../../../tests/refs/err_borrow_nonlvalue.mtm)、[err_borrow_mut_const.mtm](../../../tests/refs/err_borrow_mut_const.mtm)、[err_ref_write.mtm](../../../tests/refs/err_ref_write.mtm)。

### §5.3 限制 ✅

- 引用/指针**不支持**指向函数类型（`ref(function...)`、`pointer(function...)` 报错）。
- 函数指针用独立的 `function` 类型表达（ADR-0026）。

---

## §6 内建伪函数与类型运算

这些「伪函数」由编译器在 IR 层直接识别并降级，不是普通函数。

### §6.1 `size_of` / `align_of` / `offset_of` ✅

- `size_of(T)`：类型的字节大小。
- `align_of(T)`：类型的对齐字节数。
- `offset_of(Struct, field)`：结构体字段的字节偏移（第一个参数必须是结构体类型，第二个是字段名）。

```matum
let sz = size_of(i32);            // 4
let al = align_of(f64);           // 8
let off = offset_of(Point, y);    // 4
```

> ⚠️ 拼写是带下划线的 `size_of` / `align_of` / `offset_of`，不是 `sizeof` / `alignof` / `offsetof`。
- **测试**：[packed_align.mtm](../../../tests/layout/packed_align.mtm)。

### §6.2 `cast` 与类型转换 ✅

有三种等价写法（`parse_to_cast_type` 维护一张类型名 → 目标类型的表）：

1. `cast(T, expr)` —— 显式关键字。
2. `T(expr)` —— 类型名当函数调用（如 `i32(x)`）。
3. `expr.to_i32()` —— 方法调用式简写。

```matum
let a = cast(i32, f);      // 1
let b = i32(f);            // 2
let c = f.to_i32();        // 3
```

- **约束**：转换目标必须是整数、指针或函数类型。
- **可用目标**：`to_i8/to_i16/to_i32/to_i64/to_u8/to_u16/to_u32/to_u64/to_usize/to_isize/to_int/to_number/to_byte/to_char`。
- **测试**：[test_fp_overload_cast.mtm](../../../tests/functions/test_fp_overload_cast.mtm)、[test_enum_to_number.mtm](../../../tests/datatypes/test_enum_to_number.mtm)。

### §6.3 `new` / `delete`（堆分配/释放）✅

- `new Type(...)` / `new Type`：堆上分配对象，返回指针。
- `delete expr;`：释放 `new` 分配的堆对象。

```matum
let obj = new Point(1, 2);
delete obj;
```

- **约束**：`new` 的类型必须存在；`delete` 的参数必须是指针类型。
- **测试**：正例 [test_class_new.mtm](../../../tests/class/test_class_new.mtm)、[test_class_new_default.mtm](../../../tests/class/test_class_new_default.mtm)；负例 [test_class_err_new_unknown.mtm](../../../tests/class/test_class_err_new_unknown.mtm)、[test_class_err_new_args.mtm](../../../tests/class/test_class_err_new_args.mtm)、[test_class_err_delete_nonptr.mtm](../../../tests/class/test_class_err_delete_nonptr.mtm)。

### §6.4 内建 intrinsic 函数 ✅

由编译器直接识别并降级的内建函数（`is_intrinsic`）：

| 函数 | 说明 | 需 unsafe |
| --- | --- | --- |
| `volatile_read(p)` / `volatile_write(p, v)` | volatile 读写（ADR-0024） | ✅ |
| `atomic_load(p)` / `atomic_store(p, v)` | 原子读写（ADR-0025） | ✅ |
| `atomic_fetch_add(p, v)` / `atomic_exchange(p, v)` | 原子算术/交换 | ✅ |
| `atomic_compare_exchange(p, expected, desired)` | 原子比较交换 | ✅ |
| `memory_barrier()` | 内存屏障（ADR-0025） | ✅ |
| `panic("msg")` | 触发 panic（ADR-0051） | 否 |
| `__write_cp(...)` / `__read_byte()` / `__write_byte(...)` | 端口/字节 I/O | 否 |
| `__str_len(...)` / `__str_slice(...)` | 字符串操作 | 否 |
| `__file_open(...)` / `__file_close(...)` / `__file_read(...)` / `__file_write(...)` | 文件 I/O | 否 |
| `read_file_arg(...)` | 读取命令行文件参数 | 否 |

```matum
unsafe {
    volatile_write(addr, 0xB8000);
    memory_barrier();
}
panic("unreachable");
```

- **测试**：volatile/atomic 见 `tests/unsafe/`（[err_volatile_not_unsafe.mtm](../../../tests/unsafe/err_volatile_not_unsafe.mtm)、[err_atomic_not_unsafe.mtm](../../../tests/unsafe/err_atomic_not_unsafe.mtm)）；panic 见 `tests/panic/`。

---

## §7 上下文关键字与类型别名

matum 有些「关键字」其实是**上下文相关**的普通标识符，只在特定位置被识别，其余位置仍可作变量名。

### §7.1 `as`（import / use 别名）✅

`as` **不是**保留字：仅在 `import "..." as alias;` 与 `use path as alias;` 中作为别名引导词出现，其余位置是普通标识符（故不占用标识符空间）。

```matum
import "math" as m;
use os::kernel::alloc as alloc;
```

### §7.2 `use`（命名空间导入）✅

`use` 是上下文关键字：仅当后跟标识符时按命名空间导入解析（`use path [as alias];`）。

```matum
use std::collections;
use std::io as io2;
```

### §7.3 可见性与声明关键字 ✅

`module`、`namespace`、`export`、`public`、`package`、`private`、`let`、`function`、`extern`、`import` 等是真正的保留字，定义模块/命名空间/可见性与声明结构。

```matum
module mymod;
export function f(): i32 { ... }      // export 与 public 等价
public function g(): i32 { ... }
package function h(): i32 { ... }     // 包内可见
private function k(): i32 { ... }     // 私有
```

### §7.4 类型别名关键字 ✅

整数类型有多种等价拼写（见 [keywords.md](./keywords.md)）：

| 关键字 | 等价于 |
| --- | --- |
| `int` | 平台整型 |
| `char` | 1 字节整型 |
| `String` / `string` | 字符串类型 |
| `long` | `i64` |
| `short` | `i16` |
| `word` | `u16` |
| `dword` | `u32` |
| `qword` | `u64` |
| `byte` | `u8` |

```matum
let a: word = 0xFFFF;    // == u16
let b: qword = 0;        // == u64
let c: long = 0;         // == i64
```

---

## §8 `extern` 语法形态

`extern` 关键字有三种形态：

### §8.1 `extern function`（裸外部函数声明）✅

声明外部函数（无函数体，`;` 结尾），用于调用外部汇编器/链接器提供或前向声明的函数。

```matum
extern function puts(s: String): i32;
```

### §8.2 `extern let`（外部数据符号）✅

声明外部全局数据符号（ADR-0047），可配合 `#[linker_symbol]` 使用裸符号名，可加 `immut` 表示只读。

```matum
extern let counter: i32;
#[linker_symbol]
extern let kernel_end: pointer(u8);
```

- **测试**：[s2_immut_and_linker_symbol.mtm](../../../tests/extern_let/s2_immut_and_linker_symbol.mtm)、[array_and_struct_ref.mtm](../../../tests/extern_let/array_and_struct_ref.mtm)；负例见 `tests/extern_let/`。

### §8.3 `extern "<abi>" function`（显式调用约定）✅（C11；L2 下 S2 用例跳过）

`extern` 后跟一个**字符串字面量**指定调用约定（ADR-0053 S2 / TC-0178）。合法值**大小写敏感**：

| 标签 | 含义 |
| --- | --- |
| `"C"` | 与目标默认 ABI 等价 |
| `"win64"` | Win64 ABI |
| `"sysv64"` | System V AMD64 ABI |
| `"efiapi"` | UEFI 调用约定 |

- **形态**：可只写声明（`;` 结尾），也可带函数体定义；带标签的函数**总是公开导出**，未显式给 `#[export_name]` 时以源函数名为对外符号名。
- **约束**：带标签函数显式写 `private` / `package` 报错；非默认 ABI 的函数**不得取址**（不能当函数指针）；未知 ABI 报错。

```matum
extern "C" function c_add(a: i64, b: i64): i64;                    // 仅声明
extern "sysv64" function m_sum8(a: i64, b: i64): i64 { ... }       // 定义（SysV 约定）
extern "C" unsafe function m_call_c(a: i64): i64 { return c_add(a, 2); }
extern "efiapi" function uefi_entry(h: pointer(u8), sys: pointer(u8)): i64 { ... }
```

- **使用场景**：与 C/GCC（`sysv64`）或 Win64/EFI 运行时互操作；Linux 宿主下 GCC 互操作夹具见 [interop.mtm](../../../tests/abi/linux_fixtures/interop.mtm)。
- **测试**：`tests/abi/` 套件（[test.py](../../../tests/abi/test.py)）覆盖 SysV i64/栈参数/浮点/i128/聚合/隐藏 sret/naked/调用方寄存器保护、C/efiapi/win64 定义导出、跨模块导出、仅声明调用，以及未知 ABI、可见性冲突、非默认 ABI 取址、ABI 冲突、8086-rom 拒绝等负例。

---

## §9 语句级特殊语法

### §9.1 `asm { ... }`（内联汇编）✅

`asm` 关键字后跟 `{ ... }` 块，块内是原始汇编文本，词法阶段按花括号深度**原样捕获**（不带方言信息，交由后端方言渲染）。

```matum
unsafe function out_byte(port: u16, value: u8): void {
    asm {
        mov dx, [port]
        mov al, [value]
        out dx, al
    }
}
```

- **约束**：内联汇编须在 `unsafe` 上下文（ADR-0032）；块必须以 `{` 开头（缺花括号报错），未闭合报错。
- **测试**：正例 [inline_asm.mtm](../../../tests/asm/inline_asm.mtm)、[inline_asm_features.mtm](../../../tests/asm/inline_asm_features.mtm)、[inline_asm_directive.mtm](../../../tests/asm/inline_asm_directive.mtm)；负例 [inline_asm_unterminated.mtm](../../../tests/asm/inline_asm_unterminated.mtm)、[inline_asm_no_brace.mtm](../../../tests/asm/inline_asm_no_brace.mtm)、[err_asm_not_unsafe.mtm](../../../tests/unsafe/err_asm_not_unsafe.mtm)。

### §9.2 `defer`（延迟执行，LIFO）✅

`defer` 后跟单条语句或 `{ ... }` 块，登记在当前作用域结束时执行；多个 `defer` 按**后进先出（LIFO）**顺序执行（TC-0045）。

```matum
function f(): void {
    defer print("first\n");    // 后执行
    defer print("second\n");   // 先执行
}   // 输出：second 然后 first
```

- **约束**：`defer` 块内不能 `return`、不能跳出作用域（`break`/`continue` 受控）。
- **测试**：正例 [lifo_and_return.mtm](../../../tests/defer/lifo_and_return.mtm)、[stack_align.mtm](../../../tests/defer/stack_align.mtm)、[loop_break_continue.mtm](../../../tests/defer/loop_break_continue.mtm)；负例 [err_return_in_defer.mtm](../../../tests/defer/err_return_in_defer.mtm)、[err_break_escape.mtm](../../../tests/defer/err_break_escape.mtm)。

### §9.2b `errdefer`（错误早退清理，共享 LIFO）✅

`errdefer` 后跟单条语句或 `{ ... }` 块，仅允许出现在返回类型为 `Result` 形状（`{Ok, Err}` 各 1 负载）的函数体内，与 `defer` 共享同一条 LIFO 注册栈（ADR-0058 / TC-0260）。

```matum
function open_all(flag: i32): Res {
    errdefer cleanup_a();      // 仅在 Err / ? / 动态 Err 返回时执行
    defer unlock_lock();       // 正常与错误路径都执行，保持严格 LIFO
    let v: i32 = step(flag)?;
    return Res::Ok(v);         // 零开销跳过 errdefer
}
```

- **约束**：注册时静态扫描块体，禁止 `return`、`?`、以及跳出该 `errdefer` 块的 `break`/`continue`；L2 8086-rom 后端显式拒绝。
- **测试**：正例 [errdefer_lifo.mtm](../../../tests/errdefer/errdefer_lifo.mtm)；负例 [err_non_result.mtm](../../../tests/errdefer/err_non_result.mtm)、[err_return_in_errdefer.mtm](../../../tests/errdefer/err_return_in_errdefer.mtm)、[err_qmark_in_errdefer.mtm](../../../tests/errdefer/err_qmark_in_errdefer.mtm)、[err_break_in_errdefer.mtm](../../../tests/errdefer/err_break_in_errdefer.mtm)。

### §9.2c `linear`（线性资源标记与跨边界原语）✅

`linear` 用于修饰必须显式消费一次的资源类型（`linear struct` / `linear enum` / `linear type Name[T] = struct`），纯前端三态消费检查（`Uninit` / `Init` / `Consumed`），零 Drop Flag、无隐式析构（ADR-0059 / TC-0261）。

```matum
linear struct Handle { id: i32; }

function test_errdefer(fail: i32): Res {
    let h: Handle = make_handle(9);
    errdefer free_handle(h);   // 仅 Err 早退路径消费
    if (fail != 0) {
        return Res::Err(1);
    }
    return Res::Ok(h);         // Ok 路径仍允许移交
}

function into_raw_example(h: Handle): i32 {
    let raw: i32;
    unsafe { raw = linear_into_raw(h.id); }
    let _c: i32 = free_handle(h);
    return raw;
}
```

- **约束**：聚合/枚举含线性成员必须显式标 `linear`；禁线性全局变量；拦截 use-after-move、覆盖未消费变量、作用域退出泄漏、分支汇合不一致、循环内消费外层线性变量、`defer`/`errdefer` 注册后重复消费；`linear_into_raw` / `linear_from_raw` 仅限 `unsafe` 块内调用（0 条额外机器指令）。
- **测试**：正例 [linear_basic.mtm](../../../tests/linear/linear_basic.mtm)；负例 [err_struct_contagion.mtm](../../../tests/linear/err_struct_contagion.mtm)、[err_enum_contagion.mtm](../../../tests/linear/err_enum_contagion.mtm)、[err_global_linear.mtm](../../../tests/linear/err_global_linear.mtm)、[err_leak_scope_exit.mtm](../../../tests/linear/err_leak_scope_exit.mtm)、[err_use_after_move.mtm](../../../tests/linear/err_use_after_move.mtm)、[err_overwrite_unconsumed.mtm](../../../tests/linear/err_overwrite_unconsumed.mtm)、[err_branch_inconsistent.mtm](../../../tests/linear/err_branch_inconsistent.mtm)、[err_loop_consume_outer.mtm](../../../tests/linear/err_loop_consume_outer.mtm)、[err_double_defer_consume.mtm](../../../tests/linear/err_double_defer_consume.mtm)、[err_into_raw_outside_unsafe.mtm](../../../tests/linear/err_into_raw_outside_unsafe.mtm)。

### §9.3 `static_assert(cond);`（编译期断言）✅

`static_assert` 后跟 `(表达式);`，在编译期求值，条件为假则编译失败。

```matum
static_assert(size_of(i32) == 4);
static_assert(align_of(Point) >= 8);
```

- **测试**：正例 [static_assert_ok.mtm](../../../tests/layout/static_assert_ok.mtm)；负例 [err_static_assert.mtm](../../../tests/layout/err_static_assert.mtm)。

### §9.4 `unsafe`（不安全边界）✅

`unsafe` 有两种形态：`unsafe { ... }` 块与 `unsafe function`。进入不安全边界后才能使用 volatile/atomic 内建、内联汇编、裸指针解引用、`extern let` 读取等操作（ADR-0032）。

```matum
unsafe {
    volatile_write(addr, v);
    let x = dereference(p);
}

unsafe function raw_op(p: pointer(u8)): u8 {
    return dereference(p);
}
```

- **测试**：正例 [unsafe_block_deref.mtm](../../../tests/unsafe/unsafe_block_deref.mtm)、[unsafe_block_nested.mtm](../../../tests/unsafe/unsafe_block_nested.mtm)；负例 [err_deref_not_unsafe.mtm](../../../tests/unsafe/err_deref_not_unsafe.mtm)、[err_extern_not_unsafe.mtm](../../../tests/unsafe/err_extern_not_unsafe.mtm)。

### §9.5 `match`（模式匹配）✅

`match <scrutinee> { 模式 => 表达式, ... }`（ADR-0038 S2）。模式为枚举变体名，可带括号绑定负载，支持通配符 `_`。

```matum
match r {
    Ok(v) => v,               // 绑定负载 v
    Err(e) => 0,              // 绑定负载 e
    _ => -1,                  // 通配符（须最后）
}
```

- **约束**：至少一个分支；`match` 对象必须是枚举类型；要求穷尽性；`_` 通配符须放最后；变体绑定个数须与负载个数一致。
- **测试**：正例 [test_payload_enum.mtm](../../../tests/datatypes/test_payload_enum.mtm)、[test_enum_simple.mtm](../../../tests/datatypes/test_enum_simple.mtm)、[test_match_aggregate_payload.mtm](../../../tests/generics/test_match_aggregate_payload.mtm)、[test_match_aggregate_result.mtm](../../../tests/generics/test_match_aggregate_result.mtm)；负例 [err_match_empty.mtm](../../../tests/generics/err_match_empty.mtm)、[err_match_non_enum.mtm](../../../tests/generics/err_match_non_enum.mtm)、[err_match_nonexhaustive.mtm](../../../tests/generics/err_match_nonexhaustive.mtm)、[err_match_unknown_variant.mtm](../../../tests/generics/err_match_unknown_variant.mtm)、[err_match_wildcard_last.mtm](../../../tests/generics/err_match_wildcard_last.mtm)、[err_match_bind_count.mtm](../../../tests/generics/err_match_bind_count.mtm)、[err_match_aggregate_bind_count.mtm](../../../tests/generics/err_match_aggregate_bind_count.mtm)。

---

## 附录：一页速查表

| 语法 | 关键字/符号 | 主要形态 | 状态 |
| --- | --- | --- | --- |
| 属性 | `#[...]` | `#[layout]`/`#[packed]`/`#[align]`/`#[must_use]`/`#[naked]`/`#[interrupt]`/`#[panic_handler]`/`#[linker_symbol]`/`#[section]`/`#[export_name]` | ✅ |
| 作用域解析 | `::` | `ns::path` | ✅ |
| 成员访问 | `.` | `obj.field` | ✅ |
| 分支箭头 | `=>` | `pat => expr` | ✅ |
| 错误传播 | `?` | `expr?` | ✅ |
| 不等比较 | `!=` | `a != b` | ✅ |
| 字符串转义 | `\n` `\t` `\r` `\\` `\"` `\uXXXX` `\UXXXXXXXX` | 仅 7 种 | ✅ |
| 数字前缀 | `0x` `0o` `0b` | 十六/八/二进制 | ✅ |
| 数字分隔符 | `_` | 仅数字之间 | ✅ |
| 整数后缀 | `i128` `u128` | 128 位字面量 | ✅ |
| 空指针 | `null` | `p = null` | ✅ |
| 泛型函数 | `[T]` | `fn f[T](...)` | ✅ |
| 类型实参/别名 | `(T)` | `Vec(i32)` | ✅ |
| 引用/指针类型 | `ref(T)` `mut ref(T)` `pointer(T)` `pointer(immut T)` `const T` | 类型构造 | ✅ |
| 一元指针运算 | `address` `dereference` `borrow` `borrow_mut` | `address(x)` | ✅ |
| 类型运算 | `size_of` `align_of` `offset_of` | `size_of(T)` | ✅ |
| 类型转换 | `cast` `T(x)` `x.to_i32()` | 三种等价 | ✅ |
| 堆分配 | `new` `delete` | `new T(...)` / `delete p;` | ✅ |
| 内建 intrinsic | `volatile_*` `atomic_*` `memory_barrier` `panic` `__*` | 编译器识别 | ✅ |
| 上下文关键字 | `as` `use` | 别名/导入 | ✅ |
| 外部声明 | `extern` | `extern function` / `extern let` / `extern "<abi>" function` | ✅ |
| 内联汇编 | `asm { ... }` | 原文捕获 | ✅ |
| 延迟执行 | `defer` | `defer stmt` | ✅ |
| 错误早退清理 | `errdefer` | `errdefer stmt` | ✅ |
| 线性资源 | `linear` | `linear struct`/`enum`/`type` + `linear_into_raw`/`linear_from_raw` | ✅ |
| 编译期断言 | `static_assert` | `static_assert(cond);` | ✅ |
| 不安全边界 | `unsafe` | `unsafe {}` / `unsafe function` | ✅ |
| 模式匹配 | `match` | `match e { pat => expr }` | ✅ |
