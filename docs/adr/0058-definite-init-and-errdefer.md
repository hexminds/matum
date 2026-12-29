---
title: 内存模型前置基建 M1：局部变量确定性初始化检查与 errdefer 错误早退清理
adr_id: ADR-0058
version: 0.1
status: Proposed
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# ADR-0058 内存模型前置基建 M1：局部变量确定性初始化检查与 `errdefer` 错误早退清理

## 状态

`Proposed`（2026-12-30 起草，待用户评审批准；L3 语言行为变更，批准前不得开卡写实现代码）

本 ADR 对应 `docs/04-tech-selection.md` §7.8 规划的 **切片 M1**，是 Matum 内存管理与访问模型（C1 线性资源 + B1 非逃逸独占借用）的第一道前置基建。

**范围边界**：本 ADR **只覆盖**「局部变量的静态确定性初始化检查（Definite Initialization）」与「`errdefer` 错误早退清理语句」；**不含** `linear` 类型标记与消费检查（归 M2）、**不含** `mut ref(T)` 独占性检查与 B1/V1/R1（归 M3）、**不含** `MaybeUninit(T)`（归 M4）、**不含** 隐式 Drop 或运行期 Drop Flag（已由选型 C1 永久排除）。

## 背景

以下均为已核实事实，不含结论：

1. `docs/04-tech-selection.md` §7（2026-12-30 选型定案）确立了 Matum 面向 OS / BIOS / UEFI 的核心理念「带着镣铐跳舞」及内存模型总蓝图：销毁机制采纳 **C1（POD 自由丢弃 + `linear` 资源显式消费 + `defer`/`errdefer` 联动，彻底无隐式 Drop）**。
2. 当前双前端（C11 `src/` 与 L2 `compiler/src/`）允许声明未初始化局部变量 `let x: T;` 后直接读取其值，既不报编译错误也不保证清零，属于典型的未初始化栈内存读取（UB）。
3. M2 的 `linear` 线性资源检查本质上是一个三态前向控制流数据流状态机（`Uninit` → `Init` → `Consumed`）；在 M1 先落地两态确定性初始化检查（`Uninit` → `Init`），可提前验证双前端控制流数据流骨架，并立即消除未初始化读取缺陷。
4. 现有 `defer`（TC-0045）与后缀 `?`（ADR-0039 / TC-0128）已实现正常退出与 `Err` 早退时的 LIFO 清理，但在**多步资源构造后返回所有权**的场景（如 `create_process` 依次分配页表、内核栈、文件表，中途任一步 `?` 失败需回滚前面已分配资源，成功时则必须把资源移交给返回值而不能释放）中，普通 `defer` 会在成功返回时误释放资源。
5. 存量代码与标准库（如 `src/lib/buffer.mtm`、`tests/memory/`）广泛使用 `let b: ByteBuffer; b.init();` 与 `let s: Slice; buf.as_slice(address(s));` 的延迟初始化写法；在 M4 `MaybeUninit(T)` 落地之前，初始化检查需明确标量与聚合类型的过渡边界，避免无意义破坏存量测试。

## 约束

- **I-01**：确定性初始化分析与 `errdefer` 展开均在 `irgen`（C11）/ `codegen`（L2）完成，不引入反向依赖。
- **I-02**：`src/ir/` 不新增平台方言或新 IR 指令；`errdefer` 纯靠既有控制流与判别位比较降级。
- **I-03**：初始化状态检查、`Result` 形状校验与 `errdefer` 路径展开在前端语义/irgen 阶段一次性完成，发射阶段不二次推断。
- **I-05**：C11 与 L2 双前端实现完全一致的语法、数据流规则、降级行为与诊断文案；固定点 12 模块 SHA256 一致。
- **I-06**：覆盖正例与 `compile_error` 负例，所有负例断言具体诊断文案片段。
- **零运行时开销**：不得为 `Definite Initialization` 或 `errdefer` 在栈上引入隐式布尔标志位（无 Drop Flag）；正常 `Ok` 返回路径上 `errdefer` 不产生任何指令。
- **确定性（P-01）**：分析与 `defer`/`errdefer` 执行顺序严格按源码词法顺序与逆序注册栈确定。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：函数内结构化 CFG 确定性初始化检查（标量严格 + 聚合过渡边界）+ 与 `defer` 共享 LIFO 栈的 `errdefer` 语句 | 零运行时开销、无隐式标志位；直接为 M2 线性状态机铺路；与现有 `defer`/`?` 正交复用；双前端实现可控 | 引入新关键字 `errdefer`；聚合字段级全覆盖需待 M4 `MaybeUninit(T)` 落地后再收紧 | **采纳** |
| **B**：取消未初始化声明语法，强制所有 `let` 必须带初始值（如 `let x: i32 = 0;`） | 编译器零数据流分析成本 | 无法表达分支初始化（`let x: i32; if c { x = 1; } else { x = 2; }`）；大缓冲被迫先写死初值产生无谓清零开销，且无法复用为 M2 线性状态机骨架 | 否决，理由：损害底层性能且不为 M2 铺路 |
| **C**：不引入 `errdefer`，多步初始化失败改由程序员手动写嵌套 `match` 或 `bool ok` 标志位回滚 | 零新关键字 | 在 M2 启用 `linear` 后，多步 `?` 初始化几乎不可写，样板爆炸且极易引入手写标志位错误 | 否决，理由：直接阻塞 M2（C1 线性模型）工程可用性 |
| **D**：`errdefer` 与 `defer` 拆分为两条独立栈（先跑全部 `errdefer` 再跑全部 `defer`） | 展开逻辑略简单 | 破坏资源的严格获取逆序（如先申请资源 A 并 `errdefer free(A)`，再加锁并 `defer unlock(L)`，错误早退时会违背 LIFO 在持锁期间先释放 A 或反向释放），极易引发锁序/悬空 bug | 否决，理由：违背 LIFO 资源获取对称性 |

## 决策

采纳方案 A。可执行契约拆分为两部分：

### 决策 1：局部变量确定性初始化检查（Definite Initialization）

1. **检查时机**：在 C11 `src/ir/irgen.c`（`lower_function` 入口，紧邻 TC-0181 逃逸分析）与 L2 `compiler/src/codegen_x64.mtm`（`emit_func` 入口）执行同构的函数级前向控制流数据流 pass `check_definite_init`。
2. **两态格模型（Lattice）**：每个局部变量维护状态 `Uninit`（未初始化）或 `Init`（已确定初始化）；函数参数初始即为 `Init`。
   - `let x: T;`（无初始化表达式）→ `x = Uninit`；
   - `let x: T = expr;` → 先检查 `expr` 中所有变量读取，再置 `x = Init`；
   - `x = expr;` → 先检查 `expr`，再置 `x = Init`；
   - **`if / else` 汇合**：分别分析 `then` 与 `else` 分支。若某分支末尾必定终止（`return`、`break`、`continue`、`panic`），汇合取另一可达分支的状态；若两条分支均可到达汇合点，仅当两条分支均将 `x` 置为 `Init` 时，汇合后 `x` 才为 `Init`（即状态交集 `Init ∧ Init = Init`，其余为 `Uninit`）；无 `else` 时视作空 `else` 分支；
   - **`match` 汇合**：与 `if / else` 相同，所有可达臂均初始化 `x` 时汇合后才为 `Init`；
   - **`while` / `for` 循环**：保守规则——循环体可能执行 0 次，因此在循环体内对外部 `Uninit` 变量的赋值**不**提升循环结束后的状态；循环体内部仍按顺序检查（在赋值前读取仍报错）。
3. **读取与借用拦截**：
   - 当标量局部变量（定宽整数、`isize`/`usize`、浮点、`bool`、`char`、`pointer`、`ref`、`function`、`enum`）处于 `Uninit` 状态时：读取其值、或对其调用 `borrow(x)` / `borrow_mut(x)`，报 `compile_error`：`use of uninitialized local variable '<name>'`。
   - **M1 过渡兼容边界（待 M4 `MaybeUninit(T)` 落地后收紧）**：
     - 对 `Uninit` 变量取裸指针 `address(x)` 暂视作“可能经出参初始化”，不报错并将 `x` 置为 `Init`（覆盖 UEFI/C ABI 出参及既有 `as_slice(address(s))` 写法）；
     - 对 `Uninit` 聚合局部变量（`struct` / `class` / 固定数组），允许通过字段赋值（`s.f = v`）、数组下标赋值（`a[i] = v`）、方法调用（`b.init()`）或 `address(s)` 转为 `Init`；但若在**任何上述写入之前**直接按值整体读取（如 `let s2 = s;`、`return s;`、`foo(s)`）或整体 `borrow(s)`，直接报 `use of uninitialized local variable '<name>'`。

### 决策 2：`errdefer` 错误早退清理语句

4. **词法与语法**：
   - 新增关键字 `errdefer`（C11 `TOK_ERRDEFER` / L2 `TK_ERRDEFER`），AST 节点 `AST_ERRDEFER`。
   - 语法与 `defer` 完全对称：`errdefer <stmt>` 或 `errdefer { <stmt>* }`。
5. **上下文与作用域约束**：
   - `errdefer` 仅允许出现在返回类型为 `Result` 形状的函数体内（复用 ADR-0039 决策 3：带负载枚举且变体集恰为 `{Ok, Err}`）；否则报 `'errdefer' can only be used in a function returning a Result`。
   - `errdefer` 块内禁止 `return`、`?`、以及跳出该 `errdefer` 块的 `break`/`continue`（与 `defer` 一致），报 `'return' is not allowed inside an errdefer block` / `'?' is not allowed inside an errdefer block` / `'break'/'continue' cannot exit an errdefer block`。
   - `errdefer` 语句本身不参与表达式求值，且注册在当前词法块内；块正常结束（未发生错误返回）时不执行该块内的 `errdefer`。
6. **共享 LIFO 栈与零开销降级**：
   - 每个词法作用域维护**同一条**延迟清理注册栈，栈项携带种类标记 `DEFER_ALWAYS`（来自 `defer`）或 `DEFER_ON_ERR`（来自 `errdefer`）。
   - **路径 A（普通块退出、或显式 `return Ok(...)`）**：按 LIFO 仅发射当前已注册的 `DEFER_ALWAYS` 项，**完全跳过 `DEFER_ON_ERR`（0 条指令）**。
   - **路径 B（后缀 `?` 命中 `Err` 早退、或显式 `return Err(...)`）**：先确定返回槽中的 `Err` 值，再按 LIFO **依次执行所有已注册的 `DEFER_ALWAYS` 与 `DEFER_ON_ERR` 项**，最后跳函数 epilogue。
   - **路径 C（动态 `Result` 变量返回，如 `return res;`）**：若当前作用域至函数顶层存在至少一条 `DEFER_ON_ERR`，先将 `res` 写入返回槽，读取偏移 0 的 `i32` 判别位与 `Err` 实际判别值比较：
     - 等于 `Err` 判别值 → 走路径 B（LIFO 执行全部 `DEFER_ALWAYS` + `DEFER_ON_ERR`）；
     - 不等于 → 走路径 A（LIFO 仅执行 `DEFER_ALWAYS`）。
     若当前无任何已注册 `DEFER_ON_ERR`，零额外分支，直接走既有 `defer` 路径。
7. **目标差异**：与 ADR-0039 决策 10 一致，L2 自举前端的 8086-rom 直出后端（`backend_8086.mtm`）遇到 `AST_ERRDEFER` 报 `'errdefer' is not supported on target 8086-rom`。
8. **双前端诊断文案（逐字一致）**：
   - `use of uninitialized local variable '<name>'`
   - `'errdefer' can only be used in a function returning a Result`
   - `'return' is not allowed inside an errdefer block`
   - `'?' is not allowed inside an errdefer block`
   - `'break' cannot exit an errdefer block` / `'continue' cannot exit an errdefer block`
   - `'errdefer' is not supported on target 8086-rom`

## 理由

1. **直接服务于 M2（C1 线性模型）**：M2 的 `linear` 消费检查直接复用 M1 的 `check_definite_init` 控制流骨架（从两态扩展到三态），且多步资源构造依赖 `errdefer` 才能在不引入隐式 Drop 和 Drop Flag 的前提下保持简洁与静态防泄漏。
2. **契合「带着镣铐跳舞」理念**：禁止读取未初始化局部变量从源头消灭栈垃圾 UB；同时通过 M1 的标量严格 + 聚合过渡边界，把存量 `init()` 与出参模式的迁移平滑衔接到 M4 `MaybeUninit(T)`，避免一步到位造成无谓破坏。
3. **共享 LIFO 栈杜绝资源逆序错乱**：在内核中同时混合 `errdefer free_buf(b)` 与 `defer unlock(lock)` 是常态，共享同一条 LIFO 栈保证了无论正常返回还是错误早退，锁与资源的释放顺序永远严格对称于获取顺序。
4. **零运行时隐藏开销**：`Ok` 路径与无 `errdefer` 函数的汇编输出逐字节不变；即使在有 `errdefer` 的路径上也无需任何栈上状态标志位。

## 后果

- **正面**：
  - 编译期静态拦截未初始化局部变量读取；
  - 为 `Result` 返回函数提供零开销、严格 LIFO 的错误回滚原语；
  - 为 M2（`linear` 资源检查）铺平控制流数据流分析与早退清理基础。
- **负面**：
  - 新增保留关键字 `errdefer`（若存量代码存在同名标识符需改名）；
  - 当函数内存在 `errdefer` 且以动态 `return res;` 返回时，会生成两份清理尾声（`Ok` 分支与 `Err` 分支），略微增加该函数的代码体积；
  - M1 对 `address(x)` 与聚合部分字段初始化采取过渡宽松策略，在 M4 `MaybeUninit(T)` 落地前仍无法 100% 捕获“只初始化了结构体一半字段就读取另一半”的缺陷；
  - 双前端 lexer/parser/AST/irgen(codegen) 需同步改动并重验 12 模块固定点。
- **中性 / 后续义务**：
  - 批准后须同步：`docs/03-requirements.md`（新增或归入 FR）、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/design/keywords.md`、`docs/design/design.md`、`docs/design/special-syntax.md`；
  - 实施时需分卡或单卡在 C11 与 L2 双前端同步落地，新增正/负测试用例并通过 `python tools/verify.py --bootstrap`。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 仍在 `lexer → parser → module → irgen → backend → platform` 单向链内 |
| I-02 | 是 | `errdefer` 降级为既有控制流与判别位比较，不新增平台方言或新 IR 指令 |
| I-03 | 是 | 初始化分析与 `errdefer` 展开在 `irgen`/语义阶段一次性完成 |
| I-04 | 否 | 不影响外部汇编器与链接器出口 |
| I-05 | 是 | C11 与 L2 双前端同步实现，固定点 12 模块 SHA256 一致 |
| I-06 | 是 | 须配正例与 `compile_error` 负例（断言具体诊断文案片段） |
| I-07 | 是 | 当前为 `Proposed`，批准并实现前不得在文档中写成既有能力 |
| I-08 | 是 | 本 ADR 初始版本 `0.1`，索引文件同步 `+0.1` |
| I-09 | 否 | 不涉及生成物作为事实源 |
| I-10 | 是 | 本 ADR 即为 M1 语言行为变更（L3）的前置决策提案 |
| I-11 | 是 | 批准并开卡实施时同步 FR 与 `docs/07-traceability.md` |
| I-12 | 否 | 后端零改动（仅 L2 8086 直出后端加明确拒绝诊断，与 ADR-0039 一致） |

## 复审触发条件

- **M4 `MaybeUninit(T)` 落地时**：必须复审本 ADR 决策 1 第 3 条的过渡宽松规则，将 `address(uninit)` 与聚合字段级初始化收紧为严格模式。
- **M2 `linear` 落地时**：复审 `check_definite_init` 两态模型向 `Uninit / Init / Consumed` 三态扩展，以及 `errdefer` 作为早退路径合法线性消费终点的规则。
- **出现动态 `return res;` 场景下双份尾声导致代码膨胀超预期**（如单函数体积增长 > 2× 且影响 8086/引导镜像预算）：复审是否允许改为单份尾声 + 寄存器标志位。

## 关联

- 选型与规划依据：`docs/04-tech-selection.md` §7（C1 销毁模型与 §7.8 切片 M1）、`docs/plan/memory-model-plan.md`（完整演进计划与双前端可行性评估）
- 前置 ADR：ADR-0036（`Result` 推广上位契约）、ADR-0039（`?` 错误传播与 `defer` LIFO）、ADR-0048（聚合负载 `?`）、ADR-0057（`TypeId`/`TypeTable`）
- 关联任务/文档：`docs/06-low-level-design.md`、`docs/design/keywords.md`、`docs/design/design.md`、`docs/07-traceability.md`（批准后同步）
