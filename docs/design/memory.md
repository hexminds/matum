---
title: Matum 内存管理设计（内核类型与函数）
doc_id: DESIGN-MEMORY
version: 0.9
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# Matum 内存管理设计（内核类型与函数）

**版本：** 1.1
**日期：** 2026-10-29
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
2. **预置源（prelude）**：随每个程序自动编译的 `.mtm` 源，由 `src/main.c` 的 `read_stdio_pair` 定位并按文件独立加载（TC-0132 切片 1 解除源码级串联）：`stdio.mtm` + `byte_buffer.mtm` + `memory.mtm` + `alloc_heap.mtm` + `buffer.mtm` + `fileio_intrinsics.mtm` + 平台 stdio；每个文件均声明自己的 `module`，与 L2 `maybe_add_prelude` 对齐。

原则：**能用 `.mtm` 表达的一律放 prelude，不进入 codegen**（避免 codegen 膨胀、保护自举）。

## 2. 现状

- 预置库已有：
  - `src/lib/memory.mtm`（`module core.memory;`）：`extern` 的 `memcpy` / `memmove` / `memset` / `memcmp`；usize 溢出助手、借用视图 `Slice` / `Str` / `CStr`、错误码枚举 `StringError` 与 `Result(T,E)` 使用，以及做空长度保护的 `memory_copy` / `memory_move` / `memory_set` / `memory_compare` 包装。按 FR-33 / ADR-0030 保持无堆；TC-0152 起还承载 core 零堆 UTF-8 原语（严格校验 `utf8_validate`、标量判定/长度、编解码、字符边界、字符计数、字节比较与检索），读 `Str.ptr` 的原语按 ADR-0032 标 `unsafe`。
  - `src/lib/alloc_heap.mtm`（`module alloc.heap;`）：L1 堆原语，含 `extern` 的 `malloc` / `realloc` / `free` 与导出 `alloc` / `dealloc`（TC-0133 从 `core.memory` 拆出）。
  - `src/lib/bytebuffer.mtm`：仅保留固定容量缓冲区的 4 个自由函数 `byte_buffer_read/write/append/append_bytes`，存储由调用方提供、**非拥有**（见其文件头注释）。`Slice` 已迁至 `memory.mtm`，旧的 `struct ByteBuffer` 已由 `buffer.mtm` 的 class 取代。
  - `src/lib/buffer.mtm`（`module alloc.buffer;`）：拥有型 class `ByteBuffer` / `StrBuf` / `Vec`；`utf8_validate` 已于 TC-0152 下沉至 `core.memory`，`StrBuf.append_text` 经 `import "memory"` 调用。
- `new` / `delete` 已实现：`new` 走 `malloc` + 清零（可选调用 `init`），`delete` 走 `free`；**没有析构函数**。
- 语言约束（直接影响类型设计）：
  - 已有 `enum`：变体按 4 字节有符号整数表示，可用 `to_number(v)` / `to_int(v)` 转为整数；仍无 `const`、无函数指针、无 `virtual` / vtable（方法为静态解析）。
  - `struct`：值类型，**不能有方法、不能继承**；已支持按值传参与按值返回（sret 隐藏指针）。
  - `class`：值类型，**可以有方法与 `init`，支持单继承**；`new ClassName(...)` 可在堆上创建。
  - 两类都按值语义（按位拷贝）。
  - 无 `true` / `false` 字面量，布尔值以 `1` / `0` 表达。
- 参考原型：`docs/reference/string_design/sys_string.h` / `sys_string.c`（C 版设计草图，定义 `ByteSlice` / `Str` / `CStr` / `ByteBuffer` / `String` / `Allocator` 与 `StringResult` 等）。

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
| L1 分配原语 | `alloc` / `realloc` / `dealloc` | 函数 | `src/lib/alloc_heap.mtm`（alloc 层，TC-0133） |
| L2 字节操作 | `memcpy` / `memmove` / `memset` / `memcmp` | 函数 | `src/lib/memory.mtm` |
| L3 借用视图 | `Slice` / `Str` / `CStr` | struct | `src/lib/memory.mtm` |
| L4 错误模型 | 错误码常量 + `*Result` | struct | `src/lib/memory.mtm` |
| L5 拥有容器 | `ByteBuffer` / `Vec`、`StrBuf` | class | `src/lib/buffer.mtm` |

## 5. 类型与函数清单

### 5.1 分配原语（L1，函数）

以下堆原语位于 `src/lib/alloc_heap.mtm`（`module alloc.heap;`，TC-0133 从 `core.memory` 拆出）；usize 溢出助手仍位于 `src/lib/memory.mtm`。

```matum
extern function malloc(size: usize): pointer(byte);
extern function realloc(p: pointer(byte), new_size: usize): pointer(byte);
extern function free(p: pointer(byte)): void;

function alloc(size: usize): pointer(byte);        // malloc 包装，失败返回 null
function dealloc(p: pointer(byte)): void;          // free 包装，null 安全
```

- `realloc` 直接暴露 C 两参数签名：`realloc(null, n)` 等价于 `alloc(n)`。三参数包装（`p, old_size, new_size`）会与 `extern realloc` 在 MASM 下被同样 mangle 而链接失败，故放弃；`old_size` 本就只服务于已否决的 `Allocator`。
- `realloc` 已在 `src/codegen.c` 的 MASM extern 列表中登记。
- 内核统一使用 `alloc` / `dealloc` 命名，屏蔽平台差异（`realloc` 保留原生名称）。

### 5.2 字节操作（L2，函数）

沿用 `memory.mtm` 现状（`memory_copy` / `memory_move` / `memory_set` / `memory_compare`）。它们已是“空长度安全”的包装，保留即可。

### 5.3 借用视图（L3，**struct**）

```matum
struct Slice { data: pointer(byte); length: usize; }        // core.memory：任意字节，不拥有
type Slice(T) = struct { data: pointer(T); length: usize; }; // core：泛型借用切片（TC-0160）
struct Str   { ptr: pointer(byte);  length: usize; }        // 借用的 UTF-8 文本
struct CStr  { ptr: pointer(byte); }                        // 借用的 NUL 结尾串（不保证 UTF-8）
```

- **为什么 struct**：POD、可平凡拷贝、零成本；无需方法；与现有 `Slice` 保持一致。
- **`Slice` 共存约定（TC-0160）**：`core.mtm` 的 `type Slice(T)` 与 `core.memory` 的非泛型 `struct Slice` 共存——无括号 `Slice` 解析为非泛型字节 struct，`Slice(T)`（圆括号类型实参）解析为泛型实例，两者是不同名义类型；`cstr_to_bytes` / `cstr_from_bytes_with_nul` 等既有接口继续使用非泛型 `Slice`（迁移到 `Slice(u8)` 留待后续切片）。同层的 `Option(T)` 为零堆泛型枚举 `Some(T)` / `None`，`None` 构造需类型标注或上下文推断。
- 生命周期：借用视图不得长于其后备存储（当前无生命周期检查，靠约定与文档约束）。

### 5.4 拥有容器（L5，**class**）

```matum
class ByteBuffer {
    data: pointer(byte);
    length: usize;
    capacity: usize;

    function init(): void;                              // 置零
    function deinit(): void;                            // 与 init 对称
    function is_empty(): bool;
    function reserve(needed: usize): bool;              // 扩容（含溢出检查）
    function append_bytes(p: pointer(byte), n: usize): bool;
    function append_slice(s: pointer(Slice)): bool;
    function as_slice(out: pointer(Slice)): void;       // 借用视图经出参返回
    function byte_at(i: usize): int;                    // 越界返回 -1
    function clone(): pointer(ByteBuffer);              // 堆上深拷贝
}
```

- **为什么 class**：
  1. 拥有堆内存、存在 `length ≤ capacity` 等**不变量**，方法是最好的归属；
  2. `init` 提供构造、`deinit` 提供显式析构，命名与语言现有关键字一致；
  3. class 仍是值类型，句柄可栈上（`let b: ByteBuffer; b.init();`），也可 `new ByteBuffer()` 放堆上。
- **为什么视图经 pointer 出参**：编译器虽已支持 struct 按值返回，但每次调用复制整块结构体不划算，故 `as_slice` / `as_str` 写作 `out: pointer(...)`。
- owned 的 UTF-8 字符串已实现为 **`StrBuf`**（API 与 `ByteBuffer` 对称：`append_text` / `append_str` / `as_str` / `clone`，append 前经 `core.memory` 的 `utf8_validate` 校验）；`Vec` 是泛型缺位前的 `usize` 元素数组过渡方案。

### 5.5 错误模型（L4，**struct** + 常量函数）

```matum
// 错误码当前仍以顶层常量函数表达（enum 已支持，后续可迁移为 enum）
function STRING_OK(): int { return 0; }
function STRING_ERR_INVALID_ARGUMENT(): int { return 1; }
function STRING_ERR_OUT_OF_MEMORY(): int { return 2; }
function STRING_ERR_INVALID_UTF8(): int { return 3; }
function STRING_ERR_EMBEDDED_NUL(): int { return 4; }
function STRING_ERR_OUT_OF_BOUNDS(): int { return 5; }
function STRING_ERR_OVERFLOW(): int { return 6; }

struct StringResult { error: int; offset: usize; }
```

- 语言已支持 `enum`（变体按 4 字节有符号整数表示，可用 `to_number` / `to_int` 转数字），但现有错误码函数已稳定并被 `buffer.mtm` 使用，暂不迁移。
- 结果用 `struct` 承载 `error` 与 `offset`（offset 用于 UTF-8 校验定位）。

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
- 在本期（无语言级强制检查）下，已采用 **方案 2 + 约定**：提供 `clone()` 深拷贝，并声明拥有型容器不得按值传递 / 赋值。

### 7.3 失败与 panic 策略

- 分配失败：`alloc` 返回 `null`，上层返回 `false` / 错误码（**不 panic**）。
- 需明确：`reserve` / `append` 在失败时是否保持对象不变——建议保证“**失败不改变原状态**”。

### 7.4 命名冲突

- `String` 已是编译器内置类型（`TOK_STRING_TYPE`，带字符串字面量）。
- 拥有型可增长字符串已采用 **`StrBuf`** 命名，借用视图用 `Str`，避免与内置 `String` 混淆。

## 8. 落地顺序

> 以下顺序已按 §10 全部落地，保留作为实施记录。

1. **L1**：在 `memory.mtm` 补 `alloc` / `realloc` / `dealloc`（+ `usize` 溢出检查助手），并在 codegen 的 MASM extern 列表补 `realloc`。
2. **L3**：把借用视图定为 struct（保留 `Slice`，新增 `Str` / `CStr`）。
3. **L5**：新增 `src/lib/buffer.mtm`，用 class 实现 `ByteBuffer` / `Vec`、`StrBuf`（`init` / `deinit` / `reserve` / `append`）。
4. **L4**：错误码常量 + `*Result` struct。
5. **不建** `Allocator` 类型。
6. 先用文档 + 测试固定**拷贝 / 析构语义**（§7.1–7.2），再铺开类型。
7. 将新增 prelude 文件接入 `src/main.c` 的 `read_stdio_pair` 拼接链，并补测试用例。

## 9. 未决问题

- 是否引入自动析构（`delete` / 作用域退出调用 `deinit`）？
- 拷贝语义已采用 `clone()` + 约定禁止按值拷贝；是否在语言层强制禁用仍是未决项。
- 泛型切片 `Slice(T)` 已落地于 `core`（TC-0160）；是否引入 `Span(T)` 语法糖或生命周期参数仍是未决项。
- 是否需要 `Vec` 之外的容器（如 `Map`）？不属于内存基础，另行设计。
- prelude 是否改为按需 `import`，以减小每个程序的编译体积？

## 10. 实现说明（2026-10-28，2026-10-29 同步更新）

已按 §8 落地（L1/L3/L5/L4，未建 `Allocator`），代码位置：`src/lib/memory.mtm`、`src/lib/alloc_heap.mtm`（L1 堆原语，TC-0133 拆出）、`src/lib/buffer.mtm`、`tests/memory/`。API 与使用约定详见 [../implementation/memory-implementation.md](../implementation/memory-implementation.md)。实现过程中确认了以下编译器现状与设计取舍：

1. **struct 按值传参 / 返回已由编译器支持**（sret 隐藏指针，见 [architecture.md](architecture.md) §7.1.1）。视图仍不以返回值传递，统一改用 pointer 出参，如 `as_slice(out: pointer(Slice)): void`、`as_str(out: pointer(Str)): void`，避免逐次调用复制整块结构体。
2. **pointer-to-struct 形参现已记录 struct 类型名**，可直接字段访问。库内保留 `let o: pointer(Slice) = out;` 的局部拷贝写法，语义不变。
3. **`realloc` 采用 C 两参数签名**：设计原拟 `realloc(p, old_size, new_size)` 包装，但 extern 与用户函数同名重载在 MASM 下会被同样 mangle（`matum_fn_realloc__ovN`）导致链接失败。故直接暴露 `extern function realloc(p: pointer(byte), new_size: usize): pointer(byte);`；`old_size` 本就只服务于已否决的 `Allocator`，放弃无损失。
4. **usize 算术为 64 位无符号**：`usize` 与 `u64` 一样按 64 位无符号执行算术、比较与右移，溢出按 2^64 回绕；`usize_add_overflow` / `usize_mul_overflow` 即按此判定。`reserve` 中的 `needed >= 2147483647` 是 **库层容量策略**（上限 2^31），不是 codegen 限制。
5. **位运算与进制字面量已支持**：`&` / `|` / `^` / `~` 与 `0x` / `0o` / `0b` 字面量、数字分隔符 `_` 均已实现。`utf8_validate` 中的续字节判断仍写作范围比较 `b >= 128 && b < 192`，仅为可读性，等价于 `(b & 0xC0) == 0x80`。
6. **无 `true` / `false` 字面量**：bool 以 `1` / `0` 表达。

§7.1–7.3 语义已按文档结论固定：`init` / `deinit` 显式配对、`clone()` 深拷贝 + 禁止按值拷贝拥有型容器（约定）、`reserve` / `append` 失败不改变原状态。以上均已写入 `buffer.mtm` 头注释并由 `tests/memory/` 用例覆盖（全量回归 96/96 通过）。

---

## 11. core.memory 零堆 UTF-8 原语（TC-0152）

```matum
export unsafe function utf8_validate(p: pointer(byte), n: usize,
                       error_offset: pointer(usize)): Result(usize, StringError)
export function is_valid_scalar(cp: u32): bool
export function utf8_char_len(cp: u32): usize
export unsafe function utf8_encode_rune(cp: u32, out: pointer(byte), cap: usize): Result(usize, StringError)
export unsafe function is_char_boundary(s: Str, idx: usize): bool
export unsafe function utf8_decode_next(s: Str, pos: pointer(usize)): Result(u32, StringError)
export unsafe function utf8_decode_lossy_next(s: Str, pos: pointer(usize)): u32
export unsafe function str_len_chars(s: Str): usize
export unsafe function str_eq(a: Str, b: Str): bool
export unsafe function str_starts_with(s: Str, prefix: Str): bool
export unsafe function str_ends_with(s: Str, suffix: Str): bool
export unsafe function str_find_byte(s: Str, b: byte, from: usize): isize
export unsafe function str_find_str(s: Str, needle: Str, from: usize): isize
export unsafe function str_slice_checked(s: Str, start: usize, end: usize): Result(Str, StringError)
```

严格 UTF-8 校验（移植自 `docs/reference/string_design/sys_string.c`）：拒绝续字节作起始、过长编码、UTF-16 代理区、U+10FFFF 以上。失败时经 `error_offset` 写出出错字节下标（可为 null）。解码/编码/有损替换（`U+FFFD`，按 maximal subpart 消费 1～3 字节）与字节检索均只用标量返回，零堆分配；读 `Str.ptr` 的原语按 ADR-0032 标 `unsafe`。

`str_slice_checked(s, start, end)`（TC-0154 / 计划 T1b）返回借用切片 `s[start..end)`：要求 `start <= end <= s.length`（否则 `OUT_OF_BOUNDS`），且 `start`/`end` 均为 `is_char_boundary`（否则 `INVALID_UTF8`，禁止在多字节字符中间切分）；视图 `length != 0` 而 `ptr == null` 报 `INVALID_ARGUMENT`。成功时 `Ok(Str{ptr: s.ptr + start, length: end - start})`，零堆分配；`Result(Str, StringError)` 的聚合负载由 ADR-0048 / TC-0153 支持。

---

## 12. C 字符串（`CStr` / `CString`）双向兼容（TC-0155 / 计划 T2）

`core.memory`（零堆、`unsafe` 读指针）提供 `CStr` 双向转换原语：

```matum
export unsafe function cstr_from_ptr(p: pointer(immut byte)): CStr
export unsafe function cstr_len(cs: CStr): usize
export unsafe function cstr_to_bytes(cs: CStr): Slice
export unsafe function cstr_from_bytes_with_nul(b: Slice): Result(CStr, StringError)
export unsafe function cstr_to_str(cs: CStr): Result(Str, StringError)
export unsafe function cstr_to_str_lossy(cs: CStr, out: pointer(byte), cap: usize): Result(Str, StringError)
export unsafe function cstr_to_str_unchecked(cs: CStr): Str
export unsafe function str_to_cstr_buf(s: Str, out: pointer(byte), cap: usize): Result(CStr, StringError)
```

- `CStr` 借用 NUL 结尾字节串，**不保证 UTF-8**；`Str` 与 `CStr` 在类型系统里不隐式互转，所有转换经上表 API。
- `cstr_from_bytes_with_nul`：空切片 / `data == null` / 末字节非 `\0` → `INVALID_ARGUMENT`；终止符前出现 `\0` → `EMBEDDED_NUL`。
- `cstr_to_str` 走严格 `utf8_validate`，非法 → `INVALID_UTF8`；`cstr_to_str_unchecked` 仅限已知合法常量热路径（按 ADR-0032 标 `unsafe`）。
- `cstr_to_str_lossy` 按 `utf8_decode_lossy_next` 的 maximal subpart 规则把非法序列替换为 `U+FFFD` 写入调用方缓冲（`out == null` → `INVALID_ARGUMENT`，容量不足 → `OUT_OF_BOUNDS`），全程零堆。
- `str_to_cstr_buf` 检查内嵌 `\0`（`EMBEDDED_NUL`）、`out == null`（`INVALID_ARGUMENT`）、`s.length + 1` 溢出（`OVERFLOW`）与容量不足（`OUT_OF_BOUNDS`，失败不写 `out`），成功拷贝并补 `\0`。
- 拥有型 `CString` 落在预置模块 `src/lib/buffer.mtm`（`module alloc.buffer`，与 `StrBuf` 同层），`data[length]` 恒为 `\0`，提供 `cstring_from_str(s)`（内嵌 `\0` → `EMBEDDED_NUL`，分配失败 → `OUT_OF_MEMORY`）、`cstring_free(cs)` 与零堆借用视图 `cstring_as_cstr(cs)`；实现用 `alloc`/`dealloc` 堆钩子（与 `StrBuf`/`ByteBuffer`/`Vec` 一致），未采用 `Allocator` 显式分配器参数；当时因 BUG-056（C11 非预置模块结构体作泛型类型实参受限）放在预置模块，BUG-056 已由 TC-0156 修复，`CString` 暂保持现状，迁回 `alloc.mtm` 显式分配器版本留待后续评估。
