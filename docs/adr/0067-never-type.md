---
title: 永不返回类型 never（NP-14）
adr_id: ADR-0067
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# ADR-0067 永不返回类型 `never`（NP-14）

## 状态

`Accepted`（2026-12-31 用户批准，L3；定名 **`never`**，拍板 **Q1 = B**（`#[panic_handler]` 立即要求返回 `: never`，同步迁移本仓存量测试）、**Q2 = A**（`return` / `break` / `continue` 保持纯语句，S1 仅覆盖 `panic(...)`、`: never` 函数调用与发散 `match`/`if-else`）、**Q3 = A**（允许 `(): never`、`function(...): never` 与 `Result(T, never)` 等泛型实参，禁止普通 `struct` 字段直接声明 `f: never`）；按单切片双前端同步开卡 `TC-0285` 实施）

本 ADR 对应 [docs/plan/next-phase-plan.md](../plan/next-phase-plan.md) P3 **`NP-14`** 中的 `never` 子项，承接 `NP-09`（[ADR-0057](./0057-typeid-type-table.md) `TypeId`/`TypeTable`）、`NP-10`（[ADR-0065](./0065-zero-heap-str-and-rune.md) `str`/`rune`）与 [ADR-0066](./0066-unit-and-tuple-types.md)（`()` / 元组）。

**范围边界**：本 ADR **覆盖**永不返回底类型 `never`（`TYPE_NEVER = 25`）、其向任意类型 `T` 的隐式发散强制转换（coercion）、`panic(...)` 返回类型升级、与 `#[panic_handler]` 的兼容衔接及「声明返回 `never` 却存在可达返回路径」的编译期拒绝；**不覆盖**原生非标签 `union`、`Range(T)`（归 `NP-14` 其余独立 ADR）。

## 背景与问题

以下均为已核实事实：

1. **类型池预留槽位就绪**：`src/types.h` 当前 `TYPE_PRIM_COUNT = 25u`（`0..21` 历史基础类型、`22` 为 `str`、`23` 为 `rune`、`24` 为 `()`），注释已明示预留槽位 `25..63` 用于 `never` 等基础类型。
2. **`panic` 无法参与值表达式与 `match` 臂类型统一**：`src/ir/irgen.c` 中 `panic(msg: String)` 当前按 `void` 处理，导致 `match r { Ok(v) => v, Err(_) => panic("boom") }` 或 `if (cond) { return x; } else { panic("fail"); }` 无法把发散分支与值类型 `T` 统一。
3. **缺少函数永不返回的编译期契约**：在 `--target=x64-freestanding` 与 `--target=uefi` 内核/固件开发中，`halt()`、`reset()`、自定义 `#[panic_handler]` 在语义上永不返回；目前只能写作 `: void`，编译器既不能在 `match` / 表达式位置把它当作底类型，也不能拦截「忘记写无限循环导致从 `#[panic_handler]` 意外返回」的致命错误。
4. **命名冲突核实**：全仓 `git grep -n '\bnever\b' src/ compiler/src/ tests/` 仅命中注释与说明文本，无任何标识符冲突。

## 约束

- **I-01**：管线单向，`never` 的类型解析、底类型统一与可达返回检查只在前端/IR 生成阶段完成。
- **I-02**：`src/ir/` 不引入平台方言；`TYPE_NEVER` 不占用栈槽或寄存器，在后端与 `TYPE_VOID` / `TYPE_UNIT` 同样无返回值。
- **I-03**：`never` 向目标类型 `T` 的发散转换及「返回类型为 `never` 的函数不可正常落出或 `return`」检查只在前端/IR 生成阶段一次性完成。
- **I-05**：C11（`src/`）与 L2 自举前端（`compiler/src/`）双前端同步实现，L2 固定点 SHA256 一致。
- **I-06**：覆盖正常路径（`(): never`、`panic` 用于 `match`/`if-else` 值位置、无限循环函数）、边界条件（`size_of(never)`、`()` 与 `never` 区分、与 `Result`/`Option` 组合）与 `compile_error` 负例（`(): never` 存在 `return` 或函数体落出末尾、非法转换或禁止的值位置）。
- **I-07**：本 ADR 处于 `Proposed` 期间，文档不得将 `never` 写成既有能力。
- **I-10**：涉及新增原生底类型、关键字 `never` 与类型统一规则（L3），须先获用户批准为 `Accepted` 后再开卡实施。

## 备选方案对比

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：TypeScript 风格关键字底类型 **`never`**（`TYPE_NEVER = 25`） | 语义直白清晰、零符号重载心智负担（不与逻辑非 `!` 混淆）；天然支持 `match`/`if-else` 统一、`Result(T, never)`、`function(String): never`；直接约束 `panic`/`halt`/`#[panic_handler]` 永不返回；占用已预留槽位，双前端改动集中 | 新增关键字 `never`（已核实无标识符冲突）；需补齐类型兼容与函数末尾发散检查 | **采纳** |
| **B**：Rust 风格符号 **`!`** | 不新增关键字 | `!` 在多数语言中已表示逻辑非（在 Rust 中甚至三重重载：逻辑非、宏调用 `print!()`、never 类型），阅读心智负担较重 | 否决（用户 2026-12-31 明确选择 `never`） |
| **C**：C++ 风格属性 **`#[noreturn]`**（保留 `: void`） | 无需新增类型与关键字 | 不是一等类型，不能用于 `function(String): never`、`Result(T, never)` 或通用 `match` 臂类型推导 | 否决 |
| **D**：标准库定义无变体空枚举 `enum Never {}` | 无需在 `TypeTable` 新增原语槽位 | 现有语言无“空枚举自动发散强制转换到任意 `T`”规则，`match` 仍无法统一；也无法表达内建 `panic` 返回类型 | 否决 |

## 决策（提案）

采纳方案 **A**，按单切片 **S1** 双前端同步落地（待批准与拍板 Q1～Q3 后开卡）：

### 决策 1：类型定义与词法/语法

1. **类型池槽位**：
   - C11：`src/ast.h` 新增 `TYPE_NEVER`（紧随 `TYPE_UNIT = 24`，即 `25`），`src/types.h` 中 `TYPE_PRIM_COUNT` 由 `25u` 增至 `26u`。
   - L2：`compiler/src/ast.mtm` 同步新增 `TY_NEVER()`。
2. **关键字与词法记号**：
   - 新增关键字 `never`（C11 `TOK_NEVER`，L2 对应 token），**不**复用 `TOK_NOT`（`!`），表达式中的 `!` 始终仅表示逻辑非。
3. **底类型与布局**：
   - `never` 是零大小、不可构造（uninhabited）的底类型：`size_of(never) == 0`，`align_of(never) == 1`；在 IR / 后端不分配栈槽、不产出返回值。
   - `never` 允许出现在函数返回类型（含 `function(...): never` 函数指针）、泛型类型实参（如 `Result(T, never)`）。
   - 实际值位置中只有发散表达式（调用 `: never` 函数、`panic(...)` 等）能产生 `never` 类型。

### 决策 2：发散强制转换（Coercion）与类型统一

1. `never` 可隐式强制转换为**任意目标类型 `T`**（包括 `i32`、`bool`、`String`、`str`、`()`、`struct`、`enum`、指针/引用等）。
2. 在以下位置遇到 `never` 时，结果类型取另一分支的非 `never` 类型；若全部分支均为 `never`，则整体类型为 `never`：
   - `match` 各臂的结果类型统一；
   - `if / else` 表达式（若有）与块返回值；
   - `return` 与函数调用/变量初始化（如 `let x: i32 = panic("unreachable");`）。
3. `T` **绝不可**隐式转为 `never`（包括 `()` 与 `void`）。

### 决策 3：永不返回检查与 `panic` 衔接

1. **内建 `panic(...)`**：返回类型由 `void` 升级为 `never`（`TYPE_NEVER`），使 `match` 臂或表达式中可直接调用 `panic(...)` 而无需占位返回值。
2. **声明返回 `never` 的函数静态检查**：
   - 任何带显式 `return` 语句（含 `return;` 与 `return expr;`）的 `(): never` 函数，报 `compile_error: function returning 'never' must not return`；
   - `(): never` 函数的函数体末尾必须以发散控制流结束（如 `while (true) { ... }` 无可达 `break`、调用 `: never` 函数或 `panic(...)`），否则报 `compile_error: function returning 'never' may return`。
3. **`#[panic_handler]` 兼容性（见待拍板项 Q1）**：
   - 提案默认过渡方案：`#[panic_handler]` 同时接受 `: void`（兼容存量测试与内核）与 `: never`（推荐新写法）；仅在函数声明 `: never` 时强制执行上述永不返回检查。

### 完整正 / 反代码示例

#### 正例

```matum
function die(msg: String): never {
    panic(msg);
}

function halt_forever(): never {
    while (true) {
    }
}

function unwrap_or_die(x: i32, ok: bool): i32 {
    if (ok) {
        return x;
    } else {
        panic("unexpected error");
    }
}

function match_with_panic(r: Result(i32, i32)): i32 {
    return match r {
        Ok(v) => v,
        Err(_) => panic("boom"),
    };
}

function use_never_in_result(): Result(i32, never) {
    return Result::Ok(42);
}
```

#### 反例

```matum
// 错误 1：声明返回 never 的函数包含 return 语句
function bad_ret(): never {
    return;
}

// 错误 2：声明返回 never 的函数可能正常落出函数体末尾
function bad_fallthrough(flag: bool): never {
    if (flag) {
        panic("stop");
    }
}

// 错误 3：非发散值（如 () 或 i32）不能转为 never
function bad_coerce(): never {
    return 1;
}
```

## 待拍板项（请用户批准时一并确认）

| 编号 | 问题 | 选项 |
| --- | --- | --- |
| **Q1** | `#[panic_handler]` 返回类型要求 | **A（推荐）**：兼容期同时接受 `: void` 与 `: never`（不破坏存量测试与内核）；**B**：立即收紧为只接受 `: never` 并同步迁移存量测试 |
| **Q2** | `return` / `break` / `continue` 作为表达式时的类型 | **A（推荐）**：S1 仅先覆盖 `panic(...)`、`: never` 函数调用与发散 `match`/`if-else`，不改变现有语句级 `return`/`break`/`continue` 语法；**B**：同步允许 `match` 臂内裸 `return` / `break` / `continue` 作为 `never` 表达式 |
| **Q3** | `struct` 字段中的 `never` | **A（推荐）**：允许 `(): never`、`function(...): never` 与泛型实参（如 `Result(T, never)`），禁止裸 `struct` 字段直接声明 `f: never`；**B**：允许 `never` 作为普通结构体字段类型 |

## 负面后果与缓解

- **新增关键字 `never`**：已全仓核实无任何既有标识符名为 `never`；新代码避开即可。
- **永不返回控制流分析保守性**：S1 采用保守的语法/结构级发散判定（末尾为发散调用、`panic(...)`、无 `break` 的 `while (true)`、所有臂均发散的 `if/else` 或 `match`），不引入复杂路径敏感求解；复杂死循环可通过 `panic(...)` 显式收尾。

## 复审触发条件

1. 需要支持 `let x = match r { Ok(v) => v, Err(_) => break };` 等表达式级控制流发散时，复审 Q2；
2. `#[panic_handler]` 全部存量调用点与 `atalanta` 内核迁移至 `: never` 后，复审 Q1 收紧为仅接受 `: never`；
3. 需要基于 `never` 自动消除 `match Result(T, never)` 的不可达 `Err` 臂时，另开 ADR。

## 不变量合规检查

- **I-01（管线单向）**：合规，全部检查位于前端/IR 生成。
- **I-02（IR 平台无关）**：合规，`TYPE_NEVER` 无平台方言。
- **I-03（语义只解析一次）**：合规，发散转换与检查在前端完成。
- **I-05（双前端一致）**：合规，C11 与 L2 同步实施并过固定点。
- **I-06（测试覆盖）**：合规，要求新增 `tests/never/` 覆盖正/边/负例。
- **I-07（文档不超前）**：合规，获批后随 `TC-0285` 实施并在收口时同步受控设计文档。
- **I-10（ADR 先行）**：合规，本 ADR 获批前不改源码。
- **I-11（确定性）**：合规，无随机/环境依赖。
- **I-12（平台抽象）**：合规，不涉及宿主 OS API。
