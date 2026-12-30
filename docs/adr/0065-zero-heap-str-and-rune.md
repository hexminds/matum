---
title: 零堆不可变 str 切片与独立 Unicode 标量 rune（NP-10 / T3b）
adr_id: ADR-0065
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# ADR-0065 零堆不可变 `str` 切片与独立 Unicode 标量 `rune`（NP-10 / T3b）

## 状态

`Accepted`（2026-12-30 用户批准，L3；按 S1 → S2 切片实施）

本 ADR 对应 [docs/plan/next-phase-plan.md](../plan/next-phase-plan.md) P3 **`NP-10`** 与 [docs/plan/type-system-and-utf8-plan.md](../plan/type-system-and-utf8-plan.md) §4–§5 **阶段 T3b**，承接已落地的 `NP-09`（[ADR-0057](./0057-typeid-type-table.md) `TypeId`/`TypeTable`）、`M3c`（[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md) 内置非逃逸视图 `Str`/`Slice(T)`）与 `T1`/`T2`（`core.memory` 零堆 UTF-8 与 `CStr` 原语）。

**范围边界**：本 ADR **覆盖**原生内置类型 `str` 与 `rune` 的类型语义、布局、字面量行为、`freestanding` 零堆保证、隐式转换禁令与双前端实施切片（S1 → S2）；**不覆盖**删除存量 `String` 或 `char`（保留 `ADR-0008` 过渡兼容）、`()` / 元组 / `!` / `union` / `Range`（归 `NP-14`）。

## 背景

以下均为已核实事实：

1. **内部类型池槽位已预留**：`src/types.h`（`ADR-0057` / `TC-0236`）已在 `TypeId` 中固定原始类型 `0..21` 并显式预留槽位 `22..63`（注释明示 `e.g. str, rune, unit, never`）。
2. **存量 `String` 与堆分配强耦合**：`ADR-0008` 定义的 `String` 为 `{ptr, len}` 胖指针，扩容/拼接路径依赖 `realloc`（`alloc` 层），在 `--target=x64-freestanding` 无堆内核中无法直接作为一等文本类型。
3. **`char` 与 `i8` 混用**：当前语言里 `char` 仅是 `i8` 别名，既非无符号字节（`u8`），也非 32 位 Unicode 标量值（`U+0000..=U+D7FF`、`U+E000..=U+10FFFF`），容易混淆字节偏移、符号位与文本字符。
4. **字面量与零堆视图割裂**：`M3c`（`TC-0267`）已将库层 `Str` 设为内置非逃逸借用视图，但字符串字面量 `"hello"` 在语言层仍默认产出 `String` 类型，未与零堆不可变视图 `str` 统一。
5. **零堆 UTF-8 库原语已就绪**：`core.memory` 已提供 `utf8_validate`、`str_slice_checked` 等零堆原语（`TC-0152`/`0154`/`0155`），缺语言层原生类型 `str` 与 `rune` 将契约固化到类型系统。

## 约束

- **I-01**：管线单向，词法/解析/类型检查只在前端完成。
- **I-02**：`src/ir/` 不引入平台方言；`str` 与 `rune` 复用既有胖指针与 32 位整数 IR 表示。
- **I-03**：类型检查、不可变性、隐式转换禁令与 B1/XOR/R1 非逃逸校验在前端一次性完成。
- **I-05**：C11（`src/`）与 L2 自举前端（`compiler/src/`）双前端同步实现，L2 固定点一致。
- **I-06**：须覆盖正例、边界与 `compile_error` 负例，所有负例断言具体诊断文案片段。
- **I-07**：本 ADR 处于 `Proposed` 期间，文档不得将 `str`/`rune` 写成既有能力。
- **I-10**：涉及新增原生类型与字符串字面量语义（L3），必须先经用户批准为 `Accepted` 后再开卡实施。
- **零堆红线（ADR-0030）**：在 `--target=x64-freestanding` 下使用 `str`、`rune` 与 `str` 字符串字面量严禁引入 `malloc`/`realloc`/`free` 符号引用。
- **过渡兼容（ADR-0008）**：不破坏存量 `String` / `char` 语义与既有测试。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：新增原生 `str`（`TYPE_STR = 22`）与 `rune`（`TYPE_RUNE = 23`）双轨过渡，托管模式保留 `String` 默认行为，显式 `str` 与 `freestanding` 字面量走零堆 `.rdata` | 零破坏兼容既有 1000+ 测试；`freestanding` 内核立得零堆一等文本类型；与 `ADR-0057` 预留槽位和 `ADR-0060` M3c 视图保护无缝衔接 | 过渡期内存在 `str` 与 `String` 两个文本类型，需清晰诊断阻止隐式混用 | **采纳** |
| **B**：直接把所有 `"..."` 字面量的默认类型从 `String` 改成 `str` | 概念最干净，一步到位 | 立即破坏大量存量 `let s = "abc";` 依赖 `String` 的代码与测试，违背渐进演进与最小改动原则 | 否决（留待全仓迁移成熟后复审 `ADR-0008`） |
| **C**：仅靠 `core.memory` 的库 `struct Str` 与 `type rune = u32` 别名 | 零编译器改动 | `type rune = u32` 无法阻止与 `i32`/`u32` 隐式混算，也无法保证字面量在 `freestanding` 零堆落地或拦截非法代理码点 | 否决 |
| **D**：给 `str` 提供按字符下标 `s[i]: rune` 语法 | 初学者直觉看似方便 | UTF-8 为变长编码，`s[i]` 实为 O(n) 扫描，违背系统语言「零隐藏代价」与性能第一原则 | 否决 |

## 决策

采纳方案 **A**，按 **S1 → S2** 两个独立切片双前端同步落地：

### 决策 1：原生类型布局与语义

1. **`str`（`TypeId` 预留槽位 `TYPE_STR = 22`）**：
   - **语义**：零堆、不可变、保证合法 UTF-8 的借用文本切片，**非 NUL 终止**（允许内嵌 `\0`）。
   - **布局**：16 字节、8 字节对齐，`{ ptr: pointer(immut u8), len: usize }`（与 `String` / `RawStr` 胖指针二进制布局一致，但类型名义独立）。
   - **借用与逃逸约束**：继承 `ADR-0060` M3c 内置非逃逸视图规则（**B1 禁止存入自定义结构体/全局变量、XOR 只读独占、R1 返回借用隐式绑定输入引用/视图参数**）；跨 `struct` 持久化须显式走 `RawStr` + `unsafe`。
   - **不可变性**：禁止通过 `str` 写入底层字节或重赋值字段；禁止直接下标 `s[i]`（须显式调用字节/UTF-8 解码辅助函数）。
2. **`rune`（`TypeId` 预留槽位 `TYPE_RUNE = 23`）**：
   - **语义**：单个 **Unicode 标量值**（`U+0000..=U+D7FF`、`U+E000..=U+10FFFF`），严禁代理区 `U+D800..=U+DFFF` 与 `> U+10FFFF`。
   - **布局**：4 字节、4 字节对齐，底层无符号 32 位表示（与 `u32` 等宽，但类型名义独立）。
   - **强隔离**：与 `char`（`i8`）、`i8`、`u8`、`i32`、`u32` **禁止隐式互转与直接算术混用**；允许 `==` / `!=` / `<` / `<=` / `>` / `>=` 比较与 `match` 匹配。

### 决策 2：字符串字面量双轨兼容规则（`ADR-0008` 过渡）

1. 在 **`--target=x64-freestanding`** 下，字符串字面量 `"..."` 默认可直接作为 `str` 使用：只读数据落入 `.rdata`，产物**零 `malloc`/`realloc`/`free` 符号引用**。
2. 在 **hosted** 模式下：
   - **目标类型期望为 `str`**（如 `let s: str = "hello";`、参数/返回值类型为 `str`）→ 直接生成只读 `.rdata` 胖指针 `{ptr, len}`，**零堆分配**；
   - **无类型标注或目标类型期望为 `String`** → 保持 `ADR-0008` 现有 `String` 行为不变。
3. **`str` / `String` / `CStr` 之间禁止隐式转换**；过渡期通过显式方法/原语桥接（如 `String::as_str()`、严格 UTF-8 校验构造等）。

### 决策 3：切片拆解

- **S1（类型内核 + 零堆 `str` 字面量 + 非逃逸保护）**：
  - `src/types.h` 与 L2 对等常量新增 `TYPE_STR = 22`、`TYPE_RUNE = 23`；
  - 双前端词法/解析新增关键字 `str` 与 `rune`；
  - 双前端支持 `str` 零堆 `.rdata` 字面量（`hosted` 上下文推断 + `freestanding` 默认）；
  - `str` 接入 `M3c` B1/XOR/R1 检查；
  - 实现决策 4 的隐式转换/不可变/下标禁令诊断（其中 `L2` 的 `AST_STRING()` 返回 NUL 结尾 `.rdata` 指针，故 `L2` `str.len` 内联发射零堆 NUL 扫描循环，不依赖任何分配器或外部运行时）；
  - 新增 `tests/utf8_types/`（正常/边界/负例 + `freestanding` 零堆符号断言）。
- **S2（`rune` 字符字面量与 `core` 桥接）**：
  - 引入单引号 `rune` 字面量（如 `'a'`、`'\n'`、`'\u{4E2D}'`），编译期严格拒绝空字面量、多标量、代理区 `U+D800..=U+DFFF` 及 `> U+10FFFF`；
  - 衔接 `String::as_str()` 与 `core.memory` UTF-8 零堆 API（`is_valid_scalar`、`utf8_char_len`、`utf8_decode_next`、`utf8_encode_rune`、`str_len_chars`、`str_slice_checked`）。

### 决策 4：双前端诊断文案（逐字一致）

| 切片 | 触发场景 | 诊断文案 |
| --- | --- | --- |
| S1 | `str` 隐式转为 `String` | `cannot implicitly convert 'str' to 'String'` |
| S1 | `String` 隐式转为 `str` | `cannot implicitly convert 'String' to 'str'` |
| S1 | `rune` 与整数/字符别名隐式互转 | `cannot implicitly convert 'rune' to integer type` / `cannot implicitly convert integer type to 'rune'` |
| S1 | 尝试修改 `str` | `str is immutable and cannot be mutated` |
| S1 | 直接对 `str` 下标 `s[i]` | `str does not support direct indexing; use byte/utf8 helpers` |
| S1 | `str` 逃逸至结构体字段或全局（复用 M3c B1） | `reference type cannot be stored in struct field '<field>'` / `reference type cannot be used in global variable '<name>'` |
| S2 | 非法 `rune` 字面量（多字符/代理项/越界） | `invalid unicode scalar value in rune literal` |

## 完整正 / 反代码示例

### 正例（推荐写法：零堆 `str`、`rune` 显式校验与桥接）

```matum
// 1. x64-freestanding 内核或 hosted 中均零堆可用：
function greeting(): str {
    return "Hello, Matum!";   // 字面量直接落 .rdata，零 malloc/realloc/free
}

function log_banner(msg: str): usize {
    return msg.len;           // 返回字节长度（O(1)，非 NUL 终止）
}

// 2. 独立 Unicode 标量 rune（S2 支持字面量）：
function is_ascii_newline(ch: rune): bool {
    return ch == '\n';
}

// 3. 显式桥接 String 与 str（不发生隐式拷贝或隐式分配）：
function inspect_owned(owned: ref(String)): usize {
    let view: str = owned.as_str();  // 借用视图，绑定至 owned
    return log_banner(view);
}
```

### 反例（编译期拒绝及原因）

```matum
// 反例 1：禁止 str 与 String 隐式互转（隐藏堆分配 / 混淆所有权）
function bad_conv(s: str): String {
    return s;  // compile_error: cannot implicitly convert 'str' to 'String'
}

// 反例 2：禁止 rune 与整数/char 隐式混用（防止符号位与代理区误用）
function bad_rune(r: rune): i32 {
    return r;  // compile_error: cannot implicitly convert 'rune' to integer type
}

// 反例 3：禁止直接下标 s[i]（UTF-8 变长编码，拒绝假 O(1)）
function bad_index(s: str): rune {
    return s[0];  // compile_error: str does not support direct indexing; use byte/utf8 helpers
}

// 反例 4：禁止将非逃逸视图 str 存入结构体（B1，避免悬空视图）
struct BadHolder {
    text: str;  // compile_error: reference type cannot be stored in struct field 'text'
}

// 反例 5：编译期拒绝代理区码点（S2）
function bad_surrogate(): rune {
    return '\u{D800}';  // compile_error: invalid unicode scalar value in rune literal
}
```

## 理由

1. **兑现零堆内核刚需**：`str` 与 `rune` 补齐 `x64-freestanding` 与未来 `UEFI`（`ADR-0031`）的零堆原生文本能力，使日志、命令行与固件字符串无需堆分配器。
2. **延续安全哲学**：强隔离 `str`/`String`/`CStr` 与 `rune`/`i8`/`u8`，将编码损坏、隐式堆分配与悬空切片全部前移至编译期。
3. **复用既有底座、风险可控**：直接占用 `ADR-0057` 已预留的 `TypeId` 槽位 `22/23` 并复用 `ADR-0060` M3c 的视图检查基础设施；双轨过渡保证零存量回归。

## 后果

- **正面**：
  - `freestanding` 目标获得零堆原生 `str` 与 `rune`；
  - 文本编码契约（UTF-8 合法性、非 NUL 终止、Unicode 标量值）上升到类型系统级保证；
  - 无任何运行时额外开销。
- **负面**：
  - 过渡期内 `str` 与 `String` 并存，使用者需要理解「借用只读视图 `str` vs 拥有型堆文本 `String`」的区分；
  - 双前端均需同步维护两个新原生类型及其诊断文案；
  - 需确认关键字 `str` 与 `rune` 在存量库/测试中是否被用作标识符（S1 开卡前 `grep` 核查）。
- **中性**：
  - `ADR-0008` 的 `String` 保持有效，不被立即废弃。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 词法/解析/语义/类型检查按单向管线推进 |
| I-02 | 否 | `src/ir/` 无平台方言 |
| I-03 | 是 | 类型检查、隐式转换禁令与 B1/XOR/R1 检查均在前端一次性完成 |
| I-04 | 否 | 不改变外部汇编器/链接器出口 |
| I-05 | 是 | C11 与 L2 双前端同步实现，L2 固定点一致 |
| I-06 | 是 | 新增 `tests/utf8_types/` 覆盖正/边/负用例与 freestanding 零堆断言 |
| I-07 | 是 | 批准并落地前不得写成既有能力 |
| I-08 | 是 | 本 ADR 初始版本 `0.1`，索引文件同步 `+0.1` |
| I-09 | 否 | 无生成物作事实源 |
| I-10 | 是 | L3 变更，ADR 先行（本 ADR） |
| I-11 | 是 | 批准并实施时同步 `docs/03-requirements.md`、`docs/06-low-level-design.md` 与 `docs/07-traceability.md` |
| I-12 | 否 | 后端代码零平台分支侵入 |

## 复审触发条件

- 若存量代码/测试中存在把 `str` 或 `rune` 当作普通标识符且迁移面较大，在 S1 开卡前复审上下文关键字方案。
- 若未来全仓大部分 API 已迁移至 `str` / `StrBuf`，复审是否新开 ADR 将字符串字面量默认类型切换为 `str` 并 `Supersede` `ADR-0008`。
- 若单引号 `'...'` 在词法层与现有语法产生冲突，在 S2 开卡前复审字面量定界符设计。

## 关联

- 规划与上游：[docs/plan/next-phase-plan.md](../plan/next-phase-plan.md)（`NP-10`）、[docs/plan/type-system-and-utf8-plan.md](../plan/type-system-and-utf8-plan.md)（T3b）
- 相关 ADR：[ADR-0008](./0008-string-fat-pointer.md)（`String` 胖指针）、[ADR-0030](./0030-three-tier-stdlib.md)（三层 stdlib）、[ADR-0055](./0055-os-primitive-abstraction-and-utf8-contract.md)（UTF-8 文本契约）、[ADR-0057](./0057-typeid-type-table.md)（`TypeId`/`TypeTable`）、[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md)（M3c 内置非逃逸视图）
