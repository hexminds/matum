---
title: 引用类型 ref(T)/mut ref(T)、只读原始指针 pointer(immut T) 与 const 限定符
adr_id: ADR-0033
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0033 引用类型 `ref(T)`/`mut ref(T)`、只读原始指针 `pointer(immut T)` 与 `const` 限定符

## 状态

`Accepted`（2026-12-21 批准；三个开放项已裁定，见决策 8/9/10）

## 背景

- 当前语言只有 `pointer(T)`（FR-08），配合 `dereference(p)`、`address(x)`、`cast(pointer(T), x)`；可变性不进类型——能否写透由代码约定（`unsafe`）决定，无编译期约束。
- `design/architecture.md` §6.2.1 明示「只保留 `pointer(T)`，不引入引用类型」。
- 在 OS / UEFI / 内核与库代码场景，`pointer(T)` 无法静态表达「只读、借用而非可操纵地址」：出参 / 输入输出参数只能用裸指针，无法区分「借用」与「拥有、可空、可算术的地址」。
- 使用者 2026-12-21 裁定：引入引用类型，与原始指针**并存**（方案 1，对齐 Rust），采用 `ref(T)`（只读）/ `mut ref(T)`（可变），推翻 §6.2.1 的「无引用」结论。
- 使用者 2026-12-21 补充裁定：在引用/指针之外新增通用 `const` 限定符（不可重赋值绑定），使 `const pointer(T)`（不可重绑定指针，对应 C `T* const`）与 `const i32`（不可重赋值的整数）均可声明——把 C 里「一个 `const` 靠位置区分『不可写透』与『不可重绑定』」的歧义，用 `immut`（pointee 只读）与 `const`（绑定只读）两个词拆开。

## 约束

- 与 `pointer(T)` 语法对称：引用类型构造器沿用「单词 + 括号」形式（`ref(T)` / `mut ref(T)`）。
- **`const` 用作通用「不可重赋值」限定符**：`const T` 表示该类型的变量初始化后不可重赋值（对应 C 的 `const`：`const i32`、`const pointer(T)`、`const String` 均允许）；只读引用仍叫 `ref(T)`，不引入 C++ 的 `const T&` 命名。
- **只读 pointee 用 `immut`**：只读原始指针写作 `pointer(immut T)`（对应 `*const T`），`immut` 与 `mut` 成对。`immut`（pointee 只读，不可写透）与 `const`（绑定只读，不可重赋值）是两个正交轴，不混用。
- I-05：双前端同步（C11 前端 + L2 自举前端），固定点 SHA256 一致。
- I-02：不引入汇编文本；I-03：语义检查在 irgen 阶段一次性完成。
- 立即强制的「写透禁止」是**纯类型检查**，等价 C 的 `const T*` 级别，不需要别名分析。
- 不引入借用检查器（与 ADR-0032 一致，next-gen 远期项）；独占性留给后续借用检查器。
- 引用运行时表示与 `pointer(T)` 相同（x64 8 字节地址），**复用指针降级链路，不新增 IR 指令**。
- 本 ADR **不**重命名 `pointer`、**不**引入切片 `[]T`、**不**引入后缀解引用 `.*`——这些属 DESIGN-PTRREF 更大范围，超出本次。

## 目标语义（对齐 Rust）

| 类型 | 语义 | Rust 对照 |
| --- | --- | --- |
| `ref(T)` | 只读引用：不可写透 | `&T` |
| `mut ref(T)` | 可变引用：可写透 | `&mut T` |
| `pointer(T)`（保留） | 可变原始指针：可空、可算术、可写透 | `*mut T` |
| `pointer(immut T)`（新增） | 只读原始指针：可空、可算术、不可写透 | `*const T` |

`const` 是正交于上表的「不可重赋值」限定符，作用于任何类型的绑定：

| 原始指针 | 可写透 pointee | 只读 pointee |
| --- | --- | --- |
| 可重绑定 | `pointer(T)` | `pointer(immut T)` |
| 不可重绑定（`const`） | `const pointer(T)` | `const pointer(immut T)` |

非指针类型同理：`const i32` 只禁止「变量重赋值」，不涉及 pointee 写透语义。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| 1：`ref(T)` + `mut ref(T)`，与 `pointer(T)` 并存（对齐 Rust） | 直接映射 `&T`/`&mut T`，为借用检查预留形状；只读默认；与 `pointer(T)` 括号风格一致 | `mut ref` 为双词 | **采纳** |
| 2：C++ 式 `const T&` / `T&` | 与 C++ 一致 | `const T&` 把「只读视图」与「不可重赋值」混在一个前缀上；与括号风格不一致 | 否决 |
| 3：完整双轨制（`ref T`/`ptr T`/切片/`.*`，重命名 `pointer`→`ptr`） | 覆盖切片等更多能力 | 范围过大，触及 `pointer` 重命名与切片 | 否决（切分，本 ADR 只取引用子集） |

## 决策

1. 新增两个引用类型构造器：`ref(T)`（只读引用）与 `mut ref(T)`（可变引用），与 `pointer(T)` 同用括号语法；只读引用叫 `ref(T)`，不引入 C++ 式 `const T&` 命名。
2. **立即强制（无需借用检查器）**：
   - `ref(T)` 禁止写透：`dereference(r) = x` 在编译期报错——`ref(T)` 的 `deref` 结果不是可赋值左值。
   - `mut ref(T)` 允许写透。
   - 这是纯类型检查，等价于 C 的 `const T*` 级别，不需要别名分析。
3. **暂不强制（留给后续借用检查器）**：
   - 独占性：`mut ref(T)` 存活期间不得存在指向同一对象的其他引用。
   - 现阶段允许别名可变引用；将来加借用检查器时再收紧。
4. 语法已为借用检查预留形状：`ref(T)`/`mut ref(T)` 直接映射 `&T`/`&mut T`，届时无需改语法，只有依赖别名可变引用的代码开始报错。
5. 术语定死：
   - **写透** = `dereference(r) = x`（修改被指向对象）——`ref(T)` 禁止。
   - **重绑定** = `r = other`（修改引用指向谁）——默认可重赋值，`const` 禁止（见决策 10）。
6. 新增只读原始指针 `pointer(immut T)`（对应 Rust `*const T` / C `const T*`），与 `pointer(T)`（可变原始指针）并列，构成引用/指针四类：`ref(T)` / `mut ref(T)` / `pointer(T)` / `pointer(immut T)`。
   - `immut` 只出现在 `pointer(...)` 的类型实参位置，表示只读 pointee；不单独成类型声明（无 `immut i32`）、不出现在 `ref(...)`（`ref`/`mut ref` 已内建只读/可变）。`mut ref(immut T)`（自相矛盾）与 `pointer(immut immut T)`（重复）编译报错。
   - cast 纪律（纯类型检查，无需借用检查器）：`pointer(T)` → `pointer(immut T)` 免费宽化（隐式）；`pointer(immut T)` → `pointer(T)` 必须显式 `cast(pointer(T), p)`（窄化）。
7. 新增通用 `const` 限定符（不可重赋值绑定，对应 C 的 `const`）：
   - `const T` 表示「该类型的变量初始化后不可重赋值」：`const i32`、`const pointer(T)`（不可重绑定指针，对应 C `T* const`）、`const pointer(immut T)`（不可重绑定 + 只读 pointee，对应 C `const T* const`）、`const String` 等一律允许。
   - `const` 与 `immut` 正交：`const` 关「绑定能否重赋值」，`immut` 关「pointee 能否写透」。`const pointer(T)` 仍可写透（`dereference(p) = x` 合法），`pointer(immut T)` 仍可重绑定（`p = q` 合法）。
   - 冲突/重复形式报错：`const const T`（重复）。
   - `const` 仅作用于绑定重赋值，不改变类型运行时表示。编译期常量另立关键字 `comptime`（`comptime X: T = expr`，next-gen 规划），与 `const` 字面不同、无位置歧义。

8. 引用创建（开放项 4 裁定，2026-12-21）：新增具名内建 `borrow(x)` / `borrow_mut(x)`，与 `address`/`dereference` 同族（函数调用风格），作为引用创建语法：
   - `borrow(x)` → `ref(T)`（只读引用）；`borrow_mut(x)` → `mut ref(T)`（可变引用）。
   - 不复用 `address(x)`：`address` 语义为「取地址」，产出可空、可算术的 `pointer(T)`；`borrow`/`borrow_mut` 语义为「借用」，产出非空、纯借用的引用，字面即分家，避免「取地址」与「借用」语义混同。
   - 不采用 `ref x` / `ref(x)` 前缀：`ref(` 已被 ADR-0028 冻结为类型构造器符号（`ref(T)` 是类型），值位置复用 `ref(` 会让同一 token 序列在类型/值位置各指一义（类型 vs 借用），只能靠上下文区分；具名内建走 `address`/`dereference` 族，零歧义、零新语法类别。
   - `borrow(x)`/`borrow_mut(x)` 是**安全**操作（非空借用），不在 ADR-0032 的 `unsafe` 边界内；均要求 `x` 为左值；`borrow_mut(x)` 要求 `x` 为非 `const` 绑定（`const x` 下 `borrow_mut(x)` 报 `compile_error`）。
9. 解引用（开放项 2 裁定，2026-12-21）：引用解引用**保持显式 `dereference(r)`，不引入自动解引用**。对齐 Rust 的显式 `*r`（取值/赋值/算术必须显式 `*`）；Rust 的方法调用/字段访问自动解引用在 matum 无对应场景（`class` 方法 `self` 注入非「引用自动解引用」），不在本 ADR 引入。读 `dereference(r)`；写透 `dereference(r) = x`（仅 `mut ref(T)` 合法，见决策 2）。**`dereference` 作用于 `ref(T)`/`mut ref(T)` 是安全操作**（引用非空、纯借用），不受 ADR-0032 `unsafe` 约束；作用于 `pointer(...)` 仍须 `unsafe`（既有规则不变）。
10. 重绑定（开放项 1 裁定，2026-12-21）：引用绑定**默认可重赋值**（`r = other` 允许，改变指向）；`const` 限定符禁止重赋值（`const ref(T)` / `const mut ref(T)` 不可重绑定）。对齐 Rust：引用本身是值，能否改指向由绑定 mutability（matum 的 `const`）决定，与 pointee mutability（`ref`/`mut ref`）正交——`let r: ref(i32) = borrow(x); r = borrow(y);` 合法；`let r: const ref(i32) = borrow(x); r = borrow(y);` 报 `compile_error`。

## 开放项（已全部裁定，2026-12-21）

1. 引用是否可重绑定（reseatable）—— **已裁定**：默认可重赋值，`const` 禁止（决策 10）。
2. 引用解引用是显式 `dereference(r)` 还是自动解引用 —— **已裁定**：显式 `dereference(r)`，不自动解引用（决策 9）。
3. ~~`pointer(T)` 是否加只读/可变变体~~ —— **已裁定（2026-12-21）**：新增只读原始指针 `pointer(immut T)`（决策 6）与通用 `const` 限定符（决策 7）。
4. 引用如何创建 —— **已裁定**：`borrow(x)` / `borrow_mut(x)`（决策 8）。

## 理由

- 对齐 Rust：`ref(T)`/`mut ref(T)` 直接映射 `&T`/`&mut T`，借用检查器引入时无需改语法。
- 立即强制的写透禁止是纯类型检查，等价 C `const T*`，零借用检查器成本即可拿到「只读视图」保证。
- 复用指针降级链路，后端零改动（I-12 平台无关）：引用只是 irgen 层的类型修饰 + 语义检查。
- 只读默认（Rust 式）贴合系统编程「默认安全」，与 ADR-0032 的 `unsafe` 边界互补。

## 后果

- 正：只读/可变两档别名语义 + 编译期写透禁止，函数传参与出参意图更清晰。
- 负：新增 4 个关键字（`ref`/`mut`/`immut`/`const`）与类型构造器/限定符，lexer/parser/类型系统/irgen 都要改。
- 中性/后续义务：
  - `design/architecture.md` §6.2.1 需改写（推翻「只有指针、没有引用」的结论）；`design/keywords.md`、`design/design.md` 增补语法与语义（语言行为事实源）。
  - `docs/design/pointer-and-reference-design.md`（DESIGN-PTRREF，Draft）需说明与本 ADR 的子集关系：本 ADR 采纳其「安全引用」方向，否决 `ptr` 重命名/切片/`.*` 部分。
  - 三个开放项（重绑定、解引用语法、创建语法）已逐项裁定并回填（决策 8/9/10）：重绑定默认可重赋值（`const` 禁止）、解引用显式 `dereference(r)`（引用解引用为安全操作）、创建用 `borrow(x)`/`borrow_mut(x)`（安全）；第二切片任务卡按此实现。`pointer` 只读变体（决策 6）与 `const` 限定符（决策 7）已于 TC-0107 落地。
  - 新增 FR-32、术语表「引用 / 可变引用 / 只读原始指针 / 写透 / 重绑定 / const 限定符」、追踪矩阵行；`plan/roadmap.md`、`development-status.md` 记录。

## 不变量合规检查

| 不变量 | 影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 仍在 lexer→parser→module→irgen→backend→platform 单向链内 |
| I-02 | 是 | 不引入汇编文本，`src/ir/` 不新增平台方言 |
| I-03 | 是 | `ref(T)` 写透禁止检查在 irgen 一次性完成 |
| I-05 | 是 | 双前端同步 + 固定点复验 |
| I-06 | 是 | 新增 `tests/refs/` 正例 + `compile_error` 负例 |
| I-10 | 是 | 本 ADR 即该语言行为变更（L3）的授权记录 |
| I-12 | 否 | 引用复用指针降级链路，后端零改动 |

## 复审触发条件

- ~~开放项 1/2/4 任一裁定落地时，回填本 ADR~~ —— 已回填（2026-12-21，决策 8/9/10）。
- 引入编译期常量关键字 `comptime`（`comptime X: T = expr`，next-gen 规划）时，复审其与本 ADR `const` 类型限定符的语义边界（两者字面不同，无位置歧义）。
- 引入切片 `[]T` 或重命名 `pointer`→`ptr` 时，复审本 ADR 的「引用子集」边界。
- 引入借用检查/生命周期（next-gen）时，复审「暂不强制」的独占性条款。

## 关联

- 需求：FR-08（现有指针）、FR-32（新增，随本 ADR 落地）
- ADR：ADR-0032（`unsafe` 边界，与引用互补）、ADR-0028（单态化泛型，`ref(T[k])` 与泛型类型参数的交互待实现确认）
- 文档：`design/architecture.md` §6.2（待改写）、`design/keywords.md`、`design/design.md`、`design/pointer-and-reference-design.md`（Draft）
- 追踪矩阵：新增 FR-32 行（`traceability.md`）
