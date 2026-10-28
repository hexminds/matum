# Matum 内存管理设计（内核类型与函数）

**版本：** 1.0（草案）
**日期：** 2026-10-28
**范围：** 将内存管理相关的数据类型与常用函数纳入语言内核，并给出 `struct` / `class` 的实现建议。

---

## 目录

1. [目标与范围](#1-目标与范围)
2. [现状](#2-现状)
3. [设计原则](#3-设计原则)
4. [内核分层](#4-内核分层)
5. [类型与函数清单](#5-类型与函数清单)
   - 5.1 [分配原语](#51-分配原语l1函数)
   - 5.2 [字节操作](#52-字节操作l2函数)
   - 5.3 [借用视图](#53-借用视图l3struct)
   - 5.4 [拥有容器](#54-拥有容器l5class)
   - 5.5 [错误模型](#55-错误模型l4struct--整数常量)
   - 5.6 [关于 Allocator](#56-关于-allocator不建议做成类型)
6. [struct 还是 class：决策表](#6-struct-还是-class决策表)
7. [必须先行确定的语义](#7-必须先行确定的语义)
8. [落地顺序](#8-落地顺序)
9. [未决问题](#9-未决问题)

---

## 1. 目标与范围

**目标**

- 把内存管理的基础类型与函数收进语言内核，成为所有程序可直接使用的公共基础。
- 明确每个类型用 `struct` 还是 `class` 实现，并给出可执行的落地顺序。

**非目标（本期不做）**

- 垃圾回收（GC）。
- 自动析构（见 §7.1，本期只约定显式 `deinit`）。
- 可插拔 / 多态分配器（依赖函数指针或接口派发，语言当前不具备）。

**“内核”的界定**

Matum 的“内核”由两部分组成：

1. **编译器 intrinsic**：只有编译器 / 平台才能实现的部分（syscall、格式化输出、文件句柄），在 `src/codegen.c` 的 `is_intrinsic` 中登记。
2. **预置源（prelude）**：随每个程序自动编译的 `.mtm` 源，由 `src/main.c` 的 `read_stdio_pair` 拼接：`stdio.mtm` + `bytebuffer.mtm` + `memory.mtm` + `buffer.mtm` + `fileio_intrinsics.mtm` + 平台 stdio。

原则：**能用 `.mtm` 表达的一律放 prelude，不进入 codegen**（避免 codegen 膨胀、保护自举）。

## 2. 现状

- 预置库已有：
  - `src/lib/memory.mtm`：`extern` 的 `memcpy` / `memmove` / `memset` / `memcmp`，以及做空长度保护的 `memory_copy` / `memory_move` / `memory_set` / `memory_compare` 包装。
  - `src/lib/bytebuffer.mtm`：`struct Slice { data: pointer(byte); length: usize; }`、`struct ByteBuffer { data: byte[]; length: usize; capacity: usize; }`，配套自由函数 `byte_buffer_read/write/append/append_bytes`。注意二者都是**非拥有**的：存储由调用方提供（见其文件头注释）。
- `new` / `delete` 已实现：`new` 走 `malloc` + 清零（可选调用 `init`），`delete` 走 `free`；**没有析构函数**。
- 语言约束（直接影响类型设计）：
  - 无 `enum`、无 `const`、无函数指针、无 `virtual` / vtable（方法为静态解析）。
  - `struct`：值类型，**不能有方法、不能继承**。
  - `class`：值类型，**可以有方法与 `init`，支持单继承**；`new ClassName(...)` 可在堆上创建。
  - 两类都按值语义（按位拷贝）。
- 参考原型：`src/string/string_design/sys_string.h` / `sys_string.c`（C 版设计草图，定义 `ByteSlice` / `Str` / `CStr` / `ByteBuffer` / `String` / `Allocator` 与 `StringResult` 等）。

## 3. 设计原则

1. **数据用 `struct`，对象用 `class`。**
   - 纯数据、借用视图、结果记录、FFI 记录 → `struct`。
   - 拥有资源、携带不变量、需要行为 → `class`。
2. **不变量随数据走。** `length ≤ capacity`、所有权、扩容溢出检查等应封装在 class 的方法里，而不是散落在自由函数调用点。
3. **内核最小化。** prelude 会编译进每个程序，类型越少越好；高级封装尽量按需 `import`。
4. **平台无关命名。** 对外暴露 `alloc` / `realloc` / `dealloc` 等平台中立的分配原语。

## 4. 内核分层

| 层 | 内容 | 归属 | 位置 |
|---|---|---|---|
| L0 平台原语 | syscall、格式化打印、文件句柄 | intrinsic | codegen（`is_intrinsic`） |
| L1 分配原语 | `alloc` / `realloc` / `dealloc` | 函数 | `src/lib/memory.mtm` |
| L2 字节操作 | `memcpy` / `memmove` / `memset` / `memcmp` | 函数 | `src/lib/memory.mtm` |
| L3 借用视图 | `Slice` / `Str` / `CStr` | struct | `src/lib/memory.mtm` / 新增 |
| L4 错误模型 | 错误码常量 + `*Result` | struct | `src/lib/memory.mtm` |
| L5 拥有容器 | `ByteBuffer` / `Vec`、`StrBuf` | class | `src/lib/buffer.mtm`（新增） |

## 5. 类型与函数清单

### 5.1 分配原语（L1，函数）

```matum
function alloc(size: usize): pointer(byte);                        // 失败返回 null
function realloc(p: pointer(byte), old_size: usize,
                 new_size: usize): pointer(byte);
function dealloc(p: pointer(byte)): void;
```

- 现只登记了 `malloc` / `free`，需补 `realloc`（在 MASM 的 extern 列表中登记后才可链接）。
- 内核统一使用 `alloc` / `realloc` / `dealloc` 命名，屏蔽平台差异。

### 5.2 字节操作（L2，函数）

沿用 `memory.mtm` 现状（`memory_copy` / `memory_move` / `memory_set` / `memory_compare`）。它们已是“空长度安全”的包装，保留即可。

### 5.3 借用视图（L3，**struct**）

```matum
struct Slice { data: pointer(byte); length: usize; }   // 任意字节，不拥有
struct Str   { ptr: pointer(byte);  length: usize; }   // 借用的 UTF-8 文本
struct CStr  { ptr: pointer(byte); }                   // 借用的 NUL 结尾串（不保证 UTF-8）
```

- **为什么 struct**：POD、可平凡拷贝、零成本；无需方法；与现有 `Slice` 保持一致。
- 生命周期：借用视图不得长于其后备存储（当前无生命周期检查，靠约定与文档约束）。

### 5.4 拥有容器（L5，**class**）

```matum
class ByteBuffer {
    data: pointer(byte);
    length: usize;
    capacity: usize;

    function init(): void;                        // 置零
    function deinit(): void;                      // 与 init 对称
    function reserve(needed: usize): bool;        // 扩容（含溢出检查）
    function append(bytes: Slice): bool;
    function as_slice(): Slice;
}
```

- **为什么 class**：
  1. 拥有堆内存、存在 `length ≤ capacity` 等**不变量**，方法是最好的归属；
  2. `init` 提供构造、`deinit` 提供显式析构，命名与语言现有关键字一致；
  3. class 仍是值类型，句柄可栈上（`let b: ByteBuffer; b.init();`），也可 `new ByteBuffer()` 放堆上。
- owned 的 UTF-8 字符串同理，建议命名 **`StrBuf`**（见 §7.4）。

### 5.5 错误模型（L4，**struct** + 整数常量）

```matum
// 无 enum，用顶层常量（或返回常量的函数）表达
function STRING_OK(): int { return 0; }
function STRING_ERR_OUT_OF_MEMORY(): int { return 2; }

struct StringResult { error: int; offset: usize; }
```

- matum 无 `enum`，错误码用常量表达；结果用 `struct` 承载 `error` 与 `offset`（offset 用于 UTF-8 校验定位）。

### 5.6 关于 Allocator：不建议做成类型

C 原型把 `Allocator` 定义为“函数指针结构体”。Matum **没有函数指针、没有 `virtual` / vtable**，方法为静态解析，因此**无法表达运行期多态分配器**：

- 把 `Allocator` 做成 class 基类只能复用代码，不能在运行期替换分配实现；
- 结论：**本期不引入 `Allocator` 类型**，分配器即 §5.1 的模块级函数；
- 待语言支持函数指针或接口派发后，再考虑可插拔分配器。

## 6. struct 还是 class：决策表

| 类型 | 形态 | 理由 |
|---|---|---|
| `Slice` / `Str` / `CStr` | struct | 借用视图，POD，无行为 |
| `StringResult` 等结果 | struct | 纯数据 |
| `ByteBuffer` / `Vec` | class | 拥有内存，`length ≤ capacity` 不变量，需方法 |
| `StrBuf`（owned UTF-8） | class | 同上 + UTF-8 不变量 |
| `Allocator` | —（不做类型） | 无函数指针 / 多态 |
| `alloc` / `realloc` / `dealloc`、`memory_*` | 函数 | 平台 / 字节原语 |

一句话判据：**看它是否“拥有资源并对资源维持不变量”：是则用 `class`，否则用 `struct`。**

## 7. 必须先行确定的语义

> 这三条比“struct 还是 class”更根本，未定则类型设计悬空。

### 7.1 析构与所有权

- 语言**无析构函数**，`delete` 仅做 `free`。
- 约定：拥有资源的 class 必须提供 `init` / `deinit`，并**由调用方显式 `deinit`**。
- 可选项（后续）：让 `delete` 或作用域退出自动调用 `deinit`（需编译器改动，非本期）。

### 7.2 拷贝语义（关键）

- 值类型按位拷贝：拷贝一个持有指针的 `ByteBuffer` 会**共享同一块堆内存**，随后各自 `deinit` → **双重释放**。
- 必须在以下三选一中定案（建议先选定并在文档 + 测试中固定）：
  1. **禁用拷贝**：拥有型 class 不允许按值拷贝（需语言支持，或仅靠约定 + 测试守规）；
  2. **显式深拷贝**：提供 `.clone()`；默认拷贝仍是浅拷贝，但文档明确“禁止直接拷贝拥有型容器”；
  3. **move 语义**：拷贝 / 赋值后源指针置空（需语言支持）。
- 在本期（无语言支持）下，建议采用 **方案 2 + 约定**：提供 `clone()`，并声明拥有型容器不得按值传递 / 赋值。

### 7.3 失败与 panic 策略

- 分配失败：`alloc` 返回 `null`，上层返回 `false` / 错误码（**不 panic**）。
- 需明确：`reserve` / `append` 在失败时是否保持对象不变——建议保证“**失败不改变原状态**”。

### 7.4 命名冲突

- `String` 已是编译器内置类型（`TOK_STRING_TYPE`，带字符串字面量）。
- 拥有型可增长字符串建议命名 **`StrBuf`**（或 `StringBuilder`），借用视图用 `Str`，避免与内置 `String` 混淆。

## 8. 落地顺序

1. **L1**：在 `memory.mtm` 补 `alloc` / `realloc` / `dealloc`（+ `usize` 溢出检查助手），并在 codegen 的 MASM extern 列表补 `realloc`。
2. **L3**：把借用视图定为 struct（保留 `Slice`，新增 `Str` / `CStr`）。
3. **L5**：新增 `src/lib/buffer.mtm`，用 class 实现 `ByteBuffer` / `Vec`、`StrBuf`（`init` / `deinit` / `reserve` / `append`）。
4. **L4**：错误码常量 + `*Result` struct。
5. **不建** `Allocator` 类型。
6. 先用文档 + 测试固定**拷贝 / 析构语义**（§7.1–7.2），再铺开类型。
7. 将新增 prelude 文件接入 `src/main.c` 的 `read_stdio_pair` 拼接链，并补测试用例。

## 9. 未决问题

- 是否引入自动析构（`delete` / 作用域退出调用 `deinit`）？
- 拷贝语义的最终选型（禁用 / `clone` / move）？
- 是否需要 `Span(T)` 之类的泛型视图？（当前无泛型，暂以 `Slice` 覆盖字节场景。）
- 是否需要 `Vec` 之外的容器（如 `Map`）？不属于内存基础，另行设计。
- prelude 是否改为按需 `import`，以减小每个程序的编译体积？

## 10. 实现说明（2026-10-28）

已按 §8 落地（L1/L3/L5/L4，未建 `Allocator`），代码位置：`src/lib/memory.mtm`、`src/lib/buffer.mtm`、`tests/memory/`。API 与使用约定详见 [../implementation/memory-implementation.md](../implementation/memory-implementation.md)。实现过程中确认了以下编译器现状与设计取舍：

1. **struct 按值传参 / 返回已由编译器支持**（sret 隐藏指针，见 [architecture.md](architecture.md) §7.1.1）。视图仍不以返回值传递，统一改用 pointer 出参，如 `as_slice(out: pointer(Slice)): void`、`as_str(out: pointer(Str)): void`，避免逐次调用复制整块结构体。
2. **pointer-to-struct 形参现已记录 struct 类型名**，可直接字段访问。库内保留 `let o: pointer(Slice) = out;` 的局部拷贝写法，语义不变。
3. **`realloc` 采用 C 两参数签名**：设计原拟 `realloc(p, old_size, new_size)` 包装，但 extern 与用户函数同名重载在 MASM 下会被同样 mangle（`matum_fn_realloc__ovN`）导致链接失败。故直接暴露 `extern function realloc(p: pointer(byte), new_size: usize): pointer(byte);`；`old_size` 本就只服务于已否决的 `Allocator`，放弃无损失。
4. **usize 算术为 32 位取模、比较为 signed**：`4294967295 + 1 == 0`，且 `>=` 等比较走 signed 路径。因此容量实际上界取 2^31：`reserve` 中检查 `needed >= 2147483647` 即拒绝；`usize_mul_overflow` 用 46341（⌊√2^31⌋）预检避免 signed 除法误判。
5. **无位运算 `&`、无十六进制字面量**：`utf8_validate` 中的续字节判断 `(b & 0xC0) == 0x80` 改写为范围判断 `b >= 128 && b < 192`，掩码常量全部使用十进制。
6. **无 `true` / `false` 字面量**：bool 以 `1` / `0` 表达。

§7.1–7.3 语义已按文档结论固定：`init` / `deinit` 显式配对、`clone()` 深拷贝 + 禁止按值拷贝拥有型容器（约定）、`reserve` / `append` 失败不改变原状态。以上均已写入 `buffer.mtm` 头注释并由 `tests/memory/` 用例覆盖（全量回归 60/60 通过）。
