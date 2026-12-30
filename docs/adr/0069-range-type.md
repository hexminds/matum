---
title: 范围类型 Range(T) 与范围字面量（NP-14）
adr_id: ADR-0069
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# ADR-0069 范围类型 `Range(T)` 与范围字面量（NP-14）

## 状态

`Accepted`（2026-12-31 用户批准，L3；拍板 **Q1 = A**（同步支持半开 `Range(T)`/`..` 与闭区间 `RangeInclusive(T)`/`..=`）、**Q2 = A**（双前端同步支持 `..` 与 `..=` 运算符并降级为结构体构造）、**Q3 = B**（最小内核，不提前引入自由函数；后续待 `impl`/关联方法落地后可采用 `Range::contains` 等写法）；按单切片双前端同步开卡 `TC-0287` 实施）

本 ADR 对应 [docs/plan/next-phase-plan.md](../plan/next-phase-plan.md) P3 **`NP-14`** 的最后一项 **`Range(T)`**（以及 [docs/plan/type-system-and-utf8-plan.md](../plan/type-system-and-utf8-plan.md) §2 中的 P2 `Range(T)`），承接 [ADR-0028](./0028-monomorphized-generics.md)（单态化泛型）、[ADR-0030](./0030-three-tier-stdlib.md)（三层标准库 `core`）与 [ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md)（`Slice`/`Str` 视图与边界检查）。

**范围边界**：本 ADR **覆盖**零堆范围类型 `Range(T)`（及可选 `RangeInclusive(T)`）、可选范围运算符 `..` / `..=` 的词法/语法与类型规则，以及 C11/L2 双前端同步实现；**不覆盖** `for i in expr` 循环语句（当前全仓尚无 `for`/`in` 关键字，将由后续独立 ADR 评估）、无界范围（`..n` / `n..` / `..`）与迭代器协议（`Iterator` trait）。

## 背景与问题

以下均为已核实事实：

1. **`NP-14` 仅剩最后一项**：单元 `()`（ADR-0066）、多元组 `(A, B, ...)`（ADR-0066）、`never`（ADR-0067）、原生非标签 `union`（ADR-0068）与 `#[cfg]`（ADR-0056）均已完成双前端落地；`NP-14` 仅剩 `Range(T)`。
2. **当前缺乏标准范围表示**：`src/lib/core.mtm` 已有 `Result(T, E)`、`Option(T)`、`Slice(T)`、`RawSlice(T)` 与 `MaybeUninit(T)`，但尚无表示半开区间 `[start, end)` 或闭区间 `[start, end]` 的标准类型。
3. **词法层尚无 `..` / `..=` 与 `for` / `in`**：
   - `src/lexer.c` 与 `compiler/src/lexer.mtm` 目前仅识别单个 `.`（`TOK_DOT` / `TK_DOT()`），未识别 `..` 或 `..=`；
   - `src/tokens.h` 与 `compiler/src/tokens.mtm` 均未定义 `for`、`in` 关键字。
4. **无现有标识符冲突**：全仓 `git grep -n '\bRange\b\|\brange\b' src/ compiler/src/ docs/01-charter.md docs/03-requirements.md` 未发现语言级 `Range` 类型或关键字冲突（仅 `src/semver.c`/`depspec.c`/`resolve.c` 的 C 结构体字段与诊断文本中出现 `range`）。

## 约束

- **I-01（管线单向）**：词法/语法解析、范围端点类型统一检查与泛型实例展开只在前端/IR 生成阶段完成。
- **I-02（IR 平台无关）**：`src/ir/` 不引入平台方言，不新增 IR 指令；`Range(T)` 复用现有泛型结构体布局与值语义。
- **I-03（语义只解析一次）**：端点类型一致性检查（`start` 与 `end` 必须同型或符合现有整数上下文推断规则）只在前端一次性完成。
- **I-05（双前端一致）**：C11（`src/`）与 L2 自举前端（`compiler/src/`）同步实现，L2 固定点 SHA256 一致。
- **I-06（测试覆盖）**：覆盖正常路径（构造、字段读取、作为参数/返回值/struct 字段、空区间/相等区间）、边界条件（`u8`/`i32`/`i64`/`usize`/`u128` 等多种标量端点、与 `.` 成员访问及小数点的词法区分、运算符优先级）与 `compile_error` 负例（两端点类型不匹配、非标量/非法端点）。
- **I-07（文档不超前）**：本 ADR 处于 `Proposed` 期间，不将 `Range(T)` 写成既有能力。
- **I-10（ADR 先行）**：获用户批准为 `Accepted` 并拍板 Q1～Q3 后，再开任务卡实施。

## 备选方案对比

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：`core` 层泛型结构体 `Range(T)`（+ 可选 `RangeInclusive(T)`）+ 轻量范围运算符 `a..b`（+ 可选 `a..=b`）解糖为结构体构造 | 零堆、零运行时开销、零新 IR 指令；完全复用 `core.mtm` 与 ADR-0028 泛型结构体；为后续 `for i in 0..n` 和 `slice[a..b]` 铺好标准表示；与 Rust `Range<T>` 语义一致 | 需在双前端词法/解析层新增 `..`（及可选 `..=`）并处理与 `.` / 浮点字面量的边界 | **采纳** |
| **B**：仅在 `src/lib/core.mtm` 定义 `type Range(T) = struct { start: T; end: T; }`，不加 `..` 语法糖 | 零编译器改动 | 仍无法写 `0..n`，后续切片与 `for` 循环仍需二次改语法 | 作为 **Q2 备选** |
| **C**：编译器内置不透明类型 `Range`（类似早期内建 `String`） | 不依赖 `core.mtm` | 违背尽量用标准库泛型结构体表达的方向（参考 `Option`/`Result`/`MaybeUninit`），增加双前端硬编码负担 | 否决 |
| **D**：本轮同步引入 `for i in 0..n` 循环语法 | 一次到位体验完整 | 涉及新增 `for`/`in` 两个保留字、循环降级与 `break`/`continue`/`defer`/`errdefer`/确定性初始化交互，范围远超 `NP-14` 的类型项 | 否决（另行立项） |

## 决策（提案）

### 决策 1：`core` 层类型定义

在 `src/lib/core.mtm` 新增（默认导出，零堆、POD、兼容 `x64-freestanding` 与 `uefi`）：

```matum
// 半开范围 [start, end)
type Range(T) = struct {
    start: T;
    end: T;
};
```

若用户拍板 **Q1 = A**，同步新增闭区间类型：

```matum
// 闭区间范围 [start, end]
type RangeInclusive(T) = struct {
    start: T;
    end: T;
};
```

- 布局与普通 `struct { start: T; end: T; }` 完全相同（如 `Range(i32)` 为 8 字节，`Range(usize)` 为 16 字节）。
- 允许作为函数参数、返回值、结构体字段、数组元素与局部变量，完全复用现有值语义与 ABI。

### 决策 2：范围运算符 `..` 与 `..=`（取决于 Q2）

若用户拍板 **Q2 = A**（推荐）：

1. **词法**：
   - C11 `src/tokens.{h,c}` / `src/lexer.c` 新增 `TOK_DOTDOT`（`..`）与 `TOK_DOTDOTEQ`（`..=`，若 Q1 = A）。
   - L2 `compiler/src/tokens.mtm` / `compiler/src/lexer.mtm` 同步新增 `TK_DOTDOT()` 与 `TK_DOTDOTEQ()`。
   - 词法消歧：扫描整数后若紧跟 `..`（例如 `0..10`），**不得**把第一个 `.` 吞作浮点小数点，必须先切出整数 `0`，再切出 `TOK_DOTDOT` 与 `10`。
2. **语法与优先级**：
   - 二元非结合运算符，优先级低于比较运算符（`==`/`!=`/`<`/`<=`/`>`/`>=`）、算术运算符（`+`/`-`/`*`/`/`/`%`）与位运算符，高于赋值（`=`）与逻辑与或（视现有解析器层级定在 `parse_comparison` 外层或 `parse_logic_or` 内层，保证 `a + 1..b * 2` 解析为 `(a + 1)..(b * 2)`）。
   - 禁止链式范围（如 `a..b..c`），解析期直接报 `compile_error`。
3. **语义与端点类型规则**：
   - `start..end` 必须同时提供左右操作数（本 ADR 不支持无界范围）。
   - 左右端点必须为相同类型 `T`；若其中一端为无后缀整数字面量且另一端有明确整数类型（如 `0..len` 其中 `len: usize`），沿用既有整数上下文推断或要求显式匹配（实现时按双前端最小一致规则校验，类型不匹配报 `range endpoints must have matching types`）。
   - 端点类型限定为整数标量类型（`i8`..`i128`、`u8`..`u128`、`isize`、`usize`、`int`、`byte`）；非整数端点（如 `bool`、`f64`、`struct`、`never`）报 `range endpoints must be integer types`。
   - 运行期**不做** `start <= end` 强制 panic：`start >= end` 表示空半开区间 `[start, end)`（与 Rust 一致）。
4. **零新增 IR 指令**：前端直接将 `a..b` 降级为 `Range(T) { start: a, end: b }` 结构体构造（`a..=b` 降级为 `RangeInclusive(T) { start: a, end: b }`）。

### 决策 3：工具辅助方法（取决于 Q3）

若用户拍板 **Q3 = B**（最小内核），则本轮仅提供 `Range(T)` 类型与构造语法；若拍板 **Q3 = A**，则额外提供纯用户态/内置方法或 `core` 泛型辅助函数（`range_len`、`range_contains`、`range_is_empty`）。

### 完整正 / 反代码示例

#### 正例

```matum
function sum_range(r: Range(i32)): i32 {
    let acc: i32 = 0;
    let i: i32 = r.start;
    while (i < r.end) {
        acc = acc + i;
        i = i + 1;
    }
    return acc;
}

function main(): i32 {
    let r: Range(i32) = 0..5;       // 等价于 Range(i32) { start: 0, end: 5 }
    let total: i32 = sum_range(r);  // 0 + 1 + 2 + 3 + 4 = 10

    let n: usize = 10;
    let sr: Range(usize) = 2..n;    // 左端点字面量随右端点推断为 usize
    let empty: Range(i32) = 5..2;   // 合法：空区间（start >= end）

    return total;
}
```

#### 反例

```matum
function bad(): i32 {
    // 错误 1：端点类型不匹配
    let x: i32 = 1;
    let y: i64 = 10;
    let r1 = x..y;

    // 错误 2：非整数端点
    let r2 = 1.0..2.0;

    // 错误 3：链式范围不允许
    let r3 = 0..5..10;

    return 0;
}
```

## 待拍板项（请用户批准时一并确认）

| 编号 | 问题 | 选项 |
| --- | --- | --- |
| **Q1** | 是否同时包含闭区间 `RangeInclusive(T)` 与 `..=` | **A（推荐）**：S1 同步支持半开 `Range(T)`/`..` 与闭区间 `RangeInclusive(T)`/`..=`；**B**：仅半开 `Range(T)`/`..` |
| **Q2** | 是否包含 `a..b`（及 `a..=b`）词法/语法糖 | **A（推荐）**：双前端同步支持 `..`（及 `..=`）运算符，直接降级为 `core::Range(T)` 构造；**B**：仅在 `src/lib/core.mtm` 添加结构体，不加新运算符 |
| **Q3** | 是否顺带提供 `core` 辅助函数（或暂留给 `for`/切片 ADR） | **A**：同步在 `core.mtm` 提供 `range_contains` / `range_is_empty`；**B（推荐）**：最小内核，仅落地类型与构造语法，方法/迭代/切片下标留待后续独立 ADR |

## 负面后果与缓解

- **无 `for ... in` 配套时体验尚未完整**：本轮只提供 `Range(T)` 数据表示与 `a..b` 构造，循环仍需 `while (i < r.end)`；通过保持 `Range(T)` 布局与语义稳定，后续引入 `for i in 0..n` 时可零破坏衔接。
- **词法 `0..5` 与浮点小数点冲突风险**：必须在 C11 与 L2 词法扫描小数点时向前看一个字符，遇到 `..` 立即停在整数边界；需补专门的词法/语法正例与边界用例（如 `0..5`、`1.5`、`a.b`）。
- **无 `..` 无界范围**：`..n`、`n..` 与 `..` 延后到切片范围下标 ADR，避免提前复杂化一元/二元解析。

## 复审触发条件

1. 引入 `for i in expr` 循环语法或 `Iterator` trait 时，复用本 ADR 并另开 ADR；
2. 需要支持 `slice[a..b]` / `slice[..b]` / `slice[a..]` 范围切片下标时，另开 ADR 扩展无界范围类型；
3. 需要支持字符（`rune`）或浮点范围时，复审决策 2.3 的端点类型限制。

## 不变量合规检查

- **I-01（管线单向）**：合规，全部解析与检查在前端/IR 生成阶段完成。
- **I-02（IR 平台无关）**：合规，复用现有泛型结构体构造与值语义，无新增 IR 指令或平台方言。
- **I-03（语义只解析一次）**：合规，端点类型检查在前端一次完成。
- **I-05（双前端一致）**：合规，C11 与 L2 同步实施并过固定点。
- **I-06（测试覆盖）**：合规，实施卡将新增 `tests/range/` 覆盖正/边/负例。
- **I-07（文档不超前）**：合规，`Proposed` 期间不写入主干设计文档为既有能力。
- **I-10（ADR 先行）**：合规，获批前不改源码。
- **I-11（确定性）**：合规，纯前端降级，无状态依赖。
- **I-12（平台抽象）**：合规，不涉及宿主 OS API。
