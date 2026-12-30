---
title: 单元类型 () 与元组 (A, B)（NP-14）
adr_id: ADR-0066
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# ADR-0066 单元类型 `()` 与元组 `(A, B)`（NP-14）

## 状态

`Accepted`（2026-12-30 用户批准，L3；拍板 **Q1 = A**（函数返回位置 `void` 等价于 `()`，值/字段/泛型位置允许 `()`、禁裸 `void`）、**Q2 = A**（支持尾逗号 1 元元组 `(T,)` / `(x,)`）、**Q3 = B**（S2 同步支持 `match` 臂内元组解构与嵌套模式）；按 S1 → S2 切片双前端同步实施）

本 ADR 对应 [docs/plan/next-phase-plan.md](../plan/next-phase-plan.md) P3 **`NP-14`** 中的单元类型 `()` 与元组 `(A, B)` 子项，承接 `NP-09`（[ADR-0057](./0057-typeid-type-table.md) `TypeId`/`TypeTable`）与 `NP-10`（[ADR-0065](./0065-zero-heap-str-and-rune.md) `str`/`rune`）。

**范围边界**：本 ADR **覆盖**零大小单元类型 `()`（与 `void` 的等价关系、值表达式、泛型/聚合占位）以及原生多元组 `(A, B, ...)`（类型语法、构造字面量、`.0`/`.1` 位置访问、`let (a, b) = ...` 解构、ABI/布局与双前端切片）；**不覆盖** `!`（never）、原生非标签 `union`、`Range(T)`（均归 `NP-14` 其余独立 ADR）。

## 背景与问题

以下均为已核实事实：

1. **类型池预留槽位就绪**：`src/types.h`（`ADR-0057` + `ADR-0065`）当前 `TYPE_PRIM_COUNT = 24u`（`0..21` 历史基础类型、`22` 为 `str`、`23` 为 `rune`），槽位 `24..63` 仍为未来基础类型预留（注释明示 `unit, never`）。
2. **缺少真正的一等零大小单元类型**：当前无返回值函数使用 `void`，但 `void` 不能作为值、不能作为 `Result((), E)` 或 `Option(())` 的类型实参、也不能在泛型函数 `function f[T](x: T): T` 中实例化。用户目前只能手写 `struct Empty {}` 充当占位，既失去零大小语义，又引入无关的构造噪音。
3. **缺少轻量多返回值与异构临时组合**：Matum 没有变长泛型，也没有宏系统，标准库无法定义通用 `Tuple<T...>`（最多只能枚举 `Pair[A, B]`、`Triple[A, B, C]`）。函数返回多个值（如 `divmod` 或同时返回索引与状态）被迫额外声明一次性命名 `struct` 或使用输出参数指针。

## 约束

- **I-01**：管线单向，词法/解析/类型检查与元组解构展开只在前端完成。
- **I-02**：`src/ir/` 不引入平台方言；单元类型在 IR/后端不占栈槽/寄存器（或按 0 字节无操作处理），元组复用既有聚合（匿名 `struct`）布局与读写 IR。
- **I-03**：元组元素类型检查、索引越界检查（`.k` 须为常量且 `0 <= k < arity`）与解构元素个数匹配只在前端一次性完成。
- **I-05**：C11（`src/`）与 L2 自举前端（`compiler/src/`）双前端同步实现，L2 固定点 SHA256 一致。
- **I-06**：覆盖正常路径、边界条件（0 元 `()`、1 元/2 元/3 元、嵌套元组、ZST 字段、与 `Result((), E)` 组合）与 `compile_error` 负例（越界索引、解构元数不匹配、单元素歧义）。
- **I-07**：本 ADR 处于 `Proposed` 期间，文档不得将 `()` / `(A, B)` 写成既有能力。
- **I-10**：涉及新增原生类型与复合表达式语法（L3），须先获用户批准为 `Accepted` 后再开卡实施。
- **确定性（P-01）**：匿名元组规范名由元素规范类型串确定性生成（不含路径、时间戳或指针地址），保证跨编译单元布局与单态化符号一致。

## 备选方案对比

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：`()` 进语言内核（`TYPE_UNIT = 24`，真正的 ZST）；多元组 `(A, B, ...)` 进语言内核，底层**脱糖为确定性命名的匿名 `struct { _0: A, _1: B, ... }`**（按 C 默认对齐布局） | 无变长泛型也能支持任意元数；`Result((), E)` / `Option(())` 零开销；**复用全部现有结构体 IR、sret ABI、泛型单态化与 M1–M3 内存安全检查**；双前端改动可控 | 需处理 `(expr)` 与 `(expr,)` 语法歧义、`.0` 词法/解析（避免与浮点字面量冲突）及 `let (a, b) =` 解构 | **采纳** |
| **B**：只将 `()` 做进语言内核，元组改由标准库 `core::Pair[A, B]`、`Triple[A, B, C]` 承担 | 编译器几乎不用改多元组语法与代码生成 | Matum 无变长泛型与宏，无法表达 4+ 元与统一解构；多返回值调用点充斥 `Pair::new(a, b)` 噪音 | 否决（但可在实施前作过渡） |
| **C**：引入全新的 `IR_TUPLE` / 专用寄存器打包 ABI | 理论上可把 `(i64, i64)` 拆进两个寄存器返回（类似 SysV AMD64） | 同时破坏 C11/L2 IR 最小性并牵动双后端 Win64/SysV/Mach-O/8086-rom ABI，风险远大于收益 | 否决（性能路径留待后续 SSA 标量替换 SROA 处理） |
| **D**：支持“无尾逗号的单元素元组 `(A)`” | 看似形式统一 | 与括号分组表达式 `(expr)` 与括号类型产生不可消除的语法歧义 | 否决（与 Rust/Python 一致：单元素元组写作 `(A,)` / `(x,)`，或按 Q2 裁定） |

## 决策（提案）

采纳方案 **A**，按 **S1 → S2** 两个独立切片双前端同步落地：

### 决策 1：单元类型 `()`（`TYPE_UNIT = 24`，ZST）

1. **类型与布局**：
   - 在 `src/types.h` 预留槽位分配 `TYPE_UNIT = 24`（`TYPE_PRIM_COUNT` 增至 `25u`），L2 同步新增 `TY_UNIT()`。
   - **零大小类型（ZST）**：`size_of(()) == 0`，`align_of(()) == 1`。
   - **与 `void` 的关系**：
     - 表达式 `()` 的类型为 `()`；
     - 在函数返回类型位置，`(): void` 与 `(): ()` 等价；无显式 `return` 或 `return;` 的 `(): ()` 函数合法；
     - 在值位置、结构体字段与泛型实参位置，允许 `()`，**继续禁止裸 `void`**（例如 `let x: void` 仍报错，`Result((), i32)` 合法）。
2. **运行时与 ABI 语义**：
   - `()` 作为局部绑定、参数或返回值的求值仅执行副作用（如有），不产生额外内存读写、不占用栈槽空间。
   - 在 `Result((), E)` / `Option(())` 等带负载枚举中，负载槽大小为 `0`，枚举体积仅由 tag 与其余变体决定。
   - 在 `--target=x64-freestanding` 与 `--target=8086-rom` 下完全零堆可用。

### 决策 2：元组 `(A, B, ...)` 类型、构造与访问

1. **语法**：
   - **类型位置**：
     - `()`：0 元元组（即单元类型 `TYPE_UNIT`）；
     - `(T,)`：1 元元组（必须有尾逗号，见待拍板项 Q2）；
     - `(T0, T1)` / `(T0, T1, ...)`：2 元及以上元组（允许可选尾逗号）。
   - **值位置**：
     - `()`：单元字面量；
     - `(e0,)`：1 元元组字面量；
     - `(e0, e1)` / `(e0, e1, ...)`：多元组字面量（从左到右确定性求值）。
   - **位置字段访问**：`t.0`、`t.1`、...（要求下标为非负整数字面量且 `< arity`，越界报 `compile_error: tuple index out of bounds`）。
   - **局部解构绑定**：`let (a, b) = expr;`（支持 `_` 通配丢弃：`let (a, _) = expr;`；支持嵌套：`let (a, (b, c)) = expr;`）。元素个数不匹配报 `compile_error: tuple destructuring arity mismatch`。
2. **规范名与底层布局（匿名结构体脱糖）**：
   - 前端将 `(T0, T1, ..., Tn-1)` 规范化为确定性内部匿名结构体（例如 `__tuple_<arity>__<canonical_T0>__<canonical_T1>...`，经既有 `TypeTable` / `StructReg` 注册），字段名固定为 `_0`、`_1`、...、`_n-1`。
   - **布局规则**：采用与裸 `struct` 相同的默认顺序 C 布局（`ADR-0049`），**不做**隐式字段重排（确保 `t.0`、`t.1` 与内存顺序 1:1 可预期）。
   - **与命名 `struct` 的名义隔离**：元组是结构等价类型（两处写 `(i32, bool)` 是同一类型），但**不可**与成员相同的命名 `struct Foo { _0: i32, _1: bool }` 隐式互换。
   - **泛型与单态化**：可直接作为 `Result((i32, i32), Err)`、`Option((u64, u64))`、`function f[T](x: T): T` 的类型实参；因底层走匿名 `struct`，无需修改后端即可享受 `sret`、按值拷贝、确定性初始化（`ADR-0058`）、`linear` 传染（`ADR-0059`）与字段级拆分借用（`ADR-0060`）。
3. **词法/解析注意事项**：
   - `t.0.1` 在部分词法器里可能被贪婪扫描为 `t` + `.0.1` 或浮点字面量 `0.1`：parser 在 `.` 后见到数字 token 时，需按整数字面量或拆分 `0.1` 为 `.0` + `.1` 处理，避免嵌套元组访问 `t.0.1` 解析失败。

### 决策 3：分片实施计划（S1 → S2）

| 切片 | 内容 | 范围 |
| --- | --- | --- |
| **S1** | **单元类型 `()`（ZST）与 `Result((), E)` / `Option(())` 打通** | `src/types.h`、`src/parser.c`、`src/ir/irgen.c`、`compiler/src/{ast,parser,codegen_x64}.mtm` + `tests/unit_tuple/`（新增） |
| **S2** | **多元组 `(A, B, ...)`：类型、构造（含 1 元 `(T,)`）、`.0/.1` 访问、`let (a, b) =` 解构与 `match` 臂内元组解构（Q2=A, Q3=B）** | C11 与 L2 双前端同步 + 嵌套 `.0.1` 词法/解析适配 + `match` 元组/嵌套模式匹配与穷尽性 + 泛型/借用/负例全覆盖 + L2 固定点复验 |

### 完整正 / 反代码示例

#### 正例

```matum
function log_ok(flag: bool): Result((), i32) {
    if (flag) {
        return Result::Ok(());
    }
    return Result::Err(-1);
}

function divmod(a: i64, b: i64): (i64, i64) {
    return (a / b, a % b);
}

function main(): int {
    let u: () = ();
    let _ = u;

    let res = log_ok(true);
    match (res) {
        Result::Ok(()) => {},
        Result::Err(_) => { return 1; }
    }

    let pair: (i64, i64) = divmod(17, 5);
    let q = pair.0;
    let r = pair.1;
    let (q2, r2) = divmod(17, 5);
    let (only_q, _) = divmod(17, 5);
    if (q != 3 || r != 2 || q2 != 3 || r2 != 2 || only_q != 3) {
        return 2;
    }

    let nested: (i32, (i32, bool)) = (1, (2, true));
    if (nested.1.0 != 2) {
        return 3;
    }
    return 0;
}
```

#### 反例（必须编译期拒绝）

```matum
function bad_void_var(): void {
    let x: void = ();            // compile_error: void cannot be used as a variable type
}

function bad_tuple_index(): int {
    let p: (i32, i32) = (1, 2);
    return p.2;                  // compile_error: tuple index out of bounds
}

function bad_tuple_arity(): int {
    let (a, b, c) = (1, 2);      // compile_error: tuple destructuring arity mismatch
    return a + b + c;
}

struct ManualPair { _0: i32; _1: i32; }
function bad_nominal_mix(): ManualPair {
    let p: (i32, i32) = (1, 2);
    return p;                    // compile_error: type mismatch (tuple is not ManualPair)
}
```

## 已拍板项（2026-12-30）

- **Q1 = A**：`()` 作为一等 ZST，`void` 在函数返回位置等价于 `()`，值/字段/泛型位置允许 `()`、禁裸 `void`（零破坏兼容存量 `function f(): void`）。
- **Q2 = A**：允许尾逗号 `(T,)` / `(x,)` 作为 1 元元组（与 Rust/Python 一致）。
- **Q3 = B**：S2 同步支持 `match` 模式匹配内元组解构（含字面量、绑定、通配符与枚举负载内嵌套元组，如 `Result::Ok((x, y))`）。

## 后果

- **正**：
  - `Result((), E)`、`Option(())` 和泛型函数终于拥有真正的 ZST“无值”类型；
  - 任意元数的多返回值与临时异构组合开箱即用，无需一次性命名 `struct`；
  - 匿名结构体脱糖复用全部既有布局、单态化与内存安全分析基础设施，不在 `src/ir/` 引入新指令。
- **负**：
  - 过渡期内函数返回位置同时存在 `void` 与 `()` 两种写法；
  - 双前端需要新增元组语法解析、嵌套 `.0.1` 词法消歧与解构展开。
- **中性**：
  - 不改变现有 `struct`、`enum`、`Result`、`str`/`rune` 的布局与行为。

## 不变量合规检查

| 不变量 | 影响 | 说明 |
| --- | --- | --- |
| I-01 | 是 | 词法/解析/脱糖只在前端完成，不引入反向依赖 |
| I-02 | 是 | `src/ir/` 不引入平台方言，元组复用聚合 IR |
| I-03 | 是 | 类型检查、越界检查与解构检查在前端一次性完成 |
| I-05 | 是 | C11 与 L2 双前端同步实现并复验固定点 |
| I-06 | 是 | 新增 `tests/unit_tuple/` 覆盖正/边/负用例 |
| I-10 | 是 | L3 变更，本 ADR 批准前不得改动实现代码 |

## 复审触发条件

- 若未来需要为 `(i64, i64)` 等小元组提供双寄存器返回 ABI（而非 `sret`），须另开 ADR 评估后端 ABI 影响。
- 若未来决定全面弃用 `void` 并迁移存量 `function f(): void` 至 `()`，须另开 ADR。

## 关联

- [docs/plan/next-phase-plan.md](../plan/next-phase-plan.md)（`NP-14`）
- [ADR-0057](./0057-typeid-type-table.md)（`TypeId`/`TypeTable` 预留槽位）
- [ADR-0049](./0049-packed-align-and-default-layout.md)（默认 C 布局规则）
- [ADR-0065](./0065-zero-heap-str-and-rune.md)（前一原生类型 `str`/`rune` 切片）
