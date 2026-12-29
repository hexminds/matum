---
title: 内存模型 M3：借用独占性、非逃逸引用/视图、返回借用绑定与全局可变隔离
adr_id: ADR-0060
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# ADR-0060 内存模型 M3：借用独占性、非逃逸引用/视图、返回借用绑定与全局可变隔离

## 状态

`Accepted`（2026-12-30 用户批准，L3；按 M3a → M3b → M3c 三个切片逐卡实施；M3b 借用存活期定案采纳**函数内精简版 Polonius 级 CFG/loan 数据流**）

本 ADR 对应 [docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.2、§2.3、§4 与 [docs/04-tech-selection.md](../04-tech-selection.md) §7.3、§7.4、§7.8 规划的 **切片 M3**，承接已落地的 M1（[ADR-0058](./0058-definite-init-and-errdefer.md) / `TC-0260`）、M2（[ADR-0059](./0059-linear-resources.md) / `TC-0261`）及 L2 前置拆模（`TC-0263`：`compiler/src/sema_mem.mtm`）。

**范围边界**：本 ADR **覆盖** B1（非逃逸第二类引用）、G1～G3（全局可变状态 `unsafe` 隔离）、XOR 可变独占检查（含同结构体非重叠字段拆分借用与 `linear` 消费冻结联动）、R1（返回借用隐式绑定输入引用）、以及 V1（内置非逃逸借用视图与存量平滑迁移路径）；**不含** `NonBlockingAllocator`、`Arena-1/2`、`MaybeUninit(T)`、五档原子序、切片边界检查消除与 SSA `noalias` 标记发射（归 M4 / ADR-0029）。

## 背景

以下均为已核实事实，不含结论：

1. **M1 与 M2 已落地**：双前端已完成局部变量确定性初始化 + `errdefer`（`TC-0260`）以及 `linear` 线性资源标记、三态消费检查与零指令 `linear_into_raw`/`linear_from_raw`（`TC-0261`）。
2. **L2 静态分析已独立拆模**：`TC-0263` 已将 C4 局部逃逸分析、`linear` 声明检查与三态确定性初始化/消费检查抽离至 `compiler/src/sema_mem.mtm`（13 模块固定点一致），解决了 `memory-model-plan.md` §3.2 暗礁 1。
3. **当前引用仍无独占与逃逸禁令**：[ADR-0033](./0033-reference-types.md) 已实现 `ref(T)` / `mut ref(T)` / `borrow(x)` / `borrow_mut(x)`，但明确将「独占性」与「别名可变引用检查」留给后续借用检查器。当前代码允许：
   - 将 `ref(T)` / `mut ref(T)` 存入自定义 `struct`/`class` 字段或全局变量；
   - 同一对象同时存活多个 `mut ref(T)`，或在持有 `ref(T)` 期间修改或消费原对象；
   - 安全区直接读写裸可变全局变量，引发并发/中断数据竞争与破坏 `noalias` 前提。
4. **存量预置库中的切片视图**：`src/lib/memory.mtm`、`buffer.mtm`、`core.mtm` 及既有测试中的 `Slice`/`Str` 目前为普通 POD `struct`（见 `memory-model-plan.md` §3.2 暗礁 2），若在 M3 第一刀直接禁止所有 `Slice`/`Str` 存入结构体字段，会大面积破坏存量代码与固定点。
5. **与 `linear` 的交互缺口**：`ADR-0059` 的复审触发条件明确指出，M3 落地时须收紧「活跃借用存活期间禁止消费被借用线性变量」的冻结规则。

## 约束

- **I-01**：所有借用/独占/逃逸/全局隔离检查均在前端语义/irgen（C11 `src/ir/irgen.c`）与 L2 `compiler/src/sema_mem.mtm` 中完成，不引入反向依赖。
- **I-02**：`src/ir/` 不新增平台方言或运行时指令；本 ADR 全部规则均为纯编译期静态检查。
- **I-03**：借用与全局隔离检查在前端一次性完成，代码生成阶段不做二次别名推断。
- **I-05**：C11 与 L2 双前端实现完全一致的规则与诊断文案；L2 13 模块固定点 SHA256 一致。
- **I-06**：须覆盖正例与 `compile_error` 负例，所有负例断言具体诊断文案片段。
- **I-10**：涉及借用语义收紧与语言规则变更（L3），须本 ADR 批准为 `Accepted` 后方可开卡写实现代码。
- **零运行时开销**：不引入运行期借用计数、RC/RefCell 或 `'a` 生命周期擦除以外的任何元数据。
- **确定性（P-01）**：借用存活期、冲突检测与返回绑定分析严格按词法序与局部控制流确定。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：B1 非逃逸第二类引用（无 `'a`）+ **函数内精简版 Polonius CFG/loan 数据流借用检查**（XOR 可变独占）+ R1 隐式返回借用绑定 + G1～G3 全局隔离 + V1 独立迁移切片（M3a → M3b → M3c） | 彻底省去全局 `'a` 生命周期求解器；与 C1 `linear` 天然互补；零运行时开销；借用存活期达到路径敏感天花板（顺序、先查再改、条件返回借用/否则修改全通过）；分 M3a/M3b/M3c 切片可控化解暗礁 2 | 实现量约为 NLL-lite 的 3～5 倍，C11 与 L2 `sema_mem.mtm` 须同步维护函数内最小 CFG、loan 关系表与不动点迭代；自定义结构体仍不能存 `ref`/`Slice`/`Str` | **采纳** |
| **A'（未采纳）**：同 A，但借用存活期退化为「声明块词法作用域」或「NLL-lite 末次使用释放」 | 实现更简单，代码量更少 | 词法作用域在顺序代码和先查再改场景大量误伤，逼程序员手写 `{ ... }` 块；NLL-lite 虽通过前两例，但在「一条分支返回借用、另一条分支修改原对象」的经典场景仍保守报错 | 否决，理由：用户拍板追求更好的路径敏感借用体验，且不引入 `'a` 的复杂度上限仍可控（详见 [memory-model-plan.md](../plan/memory-model-plan.md) §2.2.1 三例对比） |
| **B**：引入显式生命周期参数 `'a`（类 Rust borrow checker） | 允许自定义结构体持借用字段并表达多参数独立生命周期 | 需全局生命周期推断与型变求解，双前端（含 L2 自举）维护与固定点调试成本剧增 | 否决，理由：违背「极简双前端可维护」与「带着镣铐跳舞」理念 |
| **C**：一步到位将所有 M3 特性（含 V1 禁止存量 `Slice`/`Str` 入结构体）放进单个大任务卡 | 少开两张卡 | 存量预置库与 600+ 测试迁移面与借用检查器 bug 高度耦合，难以定位固定点差异 | 否决，理由：工程风险不可控，直接撞上 `memory-model-plan.md` §3.2 暗礁 2 |
| **D**：不做 XOR 独占检查，仅保留 `ref(T)` 禁止写透（停留在 ADR-0033） | 零新限制 | 无法编译期拦截容器扩容 UAF、借用期间线性消费与别名写冲突，且无法为 ADR-0029 SSA 提供 `noalias` 数学前提 | 否决，理由：违背安全与优化硬指标 |

## 决策

采纳方案 A，按 **M3a → M3b → M3c** 三个独立切片落地。可执行契约如下：

### 决策 1（M3a）：B1 非逃逸第二类引用

1. `ref(T)` 与 `mut ref(T)` 为**第二类非逃逸类型**，仅允许出现在：
   - 函数/方法参数类型；
   - 函数体内的局部变量与局部借用表达式；
   - 函数返回值（受决策 4 的 R1 约束）。
2. **禁止存入结构体/类字段**：声明 `struct` 或 `class` 字段类型为 `ref(...)`、`mut ref(...)` 或含此类元素的定长数组时，报 `compile_error`：
   - `reference type cannot be stored in struct field '<field>'`
3. **禁止作为全局变量**：声明顶层全局变量类型为 `ref(...)` 或 `mut ref(...)` 时，报 `compile_error`：
   - `reference type cannot be used in global variable '<name>'`
4. **禁止作为泛型容器的持久元素（过渡/边界）**：若 `ref(T)` / `mut ref(T)` 被实例化进包含存储字段的参数化类型 `type Box[T] = struct { val: T }`，同样触发第 2 条诊断。

### 决策 2（M3a）：G1～G3 全局可变状态隔离

1. **G1（只读 `const` 全局）**：`const` 全局变量在安全区可直接读取（零额外指令，禁止写入与 `borrow_mut`）。
2. **G2（裸可变全局限 `unsafe`）**：未标记 `const` 的顶层可变全局变量，在 `unsafe` 块/函数外禁止直接读取、写入、取地址（`address(g)`）或借用（`borrow(g)` / `borrow_mut(g)`），报 `compile_error`：
   - `access to mutable global '<name>' requires unsafe block`
3. **G3（并发安全封装）**：在标准库层规划 `Atomic*`、`SpinLock(T)`、`IrqCell(T)`、`OnceInit(T)` 封装；安全区共享可变状态须经这些封装访问（内部以极小受控 `unsafe` 访问，外部暴露安全借用）。本切片仅冻结编译器对裸可变全局的 `unsafe` 拦截规则，具体封装类型可随 M3a/后续标准库切片补齐。
4. **兼容性提示**：M3a 开工前须盘点既有 `tests/` 中在安全区直接读写裸可变全局的用例，必要时显式包裹 `unsafe`（或仅在确认是合法演示测试时按 `ADR-0032` 口径更新），不得静默削弱安全边界。

### 决策 3（M3b）：XOR 可变独占检查（函数内精简版 Polonius CFG/loan 数据流）

在 C11 `src/ir/irgen.c` 与 L2 `compiler/src/sema_mem.mtm` 中实现**函数内路径敏感的精简版 Polonius 数据流借用检查**（不含 `'a` 生命周期参数与跨函数推断，仅追踪局部 loan 集合）：

1. **核心数据流模型（三张函数内关系表，迭代至不动点）**：
   - 每个 `borrow(x)` / `borrow_mut(x)` 分配唯一局部 `loan_id`（附带可变性 `Shared` / `Mut` 与规范化路径 `place`）；
   - **`loan_issued_at(point, loan)`**：程序点 `point` 发出借用 `loan`；
   - **`subset(origin1, origin2, point)`**：赋值、重借用或调用返回借用（R1）将 `origin1` 的来源借用集合传播给 `origin2`（如 `r2 = r1;`、`let p = get(borrow(m));`）；
   - **`loan_live_at(point, loan)`**：按**每条控制流路径独立**计算——若某个 `origin` 在 `point` 之后沿可达路径仍可能被读取或返回，则其关联的 `loan` 在 `point` 存活；否则立刻死亡。
   - **冲突检测**：在每个程序点检查新发出的借用/直接访问/直接赋值/线性消费是否与当前 `loan_live_at` 集合中的活跃 `loan` 在重叠路径上冲突。
   - **优势边界**：完整支持 ① 顺序末次使用后释放、② 先只读查再修改（`if` 分支未使用借用）、③ 条件返回借用/否则修改原对象（经典 Polonius 例题，路径 A 上 `loan` 随 `return` 流出，路径 B 上 `loan` 立即死亡），详见 [memory-model-plan.md](../plan/memory-model-plan.md) §2.2.1。
   - **冲突矩阵**（作用于同一根路径 `place`）：
     - 已存在活跃 `mut ref` 时，禁止再创建任何 `borrow(x)` 或 `borrow_mut(x)`，禁止直接读/写 `x`（须通过该 `mut ref` 访问）。
     - 已存在活跃 `ref` 时，禁止创建 `borrow_mut(x)` 或直接写 `x`（允许再创建只读 `borrow(x)` 和直接读 `x`）。
   - 诊断文案：
     - `cannot mutably borrow '<place>' while it is already borrowed`
     - `cannot immutably borrow '<place>' while it is mutably borrowed`
     - `cannot access '<place>' while it is mutably borrowed`
     - `cannot assign to '<place>' while it is borrowed`
2. **同结构体非重叠字段拆分借用**：
   - 借用路径按 `base(.field)*` 规范化表示。
   - 若两个路径共享同一根 `base` 但在某个字段层级分叉（如 `s.a` 与 `s.b`），判定为**不相交（disjoint）**，允许同时持有 `borrow_mut(s.a)` 与 `borrow_mut(s.b)`。
   - 若一个路径是另一个路径的前缀（如 `s` 与 `s.a`），判定为**重叠（overlapping）**，按冲突矩阵拦截。
   - 对数组/切片元素下标借用 `a[i]` 与 `a[j]` 保守视作可能重叠（同根 `a`），不在 M3b 引入符号索引证明。
3. **与 M2 `linear` 线性消费冻结联动**（回应 ADR-0059 复审触发条件）：
   - 若变量 `x`（或其子字段路径）当前存在活跃 `borrow` 或 `borrow_mut`，禁止对 `x` 执行消费操作（移动赋值、按值传参、`return x`、`linear_into_raw(x)`），报 `compile_error`：
     - `cannot consume linear variable '<name>' while it is borrowed`
4. **函数调用实参别名检查**：
   - 同一次调用中若出现对同一根/重叠路径的 `mut ref` 实参与另一个 `ref`/`mut ref` 实参（如 `foo(borrow_mut(x), borrow(x))`），直接按冲突矩阵报错。
5. **与 `unsafe` 原始指针的边界**：
   - 原始指针 `pointer(T)` / `pointer(immut T)` 的解引用与算术受 `unsafe` 管辖，**不**纳入安全借用冲突表（程序员在 `unsafe` 内自负别名责任）。

### 决策 4（M3b）：R1 返回借用隐式绑定输入引用

不引入 `'a` 生命周期语法：

1. 若函数返回类型为 `ref(T)` 或 `mut ref(T)`（或 M3c 的内置非逃逸视图）：
   - **必须**绑定至该函数的输入引用参数（至少有一个 `ref`/`mut ref` 形参），且仅允许返回源自形参引用（或其字段/派生借用）的引用；
   - 结合既有 C4 局部逃逸检查（TC-0181），继续严禁返回指向局部变量或临时值的引用；
   - 无任何引用形参却声明返回 `ref(T)` / `mut ref(T)` 的函数，报 `compile_error`：
     - `cannot return reference without an input reference parameter`
2. **调用点借用传递**：
   - 当调用 `let r = get(borrow(container), key);` 或 `let m = get_mut(borrow_mut(container), key);` 时，返回值 `r` / `m` 的借用活跃期默认保守绑定至该次调用的**全部**兼容输入引用实参；
   - 因此在 `r` / `m` 存活期间，`container` 维持对应的共享/独占借用状态，从源头拦截 `let p = get(borrow(v), 0); push(borrow_mut(v), x); use(p);` 这类扩容 UAF。

### 决策 5（M3c）：V1 内置非逃逸借用视图与存量平滑迁移

1. 将安全借用视图 `Slice(T)`、`mut Slice(T)` 与 `Str` 提升为编译器内置的非逃逸借用视图类型（底层仍为 `{ptr, len}` 胖指针，零额外运行期字段）。
2. 在 M3c 切片中，内置借用视图享有与 `ref(T)`/`mut ref(T)` 完全相同的 **B1（非逃逸）+ XOR（独占）+ R1（返回借用绑定）** 保护。
3. **存量平滑迁移路径（化解暗礁 2）**：
   - 在 `core`/`alloc` 中显式保留/提供 `RawSlice(T)` 与 `RawStr`（POD 结构体，仅供 `unsafe` 持久化、FFI 与自举内部缓冲结构使用，解引用/转安全视图须经 `unsafe`）；
   - 将既有预置库与自举代码中必须存入结构体字段的 `Slice`/`Str` 迁移为 `RawSlice`/`RawStr` 或索引区间 `(off, len)`；
   - 迁移完成后，再将 `Slice`/`Str` 切换为强制受 B1 约束的内置视图。

### 决策 6：双前端诊断文案（逐字一致）

| 切片 | 触发场景 | 诊断文案 |
| --- | --- | --- |
| M3a | 结构体/类字段含引用类型 | `reference type cannot be stored in struct field '<field>'` |
| M3a | 全局变量为引用类型 | `reference type cannot be used in global variable '<name>'` |
| M3a | 安全区访问裸可变全局 | `access to mutable global '<name>' requires unsafe block` |
| M3b | 已借用期间再可变借用 | `cannot mutably borrow '<place>' while it is already borrowed` |
| M3b | 已可变借用期间再只读借用 | `cannot immutably borrow '<place>' while it is mutably borrowed` |
| M3b | 已可变借用期间直接访问 | `cannot access '<place>' while it is mutably borrowed` |
| M3b | 已借用期间直接赋值 | `cannot assign to '<place>' while it is borrowed` |
| M3b | 活跃借用期间消费线性变量 | `cannot consume linear variable '<name>' while it is borrowed` |
| M3b | 无引用形参却返回引用 | `cannot return reference without an input reference parameter` |

## 理由

1. **完整闭环内存访问安全**：在 M1（防未初始化、防早退泄漏）和 M2（防资源泄漏、防 Double-Free、防 Use-After-Move）之上，M3 补齐了防别名写冲突、防容器扩容 UAF、防悬空引用/切片与防裸全局竞争的最后一块安全拼图。
2. **零 `'a` 复杂度的可行平衡**：B1 + R1 覆盖了 OS/UEFI 与容器 API 中绝大多数借用场景，同时把双前端借用检查复杂度牢牢控制在函数内局部静态分析范围（`compiler/src/sema_mem.mtm`）。
3. **三切片拆解控制风险**：M3a 几乎零存量冲击；M3b 集中攻克借用冲突矩阵与非重叠字段拆分；M3c 单独消化预置库 `Slice`/`Str` 迁移，每切片均可独立通过 `verify.py --bootstrap`。
4. **为 ADR-0029 SSA `noalias` 奠基**：XOR 独占与 G1～G3 隔离为后续 M4 优化遍提供了严格的数学无别名保证。

## 后果

- **正面**：
  - 编译期拦截悬空引用逃逸、可变/只读别名冲突、容器扩容 UAF、借用期消费线性资源与裸可变全局误用；
  - 零运行时开销、零新关键字；
  - 清晰衔接 M4 的 `Arena-1` 只读游标与 SSA `noalias` 优化。
- **负面**：
  - 存量代码中依赖「结构体存 `ref`」、「安全区直接读写裸可变全局」或「别名可变引用」的写法将触发编译错误，须在对应切片中迁移或包裹 `unsafe`；
  - 函数内精简版 Polonius 数据流实现量高于词法/NLL-lite（约为 NLL-lite 的 3～5 倍），C11 与 L2 `sema_mem.mtm` 均须维护最小 CFG 节点、`loan`/`subset`/`loan_live_at` 关系表与确定性不动点迭代；
  - M3c 迁移 `Slice`/`Str` → `RawSlice`/`RawStr` 涉及预置库与部分存量测试改动。
- **中性 / 后续义务**：
  - 批准后按 M3a → M3b → M3c 逐卡实施，每张卡均须同步 `docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md` 与对应 `tests/` 套件，并通过 `python tools/verify.py --bootstrap`。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 检查均位于单向管线前端（C11 `irgen` / L2 `sema_mem.mtm`） |
| I-02 | 否 | 纯前端静态语义检查，不向 `src/ir/` 引入平台方言 |
| I-03 | 是 | 借用/独占/全局隔离检查在前端一次性完成 |
| I-04 | 否 | 不影响外部汇编器与链接器出口 |
| I-05 | 是 | C11 与 L2 双前端同步实现，13 模块固定点 SHA256 一致 |
| I-06 | 是 | 每切片均配正例与 `compile_error` 负例，负例断言具体诊断文案片段 |
| I-07 | 是 | 已批准为 `Accepted`；各切片实现落地前不得写成既有能力 |
| I-08 | 是 | 本 ADR 初始版本 `0.1`，索引文件同步 `+0.1` |
| I-09 | 否 | 不涉及生成物作为事实源 |
| I-10 | 是 | 本 ADR 即为 M3 语言规则变更（L3）的前置决策提案 |
| I-11 | 是 | 批准并开卡实施时同步 FR 与 `docs/07-traceability.md` |
| I-12 | 否 | 后端代码零改动 |

## 复审触发条件

- **M3b 函数内 Polonius 实现复杂度或双前端不动点差异超预期**：允许先将 M3b 拆分为 `M3b-1`（最小 CFG 与 `loan`/`subset`/`loan_live_at` 关系表 + 基础 XOR 冲突检测）与 `M3b-2`（非重叠字段拆分、R1 调用点传播与 `linear` 冻结联动），以控制单卡验证面。
- **M3c 存量迁移面超出预期**：若 `tests/` 或预置库中依赖 `struct` 持有 `Slice`/`Str` 的位置难以在单卡内收敛，允许将 M3c 拆分为 `M3c-1`（引入 `RawSlice`/`RawStr` 并迁移）与 `M3c-2`（开启内置视图 B1/XOR 门禁）。
- **M4（`Arena-1` 只读游标分配 & SSA `noalias`）落地时**：复审 `ref(Arena)` 连续分配与 XOR 规则的配合契约，确认标准库内部受控 `unsafe` 边界清晰。

## 关联

- 规划与选型依据：[docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.2、§2.3、§3.2、§4、[docs/04-tech-selection.md](../04-tech-selection.md) §7.3、§7.4、§7.8
- 前置 ADR：[ADR-0032](./0032-unsafe-boundary.md)（`unsafe` 边界）、[ADR-0033](./0033-reference-types.md)（引用与 `borrow`/`borrow_mut`）、[ADR-0058](./0058-definite-init-and-errdefer.md)（M1）、[ADR-0059](./0059-linear-resources.md)（M2）
- 后续切片：M4（`NonBlockingAllocator`、`Arena-1/2`、`MaybeUninit(T)`、五档原子序、边界检查与 SSA `noalias` 衔接，待另开 ADR）
