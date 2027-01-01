---
title: Matum 内存管理、访问与分配模型演进计划与可行性评估
doc_id: PLAN-MEMORY-MODEL
version: 0.7
status: Draft
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum 内存管理、访问与分配模型演进计划与可行性评估

本文作为 Matum 面向 **操作系统内核（Atalanta）、BIOS（8086 实模式 ROM）与 UEFI 底层开发** 的正式规划与可行性评估文档，系统沉淀 2026-12-30 架构规划全过程，包括：

1. 核心设计理念（「带着镣铐跳舞」）与既有基线；
2. 内存销毁、内存访问与借用、全局状态与硬件契约、内存分配四大板块的完整方案定案与场景推演；
3. 结合 Matum 双前端代码实践（`src/ir/irgen.c`、`compiler/src/codegen_x64.mtm`）的四维可行性评估与三大工程暗礁；
4. 分阶段 ADR 与实施切片路线图（M1～M4），以及前置 `ADR-0058` 衔接说明。

> **状态声明（P-04 / I-07 / I-10）**：本文属**规划与评估文档（`Draft`）**，所载内存模型为目标态规划，**当前尚未实现**，不得视为既有语言能力。各切片开工前须按 `AGENTS.md` §6 另开正式 L2/L3 ADR 并获批准。选型结论同步登记于 [technology-selection.md](../../technology-selection.md) §2 与 §7。

---

## 1. 最高设计哲学与既有基线

### 1.1 核心设计理念：「带着镣铐跳舞」

Matum 强调**要求程序员主动通过有限的、显式的、可静态验证的安全方式组织代码**，而不无限追求语言的表现力与语法自由度，避免因过度灵活或隐式魔法导致难以察觉的内存安全缺陷。

在这一理念约束下，所有内存模型决策同时服从四条硬指标：
- **极低或零运行时负担**：无 GC、无隐式 Drop、无运行期 Drop Flag、无栈展开；
- **强编译期静态检测**：把 UAF、Double-Free、资源泄漏、未初始化读取、中断分配死锁与并发数据竞争尽量前移到编译期；
- **对编译器优化友好**：通过独占可变借用与硬件易变性隔离，为 Block-Argument SSA（ADR-0029）提供严格的 `noalias` 数学前提；
- **双前端自举可维护（I-05）**：规则必须能被 C11（`src/`）与 L2 自举前端（`compiler/src/`）同构实现并保持 12 模块固定点一致。

### 1.2 既有地基

| 能力 | 既有事实依据 | 在本计划中的角色 |
| --- | --- | --- |
| `unsafe` 边界 | ADR-0032（已落地） | 硬件/裸指针/FFI/裸可变全局的显式隔离舱 |
| 双轨引用与指针 + 局部逃逸 | ADR-0033、TC-0181（已落地） | `ref(T)`/`mut ref(T)` 语法骨架与函数级静态 pass 挂载点 |
| 显式 `Allocator` trait（静态单态化 + Sized Free） | ADR-0034、ADR-0035（已落地） | 无隐藏全局堆的分配契约基石 |
| `Result(T,E)` + `match` + `?` + `defer` LIFO | ADR-0036～0039、ADR-0048（已落地） | 可失败分配与早退清理基础 |
| interned `TypeId` / `TypeTable` | ADR-0057、TC-0236/0240（已落地） | 承载 `is_linear`、编译期 `sizeof`/`alignof` 与内置借用视图元数据 |
| Block-Argument SSA IR | ADR-0029（Accepted，待实施） | 承接 `noalias` 与切片边界检查消除的优化底座 |

---

## 2. 四大板块完整定案

### 2.1 销毁与所有权模型：选定 C1（POD + `linear` + `defer`/`errdefer`）

- **方案定案**：普通纯数据（POD）按作用域自然丢弃；持有堆内存、锁守卫、句柄、DMA 映射等需要显式销毁的资源标为 **`linear`**，编译期强制**恰好消费一次**（零 Drop Flag、彻底无隐式 Drop），且 **`defer` 与 `errdefer` 可作为线性资源的合法消费终点**。
- **为何不选方案 A（仿射 + 隐式 Drop）或方案 C2（三层混合）**：
  1. **显式 `Allocator` 契合度**：隐式 `drop(self)` 无法传参，迫使容器内嵌 8 字节 allocator 指针造成内核结构体膨胀；C1 的 `v.deinit(alloc)` 零体积膨胀。
  2. **可失败清理**：OS/UEFI 中 `flush_block_cache()`、`efi_close_protocol()`、`unmap_dma()` 清理本身可能返回 `Result`，隐式 Drop 无法返回错误。
  3. **零 Drop Flag 与零隐藏控制流**：条件分支消费（`if cond { send(pkt); }`）与覆盖赋值在 C1 下直接静态报错（要求各路径消费状态一致），绝不在栈上插入运行期 Drop Flag。
  4. **为何 Rust 未采用线性/混合模型（以及为何 Matum 适用 C1）**：Rust 受限于 `panic = "unwind"` 栈展开、`async Future` 随时可被 `drop` 取消的泛型生态分裂（`Drop` vs `?Drop`）、默认全局分配器与通用应用 RAII 人体工学，因此无法采用纯线性或三层混合（C2）；而 Matum 面向裸机无栈展开（ADR-0051）、无 `async` 运行时与引用计数、坚持显式 `Allocator`（ADR-0034）且只用两层（C1），完全规避了上述分裂。

### 2.2 访问、借用与视图模型：XOR Mutability + B1 + V1 + R1

1. **可变即独占（Aliasing XOR Mutability）**：安全区 `mut ref(T)` 存活期间禁止存在指向同一对象的其他 `ref(T)` 或 `mut ref(T)`；同一时刻允许多个只读 `ref(T)`。编译期拦截容器扩容 UAF，并为 SSA 提供 `noalias` 优化语义；同一结构体的非重叠字段允许拆分借用；侵入式链表、页表树等持久化图结构下沉至 `pointer(T)` + `unsafe`。
2. **非逃逸第二类引用（B1，无 `'a` 生命周期语法）**：`ref(T)` / `mut ref(T)` 仅限作为函数参数、局部变量与局部借用块，**禁止存入自定义 `struct`/`class` 字段与全局变量**。与 C1 线性类型天然互补（借用期间冻结，借用结束恢复可消费），彻底省去全局生命周期求解器。
3. **内置非逃逸借用视图（V1）**：将 `Slice(T)` / `mut Slice(T)` / `Str` 提升为编译器内置的非逃逸借用视图，享有同等独占与非逃逸保护（堵死切片悬空 UAF）。
4. **返回借用隐式绑定输入引用（R1）**：不引入 `'a` 语法；函数返回的 `ref(T)` / 视图默认绑定至该函数全部兼容的输入引用参数，零新语法覆盖容器 `get`/`get_mut`/`as_slice`/`first`。

#### 2.2.1 借用存活期设计取舍：为何 M3b 选择函数内精简版 Polonius（附三例对比）

在设计 M3b（[ADR-0060](../../adr/0060-borrow-exclusivity-and-global-isolation.md)）时，我们对比了借用存活期分析的四个梯度：**① 声明块词法作用域**、**② 轻量末次使用释放（NLL-lite）**、**③ 函数内精简版 Polonius（CFG / loan 数据流）**、**④ 显式 `'a` 生命周期 + 全局求解**（已否决）。以下三个递进例子直观展示了为什么最终拍板选择 **方案 ③**：

**例 1：顺序代码末次使用后修改（词法作用域误伤，NLL-lite 与方案 ③ 均可化解）**

```matum
function f(): i32 {
    let x: i32 = 10;
    let r: ref(i32) = borrow(x);   // 借用创建
    let y: i32 = dereference(r);   // r 的最后一次使用
    x = 20;                        // 之后 r 不再出现
    return y + x;
}
```

- **词法作用域**：借用活到函数末尾 `}`，误报冲突，逼程序员手动包一层 `{ ... }`。
- **NLL-lite / 方案 ③**：检测到 `r` 在 `let y = ...` 后不再活跃，借用自动释放，`x = 20` 直接通过。

**例 2：先只读查找再修改（`if` 分支内未再用借用）**

```matum
function ensure(m: mut ref(Map), key: i32): void {
    let found: ref(i32) = get(borrow(dereference(m)), key);
    if dereference(found) == -1 {  // found 最后一次使用在这里
        insert(m, key, 42);        // if 分支内不再使用 found
    }
}
```

- **词法作用域**：报错。
- **NLL-lite / 方案 ③**：`found` 在条件求值后死亡，`insert` 直接通过。

**例 3：条件返回借用、否则修改原对象（NLL-lite 的极限，方案 ③ Polonius 的核心价值）**

```matum
function get_or_insert(m: mut ref(Map), key: i32, val: i32): mut ref(i32) {
    let found: mut ref(i32) = get_mut(m, key); // 发出 loan
    if found_valid(found) {
        return found;          // 路径 A：loan 随返回值流出函数
    }
    // 路径 B：未走 if，found 在此路径上再也不会被使用
    insert(m, key, val);       // 修改 m
    return get_mut(m, key);    // 重新借用 m 并返回
}
```

| 方案 | 例 1（顺序） | 例 2（先查再改） | 例 3（条件返回借用 / 否则修改） | 双前端工程代价 |
| --- | --- | --- | --- | --- |
| **① 声明块词法作用域** | ✗ | ✗ | ✗ | 最低（数十行） |
| **② NLL-lite（末次使用释放）** | ✓ | ✓ | **✗ 报错**（保守合并分支，认为 `found` 仍可能流出函数） | 中等（局部活跃集合） |
| **③ 函数内精简版 Polonius（采纳）** | ✓ | ✓ | **✓ 通过**（按每条路径独立追踪 `loan` 是否仍可达） | 中高（NLL-lite 的 3～5 倍，但无 `'a`） |
| **④ 显式 `'a` + 全局求解** | ✓ | ✓ | ✓ | 极高（已否决） |

**选择理由**：Matum 面向内核（Atalanta）、BIOS 与 UEFI，容器查询-插入（例 3）是高频底层写法。方案 ③ 不引入任何 `'a` 语法，仅在函数内维护 `loan_issued_at(point, loan)`、`subset(origin1, origin2, point)` 与 `loan_live_at(point, loan)` 三张关系表并迭代至不动点，就能在**保持双前端边界封闭**（仅 C11 `irgen` 与 L2 `sema_mem.mtm`）的前提下，让例 1/2/3 全部自然通过，同时为 M4 SSA `noalias` 奠定精准基础。

#### 2.2.2 G2 全局可变隔离示例（为什么裸可变全局必须进 `unsafe`）

```matum
const PAGE_SIZE: usize = 4096;  // G1：安全区直接读，0 额外指令
let tick_count: u64 = 0;        // 裸可变全局（非 const）

function on_timer(): void {
    tick_count = tick_count + 1;   // ✗ 报错：access to mutable global 'tick_count' requires unsafe block
}
function read_tick(): u64 {
    return tick_count;             // ✗ 报错：只读也不行（中断或另一核可能同时写）
}
function on_timer_safe(): void {
    unsafe { tick_count = tick_count + 1; }  // ✓ 显式标记风险边界（G2）
}
// 安全区共享可变状态应封装在 Atomic* / SpinLock(T) / IrqCell(T) / OnceInit(T) 中（G3）
```

> **迁移提示**：M3a 开工前须盘点既有 `tests/` 中在安全区直接读写裸可变全局的单线程测试，显式包裹 `unsafe { ... }` 或改为 `const`，不削弱安全边界。

### 2.3 全局可变状态、跨边界与底层硬件契约

- **全局可变状态隔离（G1～G3，指令级零额外开销）**：
  - `const` 全局在安全区直接读（0 开销）；
  - 裸可变全局（`mut` 全局）严禁安全区直读/直写/借用，仅限 `unsafe`；
  - 安全区共享可变全局须封装在 `Atomic*`、`SpinLock(T)`、`IrqCell(T)`、`OnceInit(T)` 中（汇编指令与手写 C 锁/原子等价，零抽象损耗）。
- **`linear` 跨 `unsafe`/FFI/硬件边界**：提供纯编译期零指令转换原语 `unsafe { linear_into_raw(res) }`（消费线性值移交裸地址/句柄给硬件或 C/UEFI）与 `unsafe { linear_from_raw(raw) }`（回收后恢复线性追踪）。
- **底层硬件访问四项契约**：
  1. **未初始化内存**：普通变量强制先赋值后使用（Definite Initialization）；延迟初始化提供 `MaybeUninit(T)`（写安全，读/转 `T` 需 `unsafe`）。
  2. **MMIO / DMA 隔离**：严禁对 MMIO/DMA 地址建 `ref(T)`/`mut ref(T)`，必须经 `pointer(T)` + `volatile_read`/`volatile_write`（ADR-0024）在 `unsafe` 内访问。
  3. **并发原子内存序**：在 ADR-0025 现有 `seq_cst` 基础上规划扩展至标准五档：`Relaxed` / `Acquire` / `Release` / `AcqRel` / `SeqCst`（x86-64 TSO 下 `Acquire`/`Release` 几乎零额外硬件指令开销）。
  4. **数组/切片越界**：安全区 `s[i]` 默认边界检查 + SSA 范围分析消除冗余检查；提供 `unsafe { s.get_unchecked(i) }` 极热路径逃生舱。

### 2.4 内存分配模型：A1 + 四层金字塔 + Arena-1/2 + N1

1. **彻底显式分配器（A1）**：语言核心与 `core`/`alloc` 无隐藏全局堆，逐步降级/淘汰历史 `new`/`delete`；动态分配函数签名显式接收 `alloc: mut ref(A)`；全链路返回 `Result(T, AllocError)`；泛型封装 `alloc_one(T)`/`alloc_slice(T, n)` 编译期从 `TypeTable` 提取 `sizeof(T)` 与 `alignof(T)`（含 `#[align(4096)]`），实现零运行期计算开销的 Sized Free。
2. **四层分配金字塔**：
   - **L0 零分配**：栈、静态区、`FixedVec(T, N)`、`MaybeUninit(T)`（引导与中断路径默认首选）；
   - **L1 区域分配（`Arena`）**：O(1) 递增分配、整块回收，分两种互补形态：
     - **Arena-1（临时切片/对象）**：`Arena` 本身为 `linear`；`alloc_slice` 仅借用只读 `ref(Arena)`（内部以标准库极小受控 `unsafe` 游标单调递增，保证分出切片严格不相交且可连续分配而不与 XOR 冲突），`reset()` 需 `mut ref(Arena)`、`deinit(backing)` 消费 `Arena`，编译期 100% 杜绝 `reset`/`deinit` 后 UAF；
     - **Arena-2（索引池）**：返回 32 位整数句柄 `NodeId`（POD），用于 AST/树/图等自引用结构，零 `unsafe` 且更省内存；
   - **L2 固定块池（`Pool`/`Slab`）**：O(1) 无碎片分配与精确 `linear` 归还，服务高频同尺寸内核对象；
   - **L3 通用页/堆（Buddy / TLSF / UEFI `AllocatePool` / OS `mmap`）**：主要作为 L1/L2 后备内存来源。
3. **非阻塞分配静态约束（N1）**：新增零开销标记 trait `NonBlockingAllocator : Allocator`（`Arena`/无锁 `Pool`/中断应急池实现，会睡眠换页的分配器不实现），在中断/持锁路径 API 上编译期拦截经典中断分配死锁，无需运行期 `AllocFlags` 或语言级 Effect System。

#### 2.4.1 `NonBlockingAllocator` 标记 trait 设计取舍：为何选择 N-B（附代码对比）

在设计 M4b（[ADR-0062](../../adr/0062-nonblocking-allocator-arena-and-new-delete.md)）时，我们面临一个语法与架构约束冲突：

- **背景事实**：Matum 现行 `trait`（[ADR-0035](../../adr/0035-allocator-trait-v1-slice1.md)）采用**结构化签名匹配**——既没有 `impl Trait for Type` 显式声明，也没有 `trait Sub: Super` 继承语法。只要某个类型定义了同签名的 `alloc_raw` 与 `free_raw`，就自动满足 `Allocator`。
- **问题核心**：如果 `NonBlockingAllocator` 只是没有任何方法的**空 trait**，在结构化匹配下**所有类型都会自动满足它**，无法在编译期拦截会睡眠/换页的阻塞分配器。

为此我们对比了两种表达方案：

| 方案 | 实现方式 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- | --- |
| **N-A** | 在空标记 trait 里塞一个约定式空壳方法 `function non_blocking_marker(): void;`，实现者手写空函数“盖章” | 不改 lexer/parser，改动最小、双前端固定点风险最低 | 写法约定式，未来若新增 `Send`/`Sync`/`Copy` 等 marker trait 需不断复制空壳函数模式 | 否决（用户 2026-12-30 拍板） |
| **N-B（采纳）** | 新增 `trait Sub: Super` 继承语法与 `impl Trait for Type;` 显式标记声明（`impl`/`for` 作上下文关键字） | 语义正统、零空壳函数污染，可直接复用于未来其他 marker trait；`A: NonBlockingAllocator` 同时校验父 trait 签名族与显式 `impl` | 需同步改动双前端 parser/AST/模块合并与语义表，故拆为独立切片 `M4b-1` 控制风险 | **采纳**（用户 2026-12-30 拍板） |

**代码对比示例**：

- **方案 N-A（已否决）**：

```matum
trait NonBlockingAllocator {
    function alloc_raw(size: usize, align: usize): Result(pointer(byte), core::AllocError);
    function free_raw(p: pointer(byte), size: usize, align: usize): void;
    function non_blocking_marker(): void;   // 约定式空壳标记
}

export function non_blocking_marker(a: Arena): void {}
```

- **方案 N-B（已采纳，ADR-0062）**：

```matum
// 支持 trait 继承
trait NonBlockingAllocator: Allocator { }

// 显式“盖章”（零运行时开销：不产生代码、符号或虚表）
impl NonBlockingAllocator for Arena;

function on_irq[A: NonBlockingAllocator](a: A): void {
    let r = alloc_raw(a, 64, 8);
}

on_irq(arena);          // ✓ 通过：已显式 impl 且满足父 trait Allocator 签名族
on_irq(blocking_heap);  // ✗ 编译报错：type 'BlockingHeap' does not implement trait 'NonBlockingAllocator'
```

- **历史 `new` / `delete` 处置取舍（决策 3）**：用户同步拍板采纳 **D-A**——立即在双前端将 `new`/`delete` 设为 `compile_error`，同步迁移 `src/lib/buffer.mtm`、`src/lib/jsonc.mtm` 及存量测试，一步到位落实 A1「无隐藏全局堆」。

---

## 3. 结合 Matum 代码实践的四维可行性评估

本节基于对双前端现行源码 `src/ir/irgen.c`（6003 行）与 `compiler/src/codegen_x64.mtm`（16034 行）的实地核查做出客观评估。

### 3.1 四维总评

| 评估维度 | 判定 | 核心依据与必须清醒认知的代价 |
| --- | --- | --- |
| **目标清晰** | ✅ 通过 | 紧扣 OS/BIOS/UEFI、零运行时负担、强静态检查与优化，明确划清“不做项”（无 GC、无隐式 Drop/Drop Flag、无 `'a`、无栈展开、无运行时 `AllocFlags`、无隐藏全局堆）。 |
| **逻辑自洽** | ✅ 通过 | 五条关键链路严丝合缝：显式 `Allocator` ↔ C1 带参消费、C1 ↔ `defer`/`errdefer` 共享 LIFO 栈、C1 ↔ B1 非逃逸借用、Arena-1 只读游标 ↔ XOR 独占、G1～G3/MMIO 隔离 ↔ `noalias` 数学前提，无局部打补丁或自相矛盾。 |
| **设计合理** | ✅ 通过 | 融合 Austral（Linear + 第二类借用）+ Hylo/Swift（独占法则）+ Zig（显式 Allocator + `defer`/`errdefer`）。**预期代价**：① 自定义结构体不能存 `ref`/`Slice`/`Str`，需改用状态与数据分离、索引池（如现有 `compiler/src/ast.mtm`）或 `linear` 容器；② `NonBlockingAllocator` 只管分配器不阻塞，不覆盖非分配类阻塞函数（合理的复杂度止损）。 |
| **实际可行** | ✅ 分阶段可行 | **M1（`ADR-0058`）阻力极低**：C11 `src/ir/irgen.c` L252–256 / L4314 / L5096（`defer_stmts`/`emit_defer_slice`）与 L2 `compiler/src/codegen_x64.mtm` L793–796 / L3623 / L8189（`unwind_defers`）已完全同构；`check_local_escape`（`irgen.c` L5597–5615）已验证函数级静态检查挂载点。**M2 可控**：在 M1 两态数据流上扩展为 `Uninit/Init/Consumed` 三态并在 `TypeTable` 挂 `is_linear` 标记，后端零改动。**M3/M4 需提前化解下方三大暗礁。** |

### 3.2 必须提前正视的三大工程暗礁与代码细节

1. **暗礁 1：L2 自举前端单文件体量过大（16,034 行）**
   - **事实**：`compiler/src/codegen_x64.mtm` 已达 16,034 行，语义检查与 x64 发射耦合在单文件中。
   - **风险**：M1/M2 往里新增百余行静态数据流 pass 尚可承受，但进入 M3（XOR 独占 + 结构体非重叠字段拆分 + 返回借用绑定）后，若继续堆叠在单文件内，双前端同步与定位固定点差异的成本会急剧上升。
   - **对策**：在 M2 收口后、M3 开工前，将 L2 静态分析 pass（`check_local_escape` / `check_definite_init` / `linear` / `borrow`）抽离为独立模块（如 `compiler/src/sema_mem.mtm`）。

2. **暗礁 2：V1（内置非逃逸 `Slice`/`Str`）对存量预置库与自举代码的迁移冲击**
   - **事实**：当前预置库（`src/lib/memory.mtm`、`buffer.mtm`、`core.mtm`）及存量 600+ 测试中，`Slice`/`Str` 均为普通 POD `struct`，部分结构体字段直接持有它们。
   - **风险**：若在 M3 直接一刀切禁止所有现有 `Slice`/`Str` 进入结构体字段，会立刻大面积破坏存量测试与 L2 自举固定点。
   - **对策**：M3 设计时明确过渡路径（例如拆分 `RawSlice`/`RawStr` 供 `unsafe` 结构体持久存储，将安全借用视图分批迁入 `core`/`alloc` 与自举前端）。

3. **暗礁 3：编译期安全收益与性能优化红利的时间差**
   - **事实**：Block-Argument SSA（ADR-0029）已 `Accepted` 但尚未实施。
   - **风险**：M1～M3 落地后可立即拿到 100% 编译期安全检查收益，但 `noalias` 寄存器提升与循环边界检查消除必须等 ADR-0029 及其优化遍落地后才能兑现。
   - **对策**：按“先语义契约与安全检查（M1～M3），后 SSA 优化消费（M4 衔接 ADR-0029）”节奏推进，不把优化器耦合进前端检查切片。

4. **代码风格一致性发现（`ADR-0058` 修订提示）**
   - 核查 `src/ir/irgen.c` L5220 / L5373 / L5395 可见既有 `defer` 诊断文案不带单引号（`return is not allowed inside defer`、`break cannot escape defer`、`continue cannot escape defer`），而 `ADR-0058`（Proposed）草案中暂写了带单引号形式；批准定稿 `ADR-0058` 时应统一对齐既有诊断风格。

---

## 4. 分阶段 ADR 与实施路线图（M1～M4）

遵循 Matum「按切片逐项 ADR、双前端（C11 + L2）同步、每切片 `verify.py --bootstrap` 全绿」纪律：

| 切片 | 目标范围 | 对应 ADR | 前置依赖 | 核心验收门槛 |
| --- | --- | --- | --- | --- |
| **M1（前置基建）** | 局部变量确定性初始化（`check_definite_init`，标量严格 + 聚合过渡边界）+ `errdefer`（共享 `defer` LIFO 栈、零 Drop Flag） | [ADR-0058](../../adr/0058-definite-init-and-errdefer.md)（`Proposed`，已起草） | ADR-0039、ADR-0048、TC-0181 | 双前端诊断文案逐字一致；`Ok` 路径 `errdefer` 0 指令；12 模块固定点一致 |
| **M2（销毁机制 C1）** | `linear` 类型标记、结构体传染性、use-after-move、分支汇合消费一致性、`defer`/`errdefer` 线性消费联动、`linear_into_raw`/`linear_from_raw` | [ADR-0059](../../adr/0059-linear-resources.md)（`Accepted`，待开卡实施） | M1（ADR-0058）、ADR-0057 | 零 Drop Flag；漏消费/重复消费/条件单分支消费均编译报错；双前端全绿 |
| **M3（访问与借用）** | XOR 可变独占检查（**函数内精简版 Polonius CFG/loan 数据流**，含非重叠字段拆分）、B1 禁止自定义结构体/全局存 `ref`、V1 内置非逃逸视图（含存量平滑迁移）、R1 返回借用隐式绑定、G1～G3 全局可变 `unsafe` 隔离 | [ADR-0060](../../adr/0060-borrow-exclusivity-and-global-isolation.md)（`Accepted`，按 M3a → M3b → M3c 切片实施） | M2、L2 `sema_mem.mtm` 拆模（`TC-0263` 已完成） | 扩容悬空与切片悬空均编译报错；例 1/2/3 与合法拆分借用全绿；13 模块固定点一致 |
| **M4a（未初始化收紧）** | `core::MaybeUninit(T)`、安全区 `address(uninit)` 禁令（策略 A）、聚合部分初始化收紧 | [ADR-0061](../../adr/0061-maybe-uninit-and-init-tightening.md)（`Accepted`，`TC-0268` 已落地） | M3（ADR-0060） | 双前端全绿；13 模块固定点一致 |
| **M4b（分配体系与淘汰 `new`/`delete`）** | N-B `trait Sub: Super` + `impl Trait for Type;`、`NonBlockingAllocator`（N1）、`Arena-1/2` 标准库参考实现、D-A 淘汰 `new`/`delete`（按 `M4b-1 → M4b-2 → M4b-3` 拆卡） | [ADR-0062](../../adr/0062-nonblocking-allocator-arena-and-new-delete.md)（`Accepted`，`TC-0269` 起实施） | M4a（ADR-0061） | 中断路径误传阻塞分配器编译报错；`Arena-1` 连续分配与防 `reset` UAF 全绿；`new`/`delete` 直接报错 |
| **M4c（原子序与边界检查）** | 五档原子序（`Ordering::*`）、数组/切片默认边界检查 + `get_unchecked` | [ADR-0063](../../adr/0063-atomic-orderings-and-slice-bounds-check.md)（`Accepted`，`TC-0274` / `TC-0275` 已落地） | M4b（ADR-0062） | 双前端全绿；13 模块固定点一致 |
| **M4d（SSA `noalias` 与边界检查消除）** | SSA `noalias` 标记、屏障保护、`IR_BOUNDS_CHECK` 与三规则保守消除、`--ssa-stats` 可观测统计 | [ADR-0064](../../adr/0064-ssa-noalias-and-bounds-check-elim.md)（`Accepted`，按 `M4d-1` / `M4d-2` 开卡实施） | M4c（ADR-0063）、ADR-0029 | 边界检查与 `noalias` 优化生效可观测 |
| **M5+（远期探索：`tatum+matum` 高低级协同）** | ① `matum↔tatum` 结构化内联汇编协同（类型偏移/寄存器约束穿透，衔接 ADR-0013）；② 轻量级 `requires`/`ensures` 契约（Debug 断言 + Release SSA 值域分析消除切片越界检查）；③ 基于 `tatum` 的轻量机器级 ABI/中断帧对称自检（明确不引入重型定理证明器） | 远期探索，待 M4 与 ADR-0029 成熟后另行立项 ADR | M4、ADR-0013、ADR-0029、`tatum` 协同 | 契约消除热点循环越界检查可观测；中断函数压栈/出栈对称性与禁 SSE 静态自检零漏报 |

---

## 5. 关联文档

- 选型结论权威登记：[docs/technology-selection.md](../../technology-selection.md) §2、§7
- 前置切片 M1 提案：[docs/adr/0058-definite-init-and-errdefer.md](../../adr/0058-definite-init-and-errdefer.md)（`Proposed`）
- 既有基线 ADR：ADR-0024（`volatile`）、ADR-0025（原子）、ADR-0029（Block-Argument SSA）、ADR-0032（`unsafe`）、ADR-0033（引用）、ADR-0034/0035（`Allocator`）、ADR-0039（`?` 与 `defer`）、ADR-0051（`panic`）、ADR-0057（`TypeTable`）
- 规划会话留痕：`.ai/sessions/SESSION-20261230-01.md`
