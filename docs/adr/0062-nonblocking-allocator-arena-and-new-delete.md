---
title: 内存模型 M4b：NonBlockingAllocator、Arena-1/2 与 new/delete 淘汰策略
adr_id: ADR-0062
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# ADR-0062 内存模型 M4b：`NonBlockingAllocator`、`Arena-1/2` 与 `new`/`delete` 淘汰策略

## 状态

`Accepted`（2026-12-30 用户批准，L3；拍板 **N-B** + **D-A**，按 M4b-1 → M4b-2 → M4b-3 逐卡实施）

本 ADR 对应 [docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.4、§4 规划的 **M4 第二个子切片（M4b）**，承接 M4a（[ADR-0061](./0061-maybe-uninit-and-init-tightening.md) / `TC-0268`）。

**范围边界**：本 ADR **覆盖** `trait Sub: Super` 继承与 `impl Trait for Type;` 显式标记语法（N-B）、`NonBlockingAllocator` 零开销标记 trait（N1）、`Arena-1`（只读游标借用 + `linear` 所有权）/ `Arena-2`（32 位句柄索引池）标准库参考实现、以及历史 `new`/`delete` 立即报错淘汰（D-A）；**不含** 五档原子内存序与切片边界检查/`get_unchecked`（归 M4c，待另开 ADR）、**不含** SSA `noalias` 标记与边界检查消除（归 M4d，待另开 ADR）。

## 背景

以下均为已核实事实，不含结论：

1. **现有 `src/lib/alloc.mtm` 状态**：
   - 已定义 `trait Allocator { function alloc_raw(size: usize, align: usize): Result(pointer(byte), core::AllocError); function free_raw(p: pointer(byte), size: usize, align: usize): void; }`；
   - 现有 `Arena` 是普通 POD `struct Arena { state: pointer(ArenaState); }`，无 `linear` 约束，`reset()` / `deinit()` 后旧切片悬空未被类型系统拦截；
   - 现有 `Arena` 未实现按 `MaybeUninit(T)` / 切片借用的安全 API（`alloc_one` / `alloc_slice` / `reset` / `deinit`），也无索引池 `Arena-2` 参考实现。
2. **双前端 `trait` 系统现状**：
   - C11（`src/ir/irgen.c`）与 L2（`compiler/src/codegen_x64.mtm` / `parser.mtm`）均已支持 `AST_TRAIT_DECL` 与单态化泛型约束 `A: Trait`；
   - 当前 `trait` **没有** `: SuperTrait` 继承语法，也**没有** `impl Trait for Type` 显式声明，采用的是基于 `alloc_raw`/`free_raw` 签名族的结构化匹配（见 [ADR-0035](./0035-allocator-trait-v1-slice1.md)）。
3. **历史 `new` / `delete` 分布事实**：
   - `compiler/src/`（L2 自举编译器）**完全不使用** `new` / `delete`（仅 `backend_8086.mtm` 拒绝它们）；
   - `src/lib/buffer.mtm` 与 `src/lib/jsonc.mtm` 仍在少数深拷贝/解析树分配点使用 `new` / `delete`；
   - `tests/` 下存在若干存量测试使用 `new` / `delete`（集中于 `tests/class/`、`tests/memory/`、`tests/modules/`、`tests/ir_ssa/`）。

## 约束

- **I-01**：语法与约束检查在前端（C11 `src/lexer.c` / `src/parser.c` / `src/module.c` / `src/ir/irgen.c` 与 L2 `compiler/src/tokens.mtm` / `compiler/src/parser.mtm` / `compiler/src/codegen_x64.mtm`）完成，不引入反向依赖。
- **I-02**：`src/ir/` 不新增平台方言或运行时指令；`NonBlockingAllocator`、`Arena-1`、`Arena-2` 均零额外运行时开销，无 GC、无 Drop Flag。
- **I-03**：分配器约束与 `linear`/借用检查在前端一次性完成，代码生成阶段不做二次推断。
- **I-05**：C11 与 L2 双前端同步实现并保持 L2 13 模块固定点 SHA256 一致。
- **I-06**：覆盖正例与 `compile_error` 负例；淘汰 `new`/`delete` 时，存量测试须按 `AGENTS.md` §5 迁移或转入负例，不得静默删测或弱化断言。
- **I-10**：涉及 `trait` 继承/`impl` 语法与 `new`/`delete` 淘汰（L3），本 ADR 已批准为 `Accepted`。
- **确定性（P-01）**：检查顺序与诊断严格按词法序确定。

## 备选方案

### 关于 N1 `NonBlockingAllocator` 表达方式

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **N-A**：空标记 trait + 约定式标记函数 `non_blocking_marker(a: T): void` | 改动最小，无需新增 `impl`/`for` 语法 | 约定式空壳函数不够正统，未来新增 `Send`/`Sync` 等标记 trait 时难以复用 | 否决，理由：用户拍板选 N-B |
| **N-B（采纳）**：新增 `impl Trait for Type;` 显式声明与 `trait Sub: Super` 继承语法 | 语法正统清晰，可复用于未来其他 marker trait（如 `Send`/`Sync`/`Copy`） | 涉及双前端 lexer/parser/AST/语义表与模块合并，拆为独立切片控制风险 | **采纳**（用户 2026-12-30 拍板） |

### 关于历史 `new` / `delete` 处置

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **D-A（采纳）**：立即设为 `compile_error`（提示改用显式 `Allocator` / `Arena`） | 一步到位落实 A1「无隐藏全局堆」，彻底堵死隐式 `malloc`/`free` | 须同步迁移 `src/lib/buffer.mtm`、`src/lib/jsonc.mtm` 及存量测试 | **采纳**（用户 2026-12-30 拍板） |
| **D-B**：仅在安全区报错，保留 `unsafe { new ... / delete ... }` 兼容过渡 | 短期迁移面更小 | 仍然保留了隐式全局堆入口，未彻底兑现 A1 契约，后续仍需二次迁移 | 否决，理由：用户拍板选 D-A |

## 决策

### 决策 1（M4b-1）：`trait Sub: Super` 继承与 `impl Trait for Type;` 显式声明（N-B）

1. **词法**：`impl` 与 `for` 作为**上下文关键字**或关键字接入双前端：
   - 为最小化对存量标识符的冲突风险，**首选上下文关键字**（仅在顶层声明起始位置识别 `impl`，且仅在 `impl <Trait> for <Type>;` 语句内识别 `for`）；若现有代码与测试无冲突，亦可在实现卡中记录并锁定。
2. **语法**：
   - `trait` 继承：`trait NonBlockingAllocator: Allocator { }`（支持可选的 `: SuperTrait1, SuperTrait2` 列表，或首版先支持单个/逗号分隔多个父 trait）；
   - 显式标记实现：`impl NonBlockingAllocator for Arena;`（空体分号结束，表达“类型 `Type` 显式实现标记 trait `Trait`”）。
3. **语义检查（双前端逐字一致）**：
   - `trait` 继承的父 trait 必须存在，否则报 `unknown supertrait '<Name>'`；
   - `impl Trait for Type;` 中的 `Trait` 必须存在（否则报 `unknown trait '<Name>'`）；
   - 检查 `Type` 必须同时满足 `Trait` 自身的方法签名族**以及**其全部父 trait（递归展开）的方法签名族（复用现有 `Allocator` 签名校验）；
   - 当泛型函数声明约束 `A: Trait` 且 `Trait` 是**空体标记 trait**（或声明了 `supertrait`）时：
     - 必须存在针对该具体类型 `T` 的显式 `impl Trait for T;` 声明，否则报：
       - `type '<T>' does not implement trait '<Trait>'`
     - 若 `Trait` 有父 trait，同时递归校验父 trait 约束（方法签名族或显式 `impl`）；
     - 存量非空且无父 trait 的 `trait Allocator { ... }` 保持现有结构化签名匹配兼容，不破坏 `tests/allocator/` 既有测试。
   - **跨模块传播**：`AST_IMPL_TRAIT` 在单文件合并及多文件模块合并时保留并随模块汇总进入编译期 `g_trait_impls` 表。
4. **零运行时开销**：`impl Trait for Type;` 不产生任何代码、符号、虚表或运行期字段。

### 决策 2（M4b-2）：`Arena-1` 与 `Arena-2` 标准库参考实现（`src/lib/alloc.mtm`）

1. **`Arena-1`（临时对象/切片区域分配器）**：
   - 保持 `ArenaState` 作为后备内存游标状态，新增 `linear struct LinearArena`（不破坏旧 POD `Arena` 的既有测试）；
   - `alloc_raw` / `free_raw` 对 `LinearArena` 与旧 `Arena` 均满足 `Allocator` 签名族；
   - 提供 `impl NonBlockingAllocator for Arena;` 与 `impl NonBlockingAllocator for LinearArena;`；
   - 提供受控原语：
     - `linear_arena_init(base: pointer(byte), cap: usize): LinearArena`
     - `linear_arena_alloc_slice(a: ref(LinearArena), len: usize, elem_size: usize, elem_align: usize): Result(pointer(byte), core::AllocError)`（只读 `ref(LinearArena)` + 极小受控 `unsafe` 游标单调递增）
     - `linear_arena_reset(a: mut ref(LinearArena)): void`（独占 `mut ref`，编译期拦截悬空借用后的 `reset`）
     - `linear_arena_deinit(a: LinearArena): void`（消费线性值，编译期杜绝漏销毁与 `deinit` 后 UAF）
2. **`Arena-2`（32 位句柄索引池）**：
   - 提供零 `unsafe`（仅受控下标边界校验）的 POD 索引池参考实现（`IndexArena` / `NodeId` = `u32` 句柄），用于 AST、树、图等自引用数据结构。

### 决策 3（M4b-3）：历史 `new` / `delete` 立即淘汰（D-A）

1. 双前端对 `AST_NEW` / `AST_DELETE` 直接报 `compile_error`：
   - `new/delete are removed; use explicit Allocator (alloc_raw/free_raw or Arena)`
2. 同步迁移 `src/lib/buffer.mtm`、`src/lib/jsonc.mtm` 与 `tests/class/`、`tests/memory/`、`tests/modules/`、`tests/ir_ssa/` 中使用 `new`/`delete` 的用例（严格遵循 `AGENTS.md` §5：合法意图最小面迁移，旧写法保留/迁入对应 `compile_error` 负例，绝不静默删测或弱化断言）。

## 实施切片

| 切片 | 任务卡 | 内容 |
| --- | --- | --- |
| **M4b-1** | `TC-0269` | 双前端 `trait Sub: Super` 继承 + `impl Trait for Type;` 显式声明 + 标记 trait 校验与测试 |
| **M4b-2** | `TC-0270`（待开） | `src/lib/alloc.mtm` 落地 `NonBlockingAllocator`、`Arena-1`（`LinearArena`）与 `Arena-2`（`IndexArena`）及测试 |
| **M4b-3** | `TC-0271`（待开） | D-A 淘汰 `new`/`delete`（双前端 `compile_error`）+ 迁移库与存量测试 |

## 理由

1. **正统且可扩展**：`trait Sub: Super` + `impl Trait for Type;` 直接解决 marker trait 表达问题，未来可零语法成本复用至 `Send`/`Sync`/`Copy`。
2. **零运行时开销**：标记 `impl` 与父 trait 约束纯编译期检查，不产生虚表、字段或 `AllocFlags`。
3. **切片风险可控**：拆成 M4b-1/2/3 三个小卡，每次收口跑 `python tools/verify.py --bootstrap`，确保 L2 13 模块固定点稳定。
4. **彻底落实 A1**：D-A 立即关闭隐式全局堆入口，不再遗留二次迁移债务。

## 后果

- **正面**：补齐 marker trait 与继承语法基础、L1 `Arena-1`/`Arena-2` 显式分配金字塔、以及 A1 无隐藏全局堆契约。
- **负面**：双前端需新增 `AST_IMPL_TRAIT` 与上下文关键字 `impl`/`for`；M4b-3 须迁移 `buffer.mtm`、`jsonc.mtm` 及若干存量测试。
- **中性 / 后续义务**：每切片收口同步更新相关受控文档与追踪矩阵并跑 `python tools/verify.py --bootstrap`。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 语义检查与库代码分层清晰 |
| I-02 | 否 | 纯前端静态约束与标准库，无 IR 方言 |
| I-03 | 是 | 约束与诊断在前端一次性完成 |
| I-04 | 否 | 不影响汇编器与链接器 |
| I-05 | 是 | C11 与 L2 双前端同步，13 模块固定点一致 |
| I-06 | 是 | 正/负例覆盖；存量迁移按 `AGENTS.md` §5 处理 |
| I-07 | 是 | 已批准为 `Accepted`；未落地切片不得写成既有能力 |
| I-08 | 是 | 初始 `0.1`，索引同步 `+0.1` |
| I-09 | 否 | 不涉及生成物作为事实源 |
| I-10 | 是 | 本 ADR 为 M4b（L3）的前置决策 |
| I-11 | 是 | 实施时同步 FR 与追踪矩阵 |
| I-12 | 否 | 后端零改动 |

## 复审触发条件

- 若 `impl` 后续需要承载方法体（如 `impl Foo for Bar { function ... }`），另开 ADR 扩展块语法；本 ADR 仅定义分号结尾的标记实现 `impl Trait for Type;`。

## 关联

- 规划与路线图：[docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.4、§4、[docs/plan/roadmap.md](../plan/roadmap.md)（T-25）
- 前置 ADR：[ADR-0034](./0034-explicit-allocator-trait.md)、[ADR-0035](./0035-allocator-trait-v1-slice1.md)、[ADR-0059](./0059-linear-resources.md)、[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md)、[ADR-0061](./0061-maybe-uninit-and-init-tightening.md)
