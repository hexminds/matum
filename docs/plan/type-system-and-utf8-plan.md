---
title: Matum 类型系统演进与 UTF-8 / C 字符串支持计划
doc_id: PLAN-TYPE-UTF8
version: 0.9
status: Draft
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: true
---

# Matum 类型系统演进与 UTF-8 / C 字符串支持计划

本文汇总两部分内容并给出可执行路线：

1. 对 Matum 当前原生数据类型（`src/ast.h`、`docs/06-low-level-design.md` §4）的系统性分析、不足与缺失类型规划；
2. 面向 **Atalanta 内核以 UTF-8 为核心**的目标，设计零堆优先的完整 UTF-8 支持能力与严格的 C 字符串（NUL 结尾）双向兼容方案。

> 本计划属**规划文档**（`Draft`）。任何涉及语言语法、IR 契约、类型布局或 `ADR-0008` / `ADR-0030` 语义变更的切片，开工前仍须按 `AGENTS.md` §6 开 L2/L3 ADR 并获批准（I-07 / I-10）。

---

## 1. 现状基线

### 1.1 原生数据类型现状（`src/ast.h`、`docs/06-low-level-design.md` §4）

| 类别 | 现有类型 | 布局 / 编码现状 |
| --- | --- | --- |
| 整数 | `i8/i16/i32/i64`、`u8/u16/u32/u64`、`usize/isize` | 1/2/4/8B；`usize/isize` 在 x64 为 8B，8086 为 2B |
| 别名 | `int` (`i32`)、`char` (`i8`)、`byte` (`u8`) | 与目标类型完全等价 |
| 布尔 / 浮点 / 空 | `bool` (1B)、`f32` (4B)、`f64` (8B)、`void` | 窄整数与 `bool` 运算中提升至 `i32` |
| 字符串 | `String` (16B `{ptr, len}`) | 非 NUL 结尾胖指针，扩容走 `realloc`（依赖堆） |
| 复合 | `T[N]`、`struct`、`class`、`enum`（tagless 4B / 带负载泛型） | 数组无运行期边界检查；`class` 单继承值类型 + `new` 返回指针 |
| 间接与修饰 | `pointer(T)`、`pointer(immut T)`、`ref(T)`、`mut ref(T)`、`const T`、`function(T...): R` | 位掩码编码在 32 位 `VarType` 中；函数指针无闭包、8B |
| 泛型参数 | `TYPE_PARAM_FLAG`、`TYPE_PARAM_PTR_FLAG` | 单态化展开前内部编码 |

### 1.2 字符串与视图库现状（`src/lib/`）

- `src/lib/core.mtm`：已提供 `enum Result(T, E)`、`AllocError`、`StringError`；
- `src/lib/memory.mtm`：已提供 `Slice`（`{ data: pointer(byte); length: usize; }`）、`Str`（`{ ptr: pointer(byte); length: usize; }`）、`CStr`（`{ ptr: pointer(byte); }`）三类零堆借用视图，且 `core.memory` 无堆依赖；
- `src/lib/buffer.mtm`：已提供严格 `utf8_validate(p, n, error_offset): Result(usize, StringError)`、`ByteBuffer`、`StrBuf`、`Vec`。

---

## 2. 现有原生类型的核心不足

1. **内部类型表示逼近天花板（`src/ast.h`）**：
   - `VarType` 把种类、指针深度、函数签名索引、引用/只读/`const` 全挤在 32 位整型位掩码中；
   - `TYPE_FN_SIG_MASK = 0xFF`：全程序最多 **256 种**函数指针签名，且不可嵌套；
   - `TYPE_POINTER_BASE_MASK = 0xFF`：无法自然组合任意嵌套类型（`pointer(T_k)` 被迫另开 `TYPE_PARAM_PTR_FLAG`）；
   - `TYPE_STRUCT` / `TYPE_ENUM` 依赖旁路 `char *struct_name` 到处传播，容易漏传（如 `TC-0128` 曾出现的 `enum` 参数名丢失问题）。
2. **`String` 强耦合堆分配**：`String` 扩容隐式 `call realloc`，在 `x64-freestanding` 无堆内核中无法直接作为核心文本类型；字面量与零堆视图 `Str` 割裂。
3. **`char` 与 `i8` 混用**：`char` 只是 `i8` 别名，既不是无符号字节，也不是 Unicode 标量值（32 位），易在文本与字节操作间产生符号位与编码混淆。
4. **数组 `T[N]` 与切片割裂**：`core.memory` 的 `Slice` 非泛型（丢失元素类型 `T`），语言层缺乏一等切片类型与可选边界检查。
5. **带负载 `enum` / `match` / `?` 仍限于标量负载**：无法直接对 `struct` / `Str` / `Slice` / 嵌套 `enum` 负载做绑定与 `?` 传播，阻碍 `Result(Str, StringError)`、`Result(Slice(u8), AllocError)` 等惯用 API。
6. **`bool` 与整数边界偏松**：窄类型自动提升为 `i32`，缺乏更严格的布尔/整数边界约束。
7. **受限函数指针与 FFI 局限**：不支持嵌套函数类型、`type` 函数指针别名；C11 `irgen` 仍拒绝 `extern` 函数按值返回 `struct`。

---

## 3. 缺失的关键数据类型清单

| 优先级 | 类型 / 能力 | 说明与典型场景 |
| --- | --- | --- |
| **P0** | 泛型胖指针切片 `Slice(T)` / `[T]` | `{ ptr: pointer(T), len: usize }`，保留元素类型，替代无类型 `pointer(byte) + len` |
| **P0** | 零堆不可变 UTF-8 切片 `str` | 与拥有型 `String`/`StrBuf` 解耦，内核与字面量零堆可用 |
| **P0** | 单元类型 `()` 与元组 `(A, B, ...)` | 支撑 `Result((), Error)` 与多返回值，避免造一次性 `struct` |
| **P0** | `core::Option(T)` | 基于带负载泛型 `enum`，配合 `match`/`?`，逐步替代裸 `null` |
| **P1** | 独立 Unicode 标量字符 `rune` | 4B，合法码点 `U+0000..=U+D7FF`、`U+E000..=U+10FFFF`，与 `i8`/`u8` 彻底分离 |
| **P1** | 永不返回类型 `never` / `!` | 用于 `panic`、`halt`、内核复位，配合 `match` 类型统一与不可达分析 |
| **P1** | 显式布局属性 `#[packed]` / `#[align(N)]` | GDT/IDT/TSS、页表项、ACPI 表、网络协议头刚需 |
| **P1** | 原生非标签 `union` | C ABI 互操作、寄存器位视图与协议解析 |
| **P2** | `i128` / `u128` | UUID、密码学、高精度纳秒时间戳累加 |
| **P2** | `Range(T)` | 支撑未来 `for i in 0..n` 迭代 |
| **P2** | C FFI 宽度别名（`c_int`/`c_long` 等） | 规避 Linux LP64 与 Windows LLP64 的 `long` 宽度分歧 |

---

## 4. Atalanta 内核级 UTF-8 核心模型设计

### 4.1 三层分层原则（对齐 ADR-0030）

| 层级 | 堆依赖 | 类型与职责 |
| --- | --- | --- |
| **`core`（零堆，freestanding 可用）** | **无** | `rune`（Unicode 标量值）、`Str`（已校验合法 UTF-8 的借用切片 `{ptr, len}`）、`CStr`（NUL 结尾借用字节串，**不保证 UTF-8**）、`Slice(T)`、UTF-8 校验/解码/编码/边界判定/有损解码、固定缓冲写入 |
| **`alloc`（显式分配器）** | 仅 `Allocator` | `StrBuf` / `String`（拥有型、可扩容合法 UTF-8 文本）、`CString`（拥有型 NUL 结尾字节串，供持久 `const char*` FFI） |
| **`std`（宿主 OS）** | 宿主运行时 | 路径/环境变量/命令行/终端编码适配（如 Windows UTF-16 ↔ UTF-8 互转，仅限 `std` 层，不进 `core`） |

### 4.2 核心不变量

1. **合法性不变量**：任何经安全 API 构造的 `Str`、`StrBuf`、`String` **必须**是合法 UTF-8；所有从外部字节或 `CStr` 进入的构造路径必须走 `utf8_validate` 返回 `Result`，绕过校验的接口必须标 `unsafe` 并以 `_unchecked` 命名。
2. **非 NUL 终止**：`Str` 与 `StrBuf` 以 byte length 计长，允许内嵌 `'\0'`，**不隐含** NUL 结尾；不得直接强转为 `CStr`。
3. **严格 UTF-8 校验口径（RFC 3629）**：
   - 拒绝 2/3/4 字节**过长编码**（overlong）；
   - 拒绝 UTF-16 代理区码点 `U+D800..=U+DFFF`；
   - 拒绝 `> U+10FFFF`；
   - 拒绝截断的多字节序列与孤立续字节 `0x80..=0xBF`；
   - 错误返回 `StringError::INVALID_UTF8` 并通过 `error_offset` 报告**首个非法字节序列起始下标**。
4. **零堆内核友好**：`core` 层所有 UTF-8 原语禁止调用 `malloc`/`realloc`/`free`，仅接受调用方提供的指针/切片/栈缓冲。

### 4.3 `core` 层 UTF-8 原语清单（目标 API）

| API（目标） | 作用 |
| --- | --- |
| `is_valid_scalar(cp: u32): bool` | 判定码点是否为合法 Unicode 标量值（排除代理项与超界） |
| `utf8_validate(p, n, error_offset): Result(usize, StringError)` | 严格校验（**已实现**于 `buffer.mtm`，后续下沉至 `core` 实现零堆复用） |
| `is_char_boundary(s: Str, idx: usize): bool` | `idx == 0 \|\| idx == s.length \|\| (s[idx] & 0xC0) != 0x80`（合法 `Str` 上 O(1)） |
| `utf8_decode_next(bytes: Slice(u8), pos: pointer(usize)): Result(rune, StringError)` | 从 `pos` 解码一个标量值并推进 `pos` |
| `utf8_decode_lossy_next(bytes: Slice(u8), pos: pointer(usize)): rune` | 遇到非法序列返回 `U+FFFD`（替换字符）并按 maximal subpart 推进，用于内核日志/控制台安全输出 |
| `utf8_char_len(cp: rune): usize` | 返回编码所需字节数（1～4；非法返回 0） |
| `utf8_encode_rune(cp: rune, out: pointer(u8), cap: usize): Result(usize, StringError)` | 无堆编码单个标量值到调用方缓冲 |
| `str_slice_checked(s: Str, start: usize, end: usize): Result(Str, StringError)` | 检查 `start <= end <= s.length` 且两端均为 `is_char_boundary`，禁止在多字节字符中间切分 |
| `str_len_chars(s: Str): usize` | 统计 Unicode 标量值个数（O(n)，与字节长度 `s.length` 明确区分） |
| `str_starts_with / ends_with / eq / find_byte / find_str` | 基础只读检索与比较（按字节序确定，无 locale 依赖） |

### 4.4 C 字符串（`CStr` / `CString`）双向兼容契约

| 方向 | API（目标） | 行为与安全性 |
| --- | --- | --- |
| 裸 `const char*` → `CStr` | `unsafe cstr_from_ptr(p: pointer(immut byte)): CStr` | 调用方保证 `p` 非空、可读且以 `\0` 结尾 |
| 字节切片 → `CStr` | `cstr_from_bytes_with_nul(b: Slice(u8)): Result(CStr, StringError)` | 校验非空、末字节为 `\0` 且中间无内嵌 `\0` |
| `CStr` 长度 | `unsafe cstr_len(cs: CStr): usize` | 不含末尾 `\0` 的字节数 |
| `CStr` → `Slice(u8)` | `unsafe cstr_to_bytes(cs: CStr): Slice(u8)` | 不含 `\0` 的字节视图 |
| `CStr` → `Str`（严格） | `unsafe cstr_to_str(cs: CStr): Result(Str, StringError)` | 执行严格 `utf8_validate`；非法返回 `Err(INVALID_UTF8)` |
| `CStr` → `Str`（有损） | `unsafe cstr_to_str_lossy(...)` | 非法字节替换 `U+FFFD` 写入调用方缓冲/`StrBuf` |
| `CStr` → `Str`（无校验） | `unsafe cstr_to_str_unchecked(cs: CStr): Str` | 仅限已知合法 ASCII/UTF-8 常量的内核热路径 |
| `Str` → `CStr`（零堆） | `str_to_cstr_buf(s: Str, out: pointer(byte), cap: usize): Result(CStr, StringError)` | 检查 `s` 无内嵌 `\0` 且 `s.length + 1 <= cap`，拷贝并补 `\0` |
| `Str` → `CString`（堆） | `cstring_from_str(alloc, s: Str): Result(CString, ...)` | `alloc` 层显式分配器构造拥有型 NUL 结尾串 |

> 注（TC-0160）：T2 已落地的 `cstr_to_bytes` / `cstr_from_bytes_with_nul` 仍使用 `core.memory` 非泛型字节 `Slice`（`data: pointer(byte)`）；`core` 新增的泛型 `Slice(T)` 与之共存，无括号 `Slice` 与 `Slice(u8)` 是不同名义类型。上表 `Slice(u8)` 标注代表目标视图类型，既有签名迁移到 `Slice(u8)` 不在 TC-0160 内，留待后续切片统一。

**设计底线**：
- 绝不在类型系统里隐式把 `Str` 当成 `CStr` 或把 `CStr` 当成 `Str`；
- Atalanta 内核内部接口（VFS 路径、进程名、命令行、日志、Shell）统一用 **`Str` / `StrBuf`**；只在 C/汇编/UEFI 边界显式经 `CStr` 转换。

---

## 5. 分阶段演进路线（T0 → T4）

| 阶段 | 核心交付 | 变更级别 | 验收关键点 |
| --- | --- | --- | --- |
| **T0：内核直用前置** | ① 放开带负载 `enum`/`match`/`?` 对聚合负载（`struct`/`Str`/`Slice`/嵌套 `enum`）的绑定与传播；② `core` 补 `Option(T)` 与泛型 `Slice(T)`；③ `#[packed]` / `#[align(N)]`；④ 推进 `ADR-0047`（`extern let`） | L2（需 ADR） | 内核可直接表达 `Result(Str, StringError)`、`Result(Slice(u8), AllocError)` 与硬件描述符表 |
| **T1：`core` 零堆 UTF-8 原语集** | 将 `utf8_validate` 逻辑下沉至 `core`（消除对 `alloc.buffer` 的依赖）；补齐 `is_char_boundary`、`utf8_decode_next`、`utf8_decode_lossy_next`、`utf8_encode_rune`、`str_slice_checked`、`str_len_chars` 及检索/比较 | L1/L2 | 在 `--target=x64-freestanding` 下无 `malloc`/`realloc`/`free` 引用；覆盖过长编码、代理项、超 `U+10FFFF`、截断、中文/Emoji 4 字节序列测试 |
| **T2：C 字符串双向兼容** | 补齐 `CStr` 安全/unsafe 双向转换 API（`from_bytes_with_nul`、`to_str`、`to_str_lossy`、`str_to_cstr_buf`）；`alloc` 层补 `CString`；在 Atalanta 静态程序与 C 调用方互操作中实测 | L1/L2 | 覆盖空串、内嵌 `\0` 拒绝、缓冲不足拒绝、非法 UTF-8 拒绝与 `U+FFFD` 有损回退 |
| **T3：类型系统内部重构** | 将 `src/ast.h` 32 位位掩码 `VarType` 重构为 **interned `TypeId` + `TypeDesc` 类型表**（消除 256 签名上限与 `struct_name` 旁路）；拆分零堆只读切片 `str` 与拥有型 `String`；引入独立 `rune`（与 `i8`/`u8` 分离） | L3（需 ADR） | 双前端回归全绿；函数指针签名 > 256 不再受限；字符串字面量在 freestanding 可直接作为 `str` 使用 |
| **T4：语言完整度收尾** | 单元 `()`、元组 `(A, B)`、`never` `!`、原生非标签 `union`、`i128`/`u128`、`Range(T)`；收敛 `bool`/整数隐式转换；可选 Debug 切片边界检查 | L2/L3 | 独立 ADR + 正/边/负三类用例齐全 |

---

## 6. 风险与约束

- **与 `ADR-0008`（`String` 现状）兼容**：在 T3 完成前不破坏现有 `String` 行为，现有 500+ 测试保持 100% 通过。
- **双前端一致性（I-05）**：新增语言层语法（聚合 `enum` 负载、`#[packed]`/`#[align(N)]`、`TypeId`、`str`/`rune`）必须明确 C11 与 L2 的对齐节点；`core` 纯 Matum 库代码天然双前端共享，优先放在 `src/lib/`。
- **无堆红线（ADR-0030）**：`core` 层 UTF-8 与 `CStr` 原语严禁引入 `malloc`/`realloc`/`free`，由 `tests/freestanding/` 产物级断言守卫。
- **安全边界（ADR-0032）**：所有 `unsafe` 指针转换与 `_unchecked` 入口必须严格标记 `unsafe`。

---

## 7. 关联

- 架构与规范：`docs/01-charter.md`（I-02 / I-05 / I-07 / I-08）、`docs/06-low-level-design.md` §4 / §12
- 关联 ADR：`ADR-0008`（`String` 胖指针）、`ADR-0030`（三层标准库）、`ADR-0032`（`unsafe` 边界）、`ADR-0033`（引用与 `immut`）、`ADR-0036～0039`（`Result` / `match` / `?`）、`ADR-0044`（Atalanta 静态程序）、`ADR-0047`（`extern let`，Accepted，TC-0162 已交付）、`ADR-0048`（聚合负载扩展）、`ADR-0049`（`packed`/`align(N)` 与默认布局，TC-0161）
- 姊妹计划：`docs/plan/os-kernel-plan.md`、`docs/plan/os-language-plan.md`、`docs/plan/semver-lock-improvement-plan.md`

---

## 8. 执行状态

| 切片 | 状态 | 说明 |
| --- | --- | --- |
| T1a | Done（TC-0152，2026-12-25） | `utf8_validate` 下沉 `core.memory`；落地 `is_valid_scalar`、`utf8_char_len`、`utf8_encode_rune`、`is_char_boundary`、`utf8_decode_next`、`utf8_decode_lossy_next`、`str_len_chars`、`str_starts_with` / `str_ends_with` / `str_eq` / `str_find_byte` / `str_find_str`（均零堆，读 `Str.ptr` 的标 `unsafe`）；`tests/memory/test_utf8_primitives.mtm`、`test_utf8_views.mtm` 与 `tests/freestanding` 的 `core_utf8_no_heap` 守卫 |
| T1b | Done（TC-0154，2026-12-25） | `str_slice_checked(s, start, end): Result(Str, StringError)` 落地 `src/lib/memory.mtm`（零堆；`start > end` / `end > length` → `OUT_OF_BOUNDS`，非字符边界 → `INVALID_UTF8`，null 视图非零长 → `INVALID_ARGUMENT`；成功返回借用切片 `Str{ptr: s.ptr + start, length: end - start}`）；`tests/memory/test_str_slice_checked.mtm` 覆盖 ASCII/3 字节中文/4 字节 Emoji、空切片/整串、中点切分两向拒绝、越界与 null/空视图、`?` 传播 Ok/Err；`tests/freestanding` 的 `core_utf8_no_heap` 守卫同步调用并断言无堆引用；C11 与 L2 `memory` 10/10、`freestanding` 28/28 |
| T0 | ① Done（TC-0153，2026-12-25）；② Done（TC-0160，2026-12-25）；③ Done（TC-0161，2026-12-25）；④ Done（TC-0162，2026-12-25） | ① 聚合负载（`struct`/`Str`/`Slice`/嵌套 `enum`）构造复制、`match` 绑定/聚合臂结果与 `?` 传播：ADR-0048 于 2026-12-25 批准，TC-0153 已落地（C11 与 L2 双前端）；② `core` 零堆 `Option(T)`（`Some(T)`/`None`）与泛型 `Slice(T)`（`data: pointer(T)`、`length: usize`）已由 TC-0160 落地：`Slice(T)` 与 `core.memory` 非泛型字节 `Slice` 共存（无括号 `Slice` 为非泛型 struct、`Slice(T)` 为泛型实例），`Option(Slice(i32))` 与 `Result(Slice(u8), AllocError)`（含 `?`）双前端可用，C11 同步修复跨模块参数化 `type` 别名模板悬空与本地同名枚举后缀遮蔽缺陷，L2 补嵌套泛型类型实参实例化；泛型函数签名内裸 `T` 作类型实参、`?` 作用于 `Option`、`Option(T)::` 路径构造仍为 v1 边界；③ 已由 TC-0161 落地 `#[packed]`（`#[layout(packed)]` 等价别名）、`#[align(N)]`（N ∈ {1,2,4,8,16}，`total_align` 取 max 且 `size_of` 补齐、字段偏移不变）、裸 struct 默认字段对齐 C11/L2 统一（min size 8）与 x86-64 局部/全局/struct 数组元素地址对齐承诺（ADR-0049，同时修复 `address(struct_arr[i])` 步长），N>16 高对齐不在 v1；④ 已由 TC-0162 落地 ADR-0047 `extern let` S1+S4 双前端同卡实现（FR-35：仅顶层无初值、原名按需 `EXTERN`、幂等/冲突诊断、`unsafe` 边界、8086-rom 显式拒绝；C11 与 L2 双前端 `tests/extern_let/` 覆盖，固定点一致；S2 只读/纯地址符号、S3 `weak`/TLS/PIC 与 UEFI 留后续切片） |
| T2 | Done（TC-0155，2026-12-25） | `core.memory` 零堆 `CStr` 双向转换（`cstr_from_ptr` / `cstr_len` / `cstr_to_bytes` / `cstr_from_bytes_with_nul` / `cstr_to_str` / `cstr_to_str_lossy` / `cstr_to_str_unchecked` / `str_to_cstr_buf`）；`alloc.buffer` 拥有型 `CString`（`cstring_from_str` / `cstring_free` / `cstring_as_cstr`，落在预置 `src/lib/buffer.mtm`）；`tests/memory/test_cstr.mtm`、`test_cstring.mtm` 覆盖空串/内嵌 `\0`/缓冲不足/非法 UTF-8/`U+FFFD` 有损回退与 `?` 传播；`tests/freestanding` 的 `core_utf8_no_heap` 守卫扩展 CStr 零堆；C11 与 L2 `memory` 12/12。偏离：`CString` 未使用显式 `Allocator` 参数，与 `StrBuf` 一致走堆钩子（当时受 BUG-056 限制，BUG-056 已由 TC-0156 修复，`CString` 暂保持现状）；Atalanta 静态程序跨仓互操作未在本仓实测 |
