---
title: 内存模型 M2：linear 线性资源标记、三态消费检查与跨边界原语
adr_id: ADR-0059
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0059 内存模型 M2：`linear` 线性资源标记、三态消费检查与跨边界原语

## 状态

`Accepted`（2026-12-30 用户批准，L3；待开任务卡实施）

本 ADR 对应 [docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §4 与 [docs/technology-selection.md](../technology-selection.md) §7.8 规划的 **切片 M2**，是 Matum 销毁与所有权模型（C1）的核心契约，承接已落地的 M1（[ADR-0058](./0058-definite-init-and-errdefer.md) / `TC-0260`）。

**范围边界**：本 ADR **只覆盖** `linear` 类型标记语法与传染性规则、在 M1 两态初始化检查上扩展的三态消费检查（`Uninit` / `Init` / `Consumed`）、分支/循环汇合消费一致性、`defer`/`errdefer` 线性消费终点联动、以及零指令跨边界原语 `linear_into_raw` / `linear_from_raw`；**不含** `mut ref(T)` 独占性检查、B1/V1/R1、结构体非重叠字段拆分借用与 G1～G3 全局隔离（归 M3）、**不含** `NonBlockingAllocator`、`Arena-1/2` 与 `MaybeUninit(T)`（归 M4）、**不含** 隐式 Drop、运行期 Drop Flag 或栈展开（已由选型 C1 永久排除）。

## 背景

以下均为已核实事实，不含结论：

1. [ADR-0058](./0058-definite-init-and-errdefer.md)（`TC-0260`）已在 C11 与 L2 双前端落地 M1：局部变量的确定性初始化检查（`check_definite_init` 两态前向 CFG）与共享 LIFO 栈的 `errdefer` 错误早退清理；双前端固定点与全量测试均已通过。
2. [docs/technology-selection.md](../technology-selection.md) §7.2 与 [docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.1 已定案采用 **C1（POD 自由丢弃 + `linear` 资源显式消费 + `defer`/`errdefer` 联动，零 Drop Flag、无隐式 Drop）**。
3. 当前双前端对持有堆缓冲、页表、锁守卫、DMA 映射、文件句柄等资源的类型没有任何编译期消费约束，无法静态拦截资源泄漏、重复释放（Double-Free）或所有权移交后的再次使用（Use-After-Move）。
4. `src/types.h` 已落地 interned `TypeId` / `TypeTable`（[ADR-0057](./0057-typeid-type-table.md)），当前 `TypeDesc` 仅含 `kind`、`inner`、`index`、`len`、`name`，尚无线性属性字段。
5. 已核实双前端词法表（`src/tokens.h`、`compiler/src/tokens.mtm`）目前均未占用 `linear` 关键字。
6. `compiler/src/codegen_x64.mtm` 目前为单文件体量较大模块（见 `memory-model-plan.md` §3.2 暗礁 1）；M2 可在现有 `check_definite_init` 挂载点上增量扩展，但 M3 进入复杂借用检查前需独立拆模。

## 约束

- **I-01**：`linear` 属性解析与三态消费分析均在前端语义/`irgen`（C11）及 `codegen`（L2）阶段完成，不引入反向依赖。
- **I-02**：`src/ir/` 不新增平台方言或新运行时指令；线性约束与 `linear_into_raw` / `linear_from_raw` 均为纯编译期语义，不改变目标代码形态。
- **I-03**：线性检查在前端一次性完成，发射阶段不做二次所有权推断。
- **I-05**：C11 与 L2 双前端实现完全一致的语法、传染性规则、三态数据流规则与诊断文案；12 模块固定点 SHA256 一致。
- **I-06**：须覆盖正例与 `compile_error` 负例，所有负例断言具体诊断文案片段。
- **I-10**：涉及新增语言关键字与类型规则（L3），须本 ADR 批准为 `Accepted` 后方可写实现代码。
- **零运行时开销**：不得在栈上或结构体内部插入任何隐式布尔标志位（无 Drop Flag）；不得自动发射任何隐式析构函数调用；`linear_into_raw` / `linear_from_raw` 生成 0 条机器指令。
- **确定性（P-01）**：三态前向数据流与分支/循环检查严格按源码词法序确定。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：显式 `linear` 类型标记 + 聚合传染性 + 三态前向 CFG 检查（`Uninit` / `Init` / `Consumed`）+ `defer`/`errdefer` 联动 + 零指令 `linear_into_raw` / `linear_from_raw` | 零运行时开销、无 Drop Flag；原生支持显式 `Allocator` 的 `v.deinit(alloc)` 与可失败清理 `Result`；直接复用 M1 的 `check_definite_init` 与 `defer`/`errdefer` LIFO 基础设施；双前端实现边界清晰 | 新增保留关键字 `linear`；分支消费不一致时强制程序员重构（要求显式平衡分支或使用 `defer`/`errdefer`）；聚合字段包含线性成员必须显式标注 | **采纳** |
| **B**：仿射类型 + 隐式 `drop(self)`（类 Rust） | 局部人体工学更接近通用应用语言，支持条件单分支隐式释放 | 隐式 `drop(self)` 无法传 `Allocator` 参数（迫使内核容器内嵌 8 字节指针膨胀）；无法返回清理错误 `Result`；条件消费需在栈上插入运行期 Drop Flag | 否决，理由：违背显式 `Allocator`（ADR-0034）、可失败清理与零运行时开销硬指标 |
| **C**：不引入 `linear` 类型，仅依赖程序员自觉使用 `defer` / `errdefer` | 零新关键字，零类型系统改动 | 编译器无法发现漏写 `defer`、Double-Free 或 Use-After-Move；内核/UEFI 资源泄漏风险不可静态消除 | 否决，理由：无法满足「强编译期静态检测」核心目标 |
| **D**：引入运行期线性标志位（Drop Flag）以放宽分支汇合一致性 | 允许 `if cond { consume(x); }` 这类非对称消费 | 栈帧膨胀、插入隐藏分支指令，且掩盖控制流所有权不一致的逻辑缺陷 | 否决，理由：违背零 Drop Flag 与「带着镣铐跳舞」显式契约 |

## 决策

采纳方案 A。可执行契约拆分为以下七部分：

### 决策 1：`linear` 词法与类型标记

1. 新增保留关键字 `linear`（C11 `TOK_LINEAR` / L2 `TK_LINEAR`）。
2. 允许的类型声明形态：
   - `linear struct Name { ... }`
   - `linear enum Name { ... }`
   - 参数化类型别名/结构体：`linear type Name[T] = struct { ... }`
3. 类型元数据承载：C11 在结构体/枚举符号记录与 `src/types.h` 的 `TypeDesc` 中新增 `is_linear` 标志位；L2 在对应类型元数据表中同步挂载同名布尔标记。
4. `linear` 修饰的类型为**线性类型**；未标注且不含线性成员的类型为普通 POD 类型，保持既有自由复制与作用域自然丢弃行为。

### 决策 2：线性传染性规则（Contagion）与禁止项

1. **显式声明传染性**：
   - 若 `struct` 的任一字段类型为线性类型，外层 `struct` 必须显式标注 `linear`；否则报 `compile_error`：`struct '<name>' contains linear field '<field>' and must be declared linear`。
   - 若 `enum` 的任一变体负载类型为线性类型，外层 `enum` 必须显式标注 `linear`；否则报 `compile_error`：`enum '<name>' contains linear payload in variant '<variant>' and must be declared linear`。
   - 固定长度数组元素为线性类型时，该数组类型自动继承线性性（`is_linear = true`）。
2. **禁止隐式复制与裸全局存储**：
   - 线性值在赋值、传参、返回中一律按**移动（Move）**处理，禁止隐式 Copy。
   - 禁止直接声明类型为线性类型的全局变量（编译期静态检查无法保证程序退出时的唯一消费点）；全局静态资源句柄须经 `unsafe` 或先经 `linear_into_raw` 转为裸句柄后存放。
   - 若普通 `struct` 内部确实需要暂存已被硬件/FFI 接管的裸地址，应使用 `linear_into_raw` 后的 `pointer(T)` / 整数句柄，而非线性类型本身。

### 决策 3：三态前向数据流格（`Uninit` / `Init` / `Consumed`）

在 M1 `check_definite_init`（C11 `src/ir/irgen.c` / L2 `compiler/src/codegen_x64.mtm`）的既有函数级前向 CFG 骨架上，将局部变量状态从两态扩展为三态：`Uninit (0)`、`Init (1)`、`Consumed (2)`。

1. **初始状态**：
   - 函数参数初始状态为 `Init`（线性参数在函数体内**必须**被消费一次或按返回值移交）。
   - `let x: T;` → `Uninit`；`let x: T = expr;` → 检查 `expr` 后置 `x = Init`。
2. **消费事件（`Init` → `Consumed`）**：
   - 将 `x` 作为实参按值传给函数/方法；
   - `let y = x;` 或 `y = x;`（`x` 位于右值）；
   - `return x;` 或 `return Ok(x);` / `return Err(x);`；
   - `unsafe { linear_into_raw(x) }`；
   - `match x { ... }` 对线性枚举按值解构（至少一个负载被移出或整个枚举被消费）。
   - 对已处于 `Consumed` 状态的变量再次读取、借用或消费，报 `compile_error`：`use of consumed linear variable '<name>'`。
3. **非消费使用**：
   - `borrow(x)` / `borrow_mut(x)` 以及通过引用访问字段/方法均**不**改变 `x` 的 `Init` 状态（但若 `x` 处于 `Uninit` 或 `Consumed`，直接报错）。
4. **覆盖赋值规则**：
   - 对处于 `Init` 状态的 `linear` 变量执行覆盖赋值 `x = new_val;`，报 `compile_error`：`cannot overwrite unconsumed linear variable '<name>'`。
   - 对处于 `Uninit` 或 `Consumed` 状态的 `linear` 变量执行赋值，合法并将状态置为 `Init`。
5. **作用域退出检查**：
   - 离开声明 `x` 的词法块或触发 `return` 时，若 `linear` 变量 `x` 处于 `Init` 状态且未被当前退出路径的有效 `defer`/`errdefer` 承诺消费，报 `compile_error`：`linear variable '<name>' is not consumed before scope exit`。
6. **控制流汇合一致性**：
   - **`if / else` 与 `match`**：所有可达分支汇合到同一后续点时，每个外层 `linear` 变量的状态必须**完全一致**（全 `Uninit`、全 `Init` 或全 `Consumed`）；任一分支不同（如单分支 `if c { free(x); }`），报 `compile_error`：`linear variable '<name>' has inconsistent consumption state across branches`。
   - 必定终止的分支（`return`、`break`、`continue`、`panic`）在分支自身退出时已完成退出检查，不参与后续汇合点状态比较。
7. **循环规则**：
   - 在 `while` / `for` 循环体内消费外层声明的 `linear` 变量且未在同一迭代末尾将其重新置为 `Init`，报 `compile_error`：`cannot consume outer linear variable '<name>' inside loop`（避免循环多次造成 Double-Free 或零次造成泄漏）。
   - 循环体内声明的局部 `linear` 变量，在迭代末尾、`break` 与 `continue` 路径上均须完成消费检查。

### 决策 4：与 `defer` / `errdefer` 的消费终点联动

复用 M1（ADR-0058）共享 LIFO 栈中的 `DEFER_ALWAYS` / `DEFER_ON_ERR` 标记：

1. **`defer` 承诺**：若 `defer` 语句体中包含对 `x`（状态为 `Init`）的消费操作，则在 `x` 存活的后续词法块中，标记 `x` 已有 `DEFER_ALWAYS` 消费终点。
   - **正常退出与错误早退**均视为合法已消费；
   - 注册之后在普通控制流路径上若再次消费 `x`，报 `compile_error`：`linear variable '<name>' is already consumed by defer`。
2. **`errdefer` 承诺**：若 `errdefer` 语句体中包含对 `x`（状态为 `Init`）的消费操作，则标记 `x` 已有 `DEFER_ON_ERR` 消费终点。
   - **错误早退路径**（`?` 命中 `Err`、`return Err(...)` 及动态 `Result` 的 `Err` 分支）视为合法已消费；
   - **正常路径**（如 `return Ok(x);`）不受 `errdefer` 阻止，且仍要求在 `Ok` 返回前显式消费或移交 `x`（典型多步构造：`let a = alloc()?; errdefer free(a); let b = alloc()?; return Ok(Pair { a, b });`）；
   - 注册之后若在普通路径上再次调用 `free(x)` 而未将其返回或撤回（仅在确认不会触发 `Err` 早退的终末 `return Ok(...)` 除外），报 `compile_error`：`linear variable '<name>' is already consumed by errdefer`。

### 决策 5：跨 `unsafe` / FFI / 硬件边界原语

在 `unsafe` 块（[ADR-0032](./0032-unsafe-boundary.md)）内提供两个纯编译期零指令转换内建原语：

1. **`linear_into_raw(res)`**：
   - 将线性值 `res` 的状态从 `Init` 推进为 `Consumed`；
   - 产出其底层表示（原始指针或整数句柄，视类型定义/单字段封装而定）；
   - 代码生成阶段直接透传底层值，**0 条额外机器指令**。
2. **`linear_from_raw(raw)`**：
   - 将底层裸值/句柄包装并标记为受追踪的线性值（结果类型为对应 `linear` 类型）；
   - 代码生成阶段直接透传底层值，**0 条额外机器指令**。
3. 在 `unsafe` 块外调用上述两个原语时，沿用 ADR-0032 诊断机制直接报错拒绝。

### 决策 6：双前端诊断文案（逐字一致）

| 触发场景 | 诊断文案 |
| --- | --- |
| `struct` 含线性字段但未标 `linear` | `struct '<name>' contains linear field '<field>' and must be declared linear` |
| `enum` 含线性负载但未标 `linear` | `enum '<name>' contains linear payload in variant '<variant>' and must be declared linear` |
| 使用或再次消费已消费线性变量 | `use of consumed linear variable '<name>'` |
| 覆盖尚未消费的线性变量 | `cannot overwrite unconsumed linear variable '<name>'` |
| 退出作用域/返回时未消费线性变量 | `linear variable '<name>' is not consumed before scope exit` |
| 分支汇合时消费状态不一致 | `linear variable '<name>' has inconsistent consumption state across branches` |
| 循环内消费外层线性变量 | `cannot consume outer linear variable '<name>' inside loop` |
| 已注册 `defer`/`errdefer` 后重复消费 | `linear variable '<name>' is already consumed by defer` / `linear variable '<name>' is already consumed by errdefer` |

### 决策 7：目标差异与工程衔接

1. **`8086-rom` 目标**：`linear` 检查为纯前端静态检查、零运行时开销，因此在 `8086-rom` 目标上直接生效且不增加 ROM 镜像字节数；`errdefer` 仍受 ADR-0058 既有目标限制。
2. **M2 收口后前置拆模**：按 `memory-model-plan.md` §3.2 暗礁 1，建议在 M2 验收通过后、M3 开工前，将 L2 `compiler/src/codegen_x64.mtm` 中的内存安全静态分析 pass（`check_local_escape`、`check_definite_init` 与线性消费检查）抽离为独立模块 `compiler/src/sema_mem.mtm`。

## 理由

1. **完整兑现 C1 销毁模型承诺**：`linear` + 三态消费检查 + `defer`/`errdefer` 在不引入 Drop Flag、不引入隐式析构的前提下，把资源泄漏、Double-Free 与 Use-After-Move 全部前移至编译期。
2. **天然兼容显式 `Allocator` 与可失败清理**：由于消费动作是用户显式编写的函数调用（如 `v.deinit(alloc)` 或 `flush_cache()?`），彻底消除 Rust 隐式 `drop(self)` 无法传参、无法返回 `Result` 的结构性限制。
3. **直接复用 M1 基础设施**：三态格只是在 M1 `check_definite_init` 两态格上增加 `Consumed` 态，且 `defer`/`errdefer` 共享 LIFO 栈已由 `TC-0260` 双前端验证通过，实施增量可控。
4. **保持与底层硬件/FFI 的平滑互操作**：`linear_into_raw` 与 `linear_from_raw` 以 0 条机器指令打通 OS/UEFI 移交所有权（如把 DMA 环交给网卡寄存器或把进程结构体挂入汇编调度器）的闭环。

## 后果

- **正面**：
  - 编译期静态拦截线性资源泄漏、Double-Free、Use-After-Move 与非对称分支消费；
  - 零运行时开销、无隐式 Drop Flag、无隐藏控制流；
  - 为 M3（借用独占与 B1/V1/R1）提供清晰的所有权前提（借用期间冻结、借用结束恢复可消费）。
- **负面**：
  - 新增保留关键字 `linear`，若存量代码存在同名标识符须改名；
  - 程序员在条件分支消费与循环内消费上受到更严格约束，需主动平衡分支或使用 `defer`/`errdefer`；
  - 双前端 lexer / parser / types / irgen(codegen) 需同步修改并重验 12 模块固定点。
- **中性 / 后续义务**：
  - 批准后须同步：`docs/requirements.md`（登记 FR）、`docs/low-level-design.md`、`docs/traceability.md`、`docs/design/keywords.md`、`docs/design/design.md`、`docs/design/special-syntax.md`；
  - 实施时需开任务卡并新增 `tests/linear/` 测试套件（覆盖传染性、泄漏、重复消费、覆盖赋值、分支不一致、循环、`defer`/`errdefer` 联动、`linear_into_raw`/`linear_from_raw` 汇编零指令与 `unsafe` 越界拒绝），通过 `python tools/verify.py --bootstrap`。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 仍在 `lexer → parser → module → irgen → backend → platform` 单向链内 |
| I-02 | 否 | 纯前端静态语义检查，不向 `src/ir/` 引入平台方言 |
| I-03 | 是 | 线性检查与 `linear_into_raw`/`linear_from_raw` 语义在前端一次性完成 |
| I-04 | 否 | 不影响外部汇编器与链接器出口 |
| I-05 | 是 | C11 与 L2 双前端同步实现，固定点 12 模块 SHA256 一致 |
| I-06 | 是 | 须配正例与 `compile_error` 负例，所有负例断言具体诊断文案片段 |
| I-07 | 是 | 已批准为 `Accepted`；实现落地前不得写成既有能力 |
| I-08 | 是 | 本 ADR 初始版本 `0.1`，索引文件同步 `+0.1` |
| I-09 | 否 | 不涉及生成物作为事实源 |
| I-10 | 是 | 本 ADR 即为 M2 语言规则变更（L3）的前置决策提案 |
| I-11 | 是 | 批准并开卡实施时同步 FR 与 `docs/traceability.md` |
| I-12 | 否 | 后端代码零改动 |

## 复审触发条件

- **M3（B1 非逃逸借用 + XOR 独占）落地时**：复审借用存活期对线性变量消费的冻结规则（禁止在仍存在活跃 `ref`/`mut ref` 时消费该线性变量）。
- **M4（`Arena-1/2`、`NonBlockingAllocator`、`MaybeUninit(T)`）落地时**：复审 `linear` 容器与显式分配器 API 的交互体验，以及 `MaybeUninit(LinearType)` 的初始化/取出状态转换。
- **出现合法的跨多条件路径消费模式导致 `defer`/`errdefer` 无法清晰表达**（如需要超过 2 层手工布尔变量追踪）：复审是否引入更细粒度的局部消费语法糖（仍保持零运行期 Drop Flag）。

## 关联

- 规划与选型依据：[docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.1、§2.3、§4、[docs/technology-selection.md](../technology-selection.md) §7.2、§7.6、§7.8
- 前置 ADR：[ADR-0032](./0032-unsafe-boundary.md)（`unsafe` 边界）、[ADR-0034](./0034-explicit-allocator-trait.md)（显式分配器）、[ADR-0039](./0039-result-s3-question-mark.md)（`?` 与 `defer`）、[ADR-0057](./0057-typeid-type-table.md)（`TypeId`/`TypeTable`）、[ADR-0058](./0058-definite-init-and-errdefer.md)（M1 确定性初始化与 `errdefer`）
- 后续切片：M3（借用独占与 B1/V1/R1/G1～G3，待另开 ADR）、M4（分配体系与硬件/SSA 衔接，待另开 ADR）
