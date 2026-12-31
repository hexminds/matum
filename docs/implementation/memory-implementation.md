---
title: Matum 内存管理实现说明
doc_id: IMPL-MEMORY
version: 0.9
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# Matum 内存管理实现说明

> 本文是 [memory.md](../design/memory.md)（设计文档）的配套实现说明，记录内存管理内核的实际落地点、对外 API 与使用约定。
> 实现日期：2026-10-28（2026-10-29 同步更新）。全量回归：96/96 通过。

## 1. 总览

按设计文档 §8 落地了 L1 / L3 / L4 / L5 四层；未引入 `Allocator` 类型（语言无函数指针 / 多态，见设计文档 §5.6）。

| 层 | 内容 | 位置 |
|---|---|---|
| L1 | 分配原语 `alloc` / `dealloc` / `extern realloc`（alloc 层） | `src/lib/alloc_heap.mtm` |
| — | usize 溢出助手（core 层，无堆） | `src/lib/memory.mtm` |
| L2 | 字节操作 `memory_copy` / `memory_move` / `memory_set` / `memory_compare` | `src/lib/memory.mtm` |
| L3 | 借用视图 `Slice` / `Str` / `CStr`（struct） | `src/lib/memory.mtm` |
| L4 | 错误模型 `StringError` 与 `Result(T,E)`（core）+ core 零堆 UTF-8 原语（TC-0152） | `src/lib/core.mtm`、`src/lib/memory.mtm` |
| core 泛型类型 | 零堆 `Option(T)`（`Some(T)`/`None`）与参数化别名 `Slice(T)`（TC-0160） | `src/lib/core.mtm` |
| L5 | 拥有型容器 `ByteBuffer` / `StrBuf` / `Vec`（class）；`utf8_validate` 已于 TC-0152 下沉 `core.memory` | `src/lib/buffer.mtm` |

配套改动：

- `src/lib/bytebuffer.mtm`：`Slice` 迁入 memory.mtm，删除旧 `struct ByteBuffer`（被 class 取代），保留 4 个自由函数。
- `src/codegen.c`：MASM extern 列表补充 `realloc`。
- `src/main.c`：`read_stdio_pair` 定位并按文件独立加载 7 个预置文件（stdio → ByteBuffer → memory → alloc_heap → buffer → fileio_intrinsics → 平台 stdio，TC-0132 切片 1 起不再源码级拼接，TC-0133 加入 `alloc_heap.mtm`）。`fileio_intrinsics.mtm` 使 `__file_*` intrinsic 对所有程序可见（自举编译器 `matumc.mtm` 直接调用它们）。

上述文件全部经 prelude 机制自动加载进每个 Matum 程序，无需显式 import。

## 2. L1：分配原语与溢出助手

堆原语位于 `src/lib/alloc_heap.mtm`（`module alloc.heap;`），由 `src/lib/buffer.mtm` 显式 `import "alloc_heap";` 依赖；`core.memory` 不含 `malloc`/`realloc`/`free`/`alloc`/`dealloc`（FR-33 / ADR-0030，TC-0133）。堆钩子 extern 按 ADR-0027 保持未修饰裸名。

```matum
function alloc(size: usize): pointer(byte)          // malloc 包装，失败返回 null
function dealloc(p: pointer(byte)): void            // free 包装，null 安全
extern  function realloc(p: pointer(byte), new_size: usize): pointer(byte)
```

- `realloc` 直接暴露 C 两参数签名：`realloc(null, n)` 等价于 `alloc(n)`。
- 溢出助手（usize 为 64 位无符号算术，按 2^64 回绕判定溢出）：

```matum
function usize_add_overflow(a: usize, b: usize): bool   // a+b 回绕 2^64 为真
function usize_mul_overflow(a: usize, b: usize): bool   // a*b 回绕 2^64 为真
```

## 3. L3：借用视图

```matum
struct Slice { data: pointer(byte); length: usize; }   // 任意字节，不拥有
struct Str   { ptr: pointer(byte);  length: usize; }   // 借用的 UTF-8 文本
struct CStr  { ptr: pointer(byte); }                   // 借用的 NUL 结尾串
```

- `core` 另提供泛型别名 `type Slice(T) = struct { data: pointer(T); length: usize; };`（字段同为 `data`/`length`）：无括号 `Slice` 取上表非泛型字节 struct，`Slice(T)` 取泛型实例（如 `Slice(i32)`、`Slice(u8)`），二者为不同名义类型（C11 参数化别名无括号时回退查同名 struct；L2 泛型实例 token 走 `__T<hash>` 命名互不冲突）。L2 支持嵌套泛型实例作类型实参（如 `Option(Slice(i32))`），用法与双前端测试见 `tests/memory/test_core_slice.mtm` / `test_core_option.mtm`。
- 视图不拥有内存，**不得长于其后备存储**（无语言级生命周期检查，靠约定）。
- 编译器现已支持 **struct 按值传参 / 返回**，但视图仍统一经 pointer 出参传递（避免每次调用复制整块结构体），见 §5 的 `as_slice` / `as_str`。

## 4. L4：错误模型

语言已支持 enum，但内存内核的错误码仍沿用返回常量的函数（已被 `buffer.mtm` 稳定使用），后续可迁移为 enum：

```matum
STRING_OK()                  // 0
STRING_ERR_INVALID_ARGUMENT()// 1
STRING_ERR_OUT_OF_MEMORY()   // 2
STRING_ERR_INVALID_UTF8()    // 3
STRING_ERR_EMBEDDED_NUL()    // 4
STRING_ERR_OUT_OF_BOUNDS()   // 5
STRING_ERR_OVERFLOW()        // 6

struct StringResult { error: int; offset: usize; }   // offset 用于 UTF-8 错误定位
```

## 5. L5：拥有型容器

均在 `src/lib/buffer.mtm`，三字段布局 `data / length / capacity`，初始容量 8（Vec 为 4 个元素），倍增扩容。

### ByteBuffer —— 拥有型字节缓冲

```matum
let b: ByteBuffer;
b.init();                                   // 与 deinit 显式配对
b.append_bytes(p, n): bool                  // 追加原始字节
b.append_slice(s: pointer(Slice)): bool
b.reserve(needed): bool                     // 保证容量；库层上限 2^31
b.as_slice(out: pointer(Slice))             // 导出借用视图
b.byte_at(i: usize): int                    // 越界返回 -1
b.is_empty(): bool
let c: pointer(ByteBuffer) = b.clone();     // 堆上深拷贝
b.deinit();
```

### StrBuf —— 拥有型 UTF-8 文本

API 与 ByteBuffer 对称（`append_text` / `append_str` / `as_str` / `clone`），区别在于 **append 前先经 `utf8_validate` 校验**，非法 UTF-8 直接拒绝，保证内容恒为合法 UTF-8。

### Vec —— usize 元素数组（泛型缺位的过渡方案）

```matum
v.push(x): bool / v.get(i): usize / v.set(i, x): bool / v.reserve(n): bool
```

元素按 8 字节存储，库层容量上限 2^31 / 8 = 268435456。`get` 越界返回 0，`set` 越界返回 0（false）。

### core.memory 零堆 UTF-8 原语（TC-0152 / TC-0154）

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

严格 UTF-8 校验（移植自 `docs/reference/string_design/sys_string.c`）：拒绝续字节作起始、过长编码、UTF-16 代理区、U+10FFFF 以上。失败时经 `error_offset` 写出出错字节下标（可为 null）。`utf8_decode_next` 出错不推进 `*pos`；`utf8_decode_lossy_next` 遇非法/截断按 maximal subpart 消费 1～3 字节并返回 `U+FFFD`；`utf8_encode_rune` 非法输入 `INVALID_ARGUMENT`、容量不足 `OUT_OF_BOUNDS`。全部零堆，读 `Str.ptr` 的函数标 `unsafe`（ADR-0032）。

`str_slice_checked(s, start, end)`（TC-0154 / 计划 T1b）：`start > end` 或 `end > s.length` → `OUT_OF_BOUNDS`；任一界不是字符边界 → `INVALID_UTF8`；`length != 0 && ptr == null` → `INVALID_ARGUMENT`；成功 `Ok(Str{ptr: s.ptr + start, length: end - start})`，零堆，返回视图借用原存储。

### C 字符串（CStr / CString，TC-0155 / 计划 T2）

`core.memory` 零堆 `CStr` 双向转换原语：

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

- `cstr_from_ptr` / `cstr_len` / `cstr_to_bytes` / `cstr_to_str_unchecked`：`pointer(immut byte)` 包装、NUL 扫描（不含终止符）、字节 `Slice` 视图、无校验 `Str` 视图；`ptr == null` 时 `cstr_len`/`cstr_to_bytes` 返回 0/空，`cstr_to_str` 返回 `INVALID_ARGUMENT`。
- `cstr_from_bytes_with_nul`：空切片或 `data == null` 或末字节非 `\0` → `INVALID_ARGUMENT`；终止符前出现 `\0` → `EMBEDDED_NUL`。
- `cstr_to_str`：经 `utf8_validate(ptr, len, null)`，非法 → `INVALID_UTF8`。
- `cstr_to_str_lossy`：逐 `utf8_decode_lossy_next` → `utf8_encode_rune` 写入调用方缓冲；`cs.ptr == null` 或 `out == null` → `INVALID_ARGUMENT`，容量不足 → `OUT_OF_BOUNDS`。
- `str_to_cstr_buf`：内嵌 `\0` → `EMBEDDED_NUL`；`out == null` 或视图非法 → `INVALID_ARGUMENT`；`s.length + 1` 溢出 → `OVERFLOW`；`cap < s.length + 1` → `OUT_OF_BOUNDS`（不写 `out`）；成功拷贝并补 `\0`。
- `CString`（`export struct CString { data: pointer(byte); length: usize; }`）位于 `src/lib/buffer.mtm`（预置 `alloc.buffer`）：`cstring_from_str(s: Str): Result(CString, StringError)`（内嵌 `\0` → `EMBEDDED_NUL`，`alloc` 失败 → `OUT_OF_MEMORY`，末尾补 `\0`）、`cstring_free(cs)`（`dealloc`）、`cstring_as_cstr(cs): CStr`（零堆借用视图）。与 `StrBuf`/`ByteBuffer`/`Vec` 一致使用堆钩子；当时因 BUG-056（C11 解析期只接受已注册结构体作泛型类型实参）放在预置模块而非 `alloc.mtm`，未提供显式 `Allocator` 参数版本；BUG-056 已由 TC-0156 通过跨模块预注册导入结构体修复，`CString` 暂保持现状。

## 6. 所有权与使用约定（务必遵守）

1. **显式析构**：语言无析构函数，`delete` 仅 free。每个容器必须 `init` / `deinit` 显式配对。
2. **禁止按值拷贝**：值拷贝会共享堆块导致双重释放。需要副本时用 `clone()`（堆上深拷贝，调用方负责 `deinit` + `delete`）。
3. **失败原子性**：`reserve` / `append_*` / `push` 失败时返回 0（false），对象状态不变。
4. 分配失败不 panic：`alloc` 返回 null，逐层向上以 false / 错误码传播。

## 7. 编译器现状与 API 形态

| 现状 | 影响 |
|---|---|
| struct 按值传参 / 返回已支持（sret 隐藏指针） | 视图仍走 `pointer(Slice)` / `pointer(Str)` 出参，避免逐调用复制整块结构体 |
| 形参已记录 struct 类型名（含 pointer-to-struct） | 可直接 `out.field` 访问；库内保留局部拷贝写法，语义不变 |
| extern 与用户函数同名重载被同样 mangle → 链接失败 | 放弃三参数 `realloc` 包装，直接暴露 C 两参数签名 |
| 库层保留 2^31 容量上限（安全策略，非 codegen 限制） | `reserve` 检查 `needed >= 2147483647` |
| 位运算与 `0x` / `0o` / `0b` 字面量已支持 | 库内仍用范围比较书写续字节判断，`0x` 仅出现在注释中 |
| 无 `true` / `false` 字面量 | bool 以 1 / 0 表达 |

## 8. 测试

`tests/memory/` 用例（order 11，类别名"内存管理内核"）：

| 用例 | 覆盖点 |
|---|---|
| `test_alloc.mtm` | alloc / dealloc / realloc / 溢出助手 |
| `test_bytebuffer.mtm` | 0→8→16 倍增扩容、clone 深拷贝独立性、`reserve(2147483647)` 失败原子性 |
| `test_strbuf.mtm` | 合法 UTF-8（ASCII、3 字节"你"、4 字节 U+10000）接受；非法（0x80 起始、截断 0xC3、过长 E0 80 80、代理区 ED A0 80）拒绝 + 错误偏移 |
| `test_vec.mtm` | 4→8→16 扩容、push/get/set、越界语义 |
| `test_views.mtm` | memory_move 左/右重叠拷贝、CStr NUL 结尾串、`Result(usize, StringError)` 承载 utf8_validate 错误码与偏移 |
| `test_utf8_primitives.mtm` | 标量合法性、字符长度、1～4 字节编码与错误路径、严格解码/有损解码（过长编码、代理项、超 U+10FFFF、截断、孤立续字节、maximal subpart） |
| `test_utf8_views.mtm` | 字符边界、字符计数、前缀/后缀/相等、字节与子串检索（空 needle、越界、负例） |
| `test_str_slice_checked.mtm` | `str_slice_checked` 范围与字符边界检查：ASCII/中文 3 字节/Emoji 4 字节切片、空切片与整串、中点切分两向拒绝、`start > end` 与越界、null 视图/空视图、`?` 传播 Ok/Err 两路 |
| `test_cstr.mtm` | `CStr` 双向转换：`from_ptr`/`len`/`to_bytes`/`to_str`/`to_str_unchecked`、`from_bytes_with_nul` 空切片/无终止符/内嵌 `\0`、`to_str_lossy` 合法 ASCII/UTF-8、截断 3 字节、过长编码与代理区回退 `U+FFFD`、容量不足、null 视图/out、`str_to_cstr_buf` 正常/空串/内嵌 `\0`/容量不足失败不写/越界、`?` 传播 Ok/Err |
| `test_cstring.mtm` | alloc 层 `CString`：ASCII 与 3 字节 UTF-8 构造（含末尾 `\0`）、空串、`cstring_as_cstr` 借用视图与 `cstr_to_str` 衔接、内嵌 `\0` 与 null 视图拒绝 |

`tests/freestanding/` 的 `core_utf8_no_heap` 以 `--target=x64-freestanding` 编译调用 core.memory UTF-8、`str_slice_checked` 与 `CStr` 原语（`cstr_from_ptr`/`cstr_len`/`cstr_to_bytes`/`cstr_from_bytes_with_nul`/`cstr_to_str`/`cstr_to_str_lossy`/`cstr_to_str_unchecked`/`str_to_cstr_buf`）的根单元，断言产物汇编含对应 `core_memory__*` 符号且无 `malloc` / `realloc` / `free` 引用。

运行方式：

```powershell
.\test.ps1 -Category memory -NoReport   # 单跑本类别
.\test.ps1 -NoReport                    # 全量回归（数字以 verify.ps1 实跑为准）
```

## 9. 后续方向（未决）

见设计文档 §9：自动析构、拷贝语义最终选型、泛型视图 / 容器、prelude 按需 import。
