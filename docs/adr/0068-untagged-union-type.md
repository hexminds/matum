---
title: 原生非标签 union 类型（NP-14）
adr_id: ADR-0068
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# ADR-0068 原生非标签 `union` 类型（NP-14）

## 状态

`Accepted`（2026-12-31 用户批准，L3；拍板 **Q1 = A**（写字段与整体拷贝安全，仅读取字段要求 `unsafe`）、**Q2 = B**（禁止 `String` 进入 `union`——含 `String` 的未来退役口径；同时继续禁止 `linear`、非逃逸引用/视图与 `never`，其余标量、指针、`struct`/`union`、定长数组与非 `linear` `enum` 均允许）、**Q3 = B**（S1 同步支持泛型 `type Name[T] = union { ... }`）；按单切片双前端同步开卡 `TC-0286` 实施）

本 ADR 对应 [docs/plan/next-phase-plan.md](../plan/next-phase-plan.md) P3 **`NP-14`** 中的原生非标签 `union` 子项，承接 [ADR-0032](./0032-unsafe-boundary.md)（`unsafe` 边界）、[ADR-0037](./0037-result-s1-payload-enum.md)（带负载枚举）、[ADR-0049](./0049-packed-align-and-default-layout.md)（布局属性）、[ADR-0059](./0059-linear-resources.md)（`linear` 线性资源）、[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md)（B1 非逃逸视图）与 [ADR-0067](./0067-never-type.md)（`never` 类型）。

**范围边界**：本 ADR **覆盖**原生非标签 `union` 的词法/语法、零偏移重叠内存布局、`unsafe` 读写边界、与 `linear` / 引用 / `never` 的禁令交互及 C11/L2 双前端同步实现；**不覆盖** `Range(T)`（归 `NP-14` 另一独立 ADR），也不替换既有带判别位的 `enum`。

## 背景与问题

以下均为已核实事实：

1. **现有 `enum` 无法实现零判别位重叠内存**：`docs/06-low-level-design.md` §4 与 `src/ast.c` 中，带负载 `enum` 强制在偏移 `0` 放置 4 字节 `i32` 判别位，负载区从 `align_up(4, P_align)` 开始。OS 内核、UEFI 固件、网络/文件协议解析和 C ABI 互操作（如 `tests/freestanding/test_linux.py` 中的 C `union`）需要**无判别位、所有字段从偏移 0 重叠**的原生 `union`。
2. **缺少类型安全的底层位重解释容器**：在没有 `union` 的情况下，开发者只能使用 `u8[N]` 字节数组配合 `cast(pointer(T), ...)` 手动管理对齐、大小与偏移，容易引发未对齐访问或尺寸算错。
3. **关键字无冲突**：全仓 `git grep -n "union" src/ compiler/src/ docs/01-charter.md docs/03-requirements.md docs/06-low-level-design.md` 与 `git grep -n '\bunion\b' tests/` 均未发现任何 `union` 关键字或标识符冲突（仅 `enum` 负载区注释/局部变量名及 C 测试夹具字符串中出现）。

## 约束

- **I-01**：管线单向，`union` 的解析、布局计算与 `unsafe` 字段访问校验只在前端 / IR 生成阶段完成。
- **I-02**：`src/ir/` 不引入平台方言；`union` 复用现有聚合槽位、字段地址与宽度读写 IR 指令，无新增 IR 指令。
- **I-03**：`size_of`、`align_of`、`offset_of`（恒为 `0`）与 `unsafe` / `linear` / `never` 检查只在前端一次性完成，发射阶段不得重算。
- **I-05**：C11（`src/`）与 L2 自举前端（`compiler/src/`）双前端同步实现，L2 固定点 SHA256 一致。
- **I-06**：覆盖正常路径（读写重叠字段、位模式重解释、`size_of`/`align_of`/`offset_of`、作为参数/返回值/struct 字段/数组元素）、边界条件（单字段、不同对齐/大小字段、`#[packed]`/`#[align(N)]`、嵌套 `struct`/`union`）与 `compile_error` 负例（安全上下文读字段、含 `linear`/`ref`/`never` 字段、空 `union` 或重复字段）。
- **I-07**：本 ADR 处于 `Proposed` 期间，文档不得将 `union` 写成既有能力。
- **I-10**：涉及新增原生关键字 `union`、布局规则与 `unsafe` 边界（L3），须先获用户批准为 `Accepted` 后再开卡实施。

## 备选方案对比

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：独立关键字 **`union Name { f: T; ... }`**（复用 `StructDef` / `AST_STRUCT_DECL` 管线并标记 `is_union`） | 语义清晰直白、与 C/C++/Rust/Zig 习惯一致；字段偏移固定为 `0`，复用现有结构体符号表/值拷贝/传参返回/布局属性代码，双前端改动最小且可控；通过 `unsafe` 明确标记不安全的字段读取 | 新增关键字 `union`（已核实无冲突）；需在字段访问与类型检查处显式判断 `is_union` | **采纳** |
| **B**：属性形式 `#[union] struct Name { ... }` | 不新增关键字 | 语义与普通 `struct` 本质不同（字段重叠且读字段为 `unsafe`），外观像普通 `struct` 极易误导读者 | 否决 |
| **C**：无判别位枚举 `#[untagged] enum` | 复用 `enum` 声明语法 | `enum` 的核心契约是标签 + `match` 穷尽性检查；无标签枚举既不能做 `match` 又易与带负载 `enum` 混淆 | 否决 |
| **D**：手动 `u8[N]` + 裸指针强制转换 | 无需改编译器 | 无类型安全、无编译期大小与对齐自动推导、代码冗长且易错 | 否决 |

## 决策（提案）

采纳方案 **A**，待批准并拍板 Q1～Q3 后按单切片 **S1** 双前端同步落地：

### 决策 1：词法、语法与复用管线

1. **关键字**：
   - C11：`src/tokens.{h,c}` 新增 `TOK_UNION`，关键字 `"union"`。
   - L2：`compiler/src/tokens.mtm` / `lexer.mtm` 同步新增 `TK_UNION()`。
2. **声明语法**：
   - `[public | package | private] [#[layout(C)] | #[packed] | #[align(N)]] union Name { field1: Type1; field2: Type2; }`
   - 复用 `StructDef` / `AST_STRUCT_DECL` 数据结构，增加布尔标志 `is_union`（L2 复用 `AstNode.flags` 空闲位）。
   - `union` 必须至少有一个字段，否则报 `compile_error: union '<Name>' must have at least one field`。
   - `union` 字段名不得重复（复用结构体字段查重）；不支持继承（`union` 不能有父类）。
   - `union` 字段不允许为 `never`（遵循 ADR-0067 Q3=A）、不允许为 `linear` 类型（无判别位无法追踪消费态）、不允许为 `ref(T)` / `mut ref(T)` / `Slice` / `Str` 非逃逸视图（遵循 ADR-0060 B1）。

### 决策 2：内存布局与属性

1. **零偏移重叠布局**：
   - 所有字段的偏移量恒为 `0`（`offset_of(U, f) == 0`）。
   - 非 `packed` 模式下：`total_align = max(各字段对齐)`；若叠加 `#[align(N)]`，`total_align = max(total_align, N)`。
   - `#[packed]` / `#[layout(packed)]` 模式下：`total_align = 1`（若再叠加 `#[align(N)]` 则取 `N`，与 ADR-0049 一致）。
   - `total_size = align_up(max(各字段大小), total_align)`。
   - `union` 作为 `struct` 字段、数组元素、函数参数或返回值时，完全复用现有聚合布局与 ABI 传参/返回/sret 规则。
2. **不支持无意义的 `#[layout(auto)]`**：
   - 因所有字段偏移均为 `0`、字段排序毫无影响，对 `union` 标注 `#[layout(auto)]` 时可按自然重叠等价或显式忽略（建议与 `#[layout(C)]` 等价处理，不报错以免增加心智负担）。

### 决策 3：`unsafe` 安全边界（详见待拍板项 Q1）

1. **读取 `union` 字段**：无论位于右值表达式、函数实参、条件判断还是 `return` 中，读取非标签 `union` 的字段**必须**位于 `unsafe` 块或 `unsafe function` 内，否则报：
   `reading union field '<field>' requires an unsafe block or function`
2. **整体赋值 / 拷贝 / `size_of` / `align_of` / `offset_of`**：不读取具体变体内容，可在安全代码中执行。
3. **写入 `union` 字段与构造**：默认提案按 Rust 口径（**Q1 = A**）：对 `union` 字段赋值覆盖内存（`u.f = val;`）以及构造初始化允许在安全代码中执行；若用户拍板 **Q1 = B**，则写入同样要求 `unsafe`。

### 完整正 / 反代码示例

#### 正例

```matum
union IntOrFloat {
    i: u32;
    f: f32;
}

union Reg64 {
    raw: u64;
    lo: u32;
    b: u8[8];
}

function main(): i32 {
    let u: IntOrFloat;
    u.i = 0x3F800000;          // IEEE-754 1.0f（Q1=A 下写入可安全执行）

    let val: u32 = 0;
    unsafe {
        val = u.i;             // 读取 union 字段必须在 unsafe 内
    }

    static_assert(size_of(IntOrFloat) == 4);
    static_assert(align_of(IntOrFloat) == 4);
    static_assert(offset_of(IntOrFloat, i) == 0);
    static_assert(offset_of(IntOrFloat, f) == 0);
    static_assert(size_of(Reg64) == 8);
    return 0;
}
```

#### 反例

```matum
union RawBits {
    a: u32;
    b: f32;
}

// 错误 1：在安全代码中读取 union 字段
function bad_read(u: RawBits): u32 {
    return u.a;
}

// 错误 2：union 不能包含 linear 资源字段
linear struct Handle { fd: i32; }
union BadLinear {
    h: Handle;
    raw: i32;
}

// 错误 3：union 不能包含 never 字段
union BadNever {
    x: i32;
    n: never;
}

// 错误 4：union 不能包含非逃逸引用/视图字段
union BadRef {
    r: ref(i32);
    raw: usize;
}
```

## 待拍板项（请用户批准时一并确认）

| 编号 | 问题 | 选项 |
| --- | --- | --- |
| **Q1** | `union` 字段写入（`u.f = v;`）是否要求 `unsafe` | **A（推荐）**：遵循 Rust 口径，写字段与整体拷贝安全，**仅读取字段要求 `unsafe`**；**B**：读写字段均要求 `unsafe` |
| **Q2** | `union` 字段允许的类型范围 | **A（推荐）**：允许所有非 `linear`、非引用/视图（`ref`/`Slice`/`Str`）、非 `never` 的普通值类型（标量、指针、`struct`/`union`、定长数组、`enum`），与 C 语义对齐；**B**：S1 仅允许标量、指针、POD `struct` 与定长数组，拒绝 `String` |
| **Q3** | S1 是否包含泛型 `union Name[T]` 与 `match` | **A（推荐）**：S1 仅支持非泛型 `union Name { ... }`，不支持 `match`；**B**：同步支持泛型 `type Name[T] = union { ... }` |

## 负面后果与缓解

- **底层未定义解释风险**：读取与最近写入不一致的 `union` 字段可能读到无意义位模式；通过强制 `unsafe` 块把责任边界显式暴露在源码中。
- **无法自动做类型判别**：需要带标签的变体时应使用 `enum`（ADR-0037）；`union` 仅用于零开销位重解释、硬件寄存器映射与 C ABI 互操作。
- **复用 `StructDef` 的注意点**：凡涉及结构体布局、字段偏移计算、字段访问、`check_definite_init`、`check_borrow_xor` 的读取点，都必须显式检查 `is_union`（符合 L2 自举护栏）。

## 复审触发条件

1. 需要支持 `type Name[T] = union { ... }` 泛型联合体时，复审 Q3；
2. 未来引入 `#[union]` 匿名嵌套字段语法或 C23 风格内联匿名 `union` 时，另开 ADR；
3. 需要为 `union` 字段提供自动位域打包（bitfields）时，由 §7.2 硬件打包位域独立 ADR 承接。

## 不变量合规检查

- **I-01（管线单向）**：合规，全部解析、布局与 `unsafe` 校验在前端/IR 生成阶段完成。
- **I-02（IR 平台无关）**：合规，复用现有聚合槽位与字段访问 IR 指令，无平台方言。
- **I-03（语义只解析一次）**：合规，所有偏移（恒为 0）与大小/对齐在前端一次算定。
- **I-05（双前端一致）**：合规，C11 与 L2 同步实施并过固定点。
- **I-06（测试覆盖）**：合规，实施卡将新增 `tests/union/` 覆盖正/边/负例。
- **I-07（文档不超前）**：合规，`Proposed` 期间不写入主干设计文档为既有能力。
- **I-10（ADR 先行）**：合规，获批前不改源码。
- **I-11（确定性）**：合规，布局与代码生成完全确定。
- **I-12（平台抽象）**：合规，不涉及宿主 OS API。
