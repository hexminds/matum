---
title: 内存模型 M4a：MaybeUninit(T) 与确定性初始化规则收紧
adr_id: ADR-0061
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# ADR-0061 内存模型 M4a：`MaybeUninit(T)` 与确定性初始化规则收紧

## 状态

`Accepted`（2026-12-30 用户批准，L3；待开卡实施）

本 ADR 对应 [docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.3、§4 规划的 **M4 第一个子切片（M4a）**，承接 M1（[ADR-0058](./0058-definite-init-and-errdefer.md) / `TC-0260`）、M2（[ADR-0059](./0059-linear-resources.md) / `TC-0261`）与 M3（[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md) / `TC-0264`～`TC-0267`）。

**范围边界**：本 ADR **覆盖** `core::MaybeUninit(T)` 最小契约、安全区 `address(uninit)` 禁令（策略 A：`unsafe` 内放行）、以及聚合局部变量部分初始化收紧规则；**不含** `NonBlockingAllocator` / `Arena-1/2` / `new`/`delete` 报错（归 M4b，待另开 ADR）、**不含** 五档原子序与切片边界检查（归 M4c，待另开 ADR）、**不含** SSA `noalias` 与边界检查消除（归 M4d，待另开 ADR）。

## 背景

以下均为已核实事实，不含结论：

1. **M1 留下的过渡宽松边界**：[ADR-0058](./0058-definite-init-and-errdefer.md) 落地 `check_definite_init` 时，`MaybeUninit(T)` 尚未存在，为兼容存量库（如 `src/lib/buffer.mtm`、`src/lib/memory.mtm` 的 `let out: Slice; buf.as_slice(address(out));`）与 C/UEFI 出参写法，M1 暂允许两类宽松行为：
   - 对处于 `Uninit` 状态的变量取裸指针 `address(x)` 不报错，并**无条件将 `x` 标为 `Init`**；
   - 对处于 `Uninit` 状态的聚合局部变量（`struct` / `class` / 固定数组），允许通过字段赋值（`s.f = v`）、数组下标赋值（`a[i] = v`）、方法调用（`b.init()`）或 `address(s)` 整体转为 `Init`。
2. **该宽松边界存在真实 UB 漏检**：
   - 安全区 `let x: i32; let p: pointer(i32) = address(x); return x;` 会被误判为已初始化，直接返回未初始化栈垃圾；
   - 安全区 `let info: Info; fill_only_a(address(info)); return info;` 或只写了 `info.a` 就整体读取 `info`，未初始化字段会被静默放行。
3. **M4 后续切片依赖 `MaybeUninit(T)`**：M4b 的 `Arena-1`/`Pool` 与 L0 零分配缓冲（`FixedVec(T, N)` 等）需要类型安全、零运行时开销的延迟初始化原语，且 M1～M3 已具备完整 `linear` / `borrow` / `unsafe` 边界，可以安全收紧。
4. **用户已拍板策略 A（2026-12-30）**：安全区禁止对 `Uninit` 变量执行 `address(x)`（要求改用 `MaybeUninit(T)`），`unsafe` 块/函数内放行 `address(uninit)` 并视为程序员承诺由 FFI/出参完成初始化。

## 约束

- **I-01**：所有初始化收紧检查仍在前端（C11 `src/ir/irgen.c` 与 L2 `compiler/src/sema_mem.mtm`）完成，不引入反向依赖。
- **I-02**：`src/ir/` 不新增平台方言或运行时指令；`MaybeUninit(T)` 与 `T` 具有完全相同的尺寸与对齐，零额外判别位或运行时标志位。
- **I-03**：初始化状态与 `unsafe` 上下文检查在前端一次性完成，代码生成阶段不做二次推断。
- **I-05**：C11 与 L2 双前端实现一致的规则与诊断文案；L2 13 模块固定点 SHA256 一致。
- **I-06**：覆盖正例与 `compile_error` 负例，所有负例断言具体诊断文案片段；因规则收紧失效的存量正例按 `AGENTS.md` §5 迁入负例或最小面迁移至合法写法，不得静默删测或弱化断言。
- **I-10**：涉及 M1 语言规则收紧（L3），须本 ADR 批准为 `Accepted` 后方可开卡写实现代码。
- **确定性（P-01）**：检查顺序与诊断严格按词法序确定。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：`core::MaybeUninit(T)` + 安全区禁止 `address(uninit)`（`unsafe` 内放行）+ 聚合字段未写完禁整体读 | 彻底堵住安全区通过 `address(x)` 绕过确定性初始化的漏洞；零运行时开销；兼容 C/UEFI/OS 出参习惯，存量迁移面可控 | `unsafe` 内仍允许程序员通过 `address(uninit)` 承担出参写满契约；需迁移安全区存量延迟初始化测试与库代码 | **采纳**（用户 2026-12-30 拍板） |
| **B**：连 `unsafe` 内也禁止 `address(uninit)`，所有出参一律写成 `MaybeUninit(T)` + `as_mut_ptr()` | 规则零特例、完全统一，甚至“只写一半”风险也在 `assume_init()` 显式标出 | 对 C/OS/UEFI 高频 FFI 出参写法更啰嗦，存量 `unsafe` 测试与标准库迁移面显著扩大 | 否决，理由：收益边际递减，且不符合 Matum `unsafe` 隔离舱定位 |
| **C**：保留 M1 的宽松规则，仅新增 `MaybeUninit(T)` 作可选工具 | 零迁移成本 | `let x: i32; let p = address(x); return x;` 等栈垃圾 UB 在安全区仍然静默通过，违背“带着镣铐跳舞”理念 | 否决，理由：未能关闭 M1 已知安全盲区 |

## 决策

采纳方案 A。可执行契约如下：

### 决策 1：`core::MaybeUninit(T)` 最小契约

在 `src/lib/core.mtm`（及必要时编译器内建识别）提供零开销泛型容器 `MaybeUninit(T)`：

1. **内存布局**：与 `T` 相同的尺寸与对齐（无判别位、无初始化标志位），`size_of(MaybeUninit(T)) == size_of(T)` 且 `align_of(MaybeUninit(T)) == align_of(T)`；在 `#[layout(C)]` 或底层结构体中透明使用。
2. **安全操作（无需 `unsafe`）**：
   - `uninit(): MaybeUninit(T)` — 构造一个内容未初始化的实例（**不**触发栈清零，零运行时指令）；
   - `new(val: T): MaybeUninit(T)` — 构造一个已初始化实例；
   - `write(m: mut ref(MaybeUninit(T)), val: T): void` — 覆盖写入完整 `T` 值；
   - `as_mut_ptr(m: mut ref(MaybeUninit(T))): pointer(T)` / `as_ptr(m: ref(MaybeUninit(T))): pointer(immut T)` — 获取原始指针（指针解引用仍受 `unsafe` 管辖，ADR-0032）。
3. **非安全操作（须在 `unsafe` 块/函数内调用）**：
   - `assume_init(m: MaybeUninit(T)): T` — 按值取出 `T`（若 `T` 为 `linear`，返回值为已初始化待消费的线性值；若 `m` 实际未初始化则为 UB，由程序员承诺）；
   - `assume_init_ref(m: ref(MaybeUninit(T))): ref(T)` / `assume_init_mut(m: mut ref(MaybeUninit(T))): mut ref(T)` — 将已初始化内容借用为安全引用（遵循 M3 B1/XOR/R1 规则）。
4. **明确不做的事**：不在 `MaybeUninit(T)` 上附加运行期布尔标志位，不在作用域退出时自动销毁内容（与 C1 无隐式 Drop 一致）。

> **实现注记**：若现有双前端单态化泛型对 `struct` 泛型方法或无参泛型函数 `MaybeUninit::uninit[T]()` 存在表达限制，实施卡允许以编译器内建原语或带类型实参的函数形式（如 `maybe_uninit[T]()` / `assume_init`）提供等价契约，并在实施卡中记录与本节的对应关系；但安全/`unsafe` 边界与零开销布局不变。

### 决策 2：收紧 `address(uninit)` 规则（策略 A）

在 C11 `src/ir/irgen.c` 与 L2 `compiler/src/sema_mem.mtm` 的 `check_definite_init` 中：

1. **安全区（`!in_unsafe`）**：
   - 对处于 `Uninit` 状态的局部变量（无论标量还是聚合）执行 `address(x)`，报 `compile_error`：
     - `cannot take address of uninitialized local variable '<name>' outside unsafe block`
   - 若安全区确实需要延迟初始化或传指针写入，须改用 `MaybeUninit(T)`。
2. **`unsafe` 块/函数内（`in_unsafe`）**：
   - 允许对处于 `Uninit` 状态的局部变量执行 `address(x)`，并在该表达式后保守将 `x` 置为 `Init`（保持对 UEFI / C ABI / OS 内核出参写法的兼容性，契约责任显式归入 `unsafe` 边界）。
   - 注意：仅在 `address(x)` 本身处于 `unsafe` 上下文时放行；若未初始化变量先被读取再取址，仍在读取处报既有 `use of uninitialized local variable '<name>'`。

### 决策 3：收紧聚合局部变量的确定性初始化（最小可行版）

1. **禁止“只写一个字段就整体读”**：
   - 对于未初始化的 `struct` 局部变量 `let s: S;`，M4a 不再在首次字段赋值 `s.a = 1;` 后就把整个 `s` 无条件提升为 `Init`。
   - 若 `s` 是无整体赋值的普通 `struct`，仅在：
     - 显式整体赋值（`s = S { ... };` 或 `let s: S = ...;`）；
     - **`unsafe` 内** 执行 `address(s)`；
     - 调用已标记为初始化器/方法且位于受控 `unsafe` 内（过渡迁移清单见实施卡）
     时，才将 `s` 置为 `Init`。
   - 在整体 `Init` 前读取单个**未赋值**字段、或整体读取/返回/按值传参/整体 `borrow(s)`，报 `compile_error`：`use of uninitialized local variable '<name>'`。
2. **字段级位掩码（按需最小化）**：
   - 对于字段数不超过上限（如 32/64）的普通 `struct`，可逐字段记录已初始化状态：对 `s.a` 赋值仅标记字段 `a` 为 `Init`，随后允许读取 `s.a`；仅当全部字段均已 `Init` 时才视作整体 `s` 为 `Init`。
   - 固定数组与超出字段位宽上限的大型结构体保持保守：未整体赋值（或安全区使用 `MaybeUninit`）前不允许整体按值读取；仍允许下标赋值 `a[i] = v;` 后按下标读取（数组逐元素证明超出本切片范围）。
3. **存量兼容与迁移纪律**：
   - 开工前须全仓排查 `src/lib/`、`compiler/src/` 与 `tests/` 中触发新禁令的位置（预期集中在 `buffer.mtm`、`memory.mtm` 及旧测试的 `let out: Slice; buf.as_slice(address(out));` 写法）；
   - 能用整体字面量或 `MaybeUninit(T)` 迁移的，一律迁入安全写法；确属底层 FFI/出参契约的，显式包裹 `unsafe { ... }`，不得静默关闭检查。

### 决策 4：双前端诊断文案（逐字一致）

| 触发场景 | 诊断文案 |
| --- | --- |
| 读取/借用未初始化标量或未完整初始化聚合（复用 M1） | `use of uninitialized local variable '<name>'` |
| 安全区对未初始化局部变量执行 `address(x)` | `cannot take address of uninitialized local variable '<name>' outside unsafe block` |
| 安全区调用 `assume_init` / `assume_init_ref` / `assume_init_mut`（复用 ADR-0032） | 按既有 `unsafe` 诊断文案拦截 |

## 理由

1. **闭环 M1 留下的确定性初始化漏洞**：将安全区里隐含的“盲信出参写满”显式化为 `unsafe` 契约或 `MaybeUninit(T)`，完全符合 Matum「带着镣铐跳舞」哲学。
2. **零运行时开销**：`MaybeUninit(T)` 不引入任何栈清零或初始化标志位，内核大缓冲与热路径性能零回退。
3. **存量与 FFI 成本可控**：策略 A 避免了对大量 C/UEFI 出参代码的机械改写，同时把安全区的所有漏检口彻底封死。
4. **为 M4b 铺路**：`Arena-1`、`Pool`、`FixedVec(T, N)` 等容器可安全基于 `MaybeUninit(T)` 构建，无需依赖宽松的编译器特例。

## 后果

- **正面**：
  - 安全区彻底杜绝 `let x: i32; let p = address(x); return x;` 与“只写一半结构体就整体读”两类未初始化 UB；
  - `core::MaybeUninit(T)` 提供与 Rust/Zig 同级别的零开销未初始化内存逃生舱。
- **负面**：
  - 安全区中依赖 `address(uninit)` 充当出参的存量代码与测试须迁移（改为 `MaybeUninit(T)`、整体赋值或包裹 `unsafe`）；
  - 双前端 `check_definite_init` 需新增 `unsafe` 深度感知与最小字段初始化追踪，并重验 L2 13 模块固定点。
- **中性 / 后续义务**：
  - 批准为 `Accepted` 后开实施卡（L3），双前端同步落地并更新 `docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md` 与 `tests/`，收口必跑 `python tools/verify.py --bootstrap`。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 检查仍位于前端 `irgen` / `sema_mem.mtm` |
| I-02 | 否 | 纯前端静态检查与零开销库类型，无 IR 方言 |
| I-03 | 是 | 初始化状态与 `unsafe` 判定在前端一次性完成 |
| I-04 | 否 | 不影响外部汇编器与链接器 |
| I-05 | 是 | C11 与 L2 双前端同步实现，13 模块固定点 SHA256 一致 |
| I-06 | 是 | 正/负例与存量升级迁移按 `AGENTS.md` §5 保留覆盖 |
| I-07 | 是 | 已批准为 `Accepted`；实现落地前不得写成既有能力 |
| I-08 | 是 | 初始版本 `0.1`，索引同步 `+0.1` |
| I-09 | 否 | 不涉及生成物作为事实源 |
| I-10 | 是 | 本 ADR 即为 M4a 规则收紧（L3）的前置决策 |
| I-11 | 是 | 批准并实施时同步 FR 与追踪矩阵 |
| I-12 | 否 | 后端零改动 |

## 复审触发条件

- **存量库/测试迁移面超预期**：若 `src/lib/` 或 `compiler/src/` 中有大量方法依赖 `let b: T; b.init();` 而难以在单卡内收敛，允许将 M4a 拆分为 `M4a-1`（落地 `MaybeUninit(T)` 与安全区 `address(uninit)` 禁令）与 `M4a-2`（收紧聚合字段级初始化），控制单卡验证面。
- **策略 A 被实际 `unsafe` 误用证明不够严**：若 `atalanta` 或本仓出现由 `unsafe { address(uninit) }` 导致的真实未初始化缺陷，可复审升级至策略 B。

## 关联

- 规划与路线图：[docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.3、§4、[docs/plan/roadmap.md](../plan/roadmap.md)（T-25）
- 前置 ADR：[ADR-0032](./0032-unsafe-boundary.md)（`unsafe` 边界）、[ADR-0058](./0058-definite-init-and-errdefer.md)（M1 确定性初始化与过渡边界）、[ADR-0059](./0059-linear-resources.md)（M2）、[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md)（M3）
- 后续切片：M4b（`NonBlockingAllocator` / `Arena-1/2` / `new`/`delete` 直接报错，待开 ADR）、M4c（五档原子序 / 边界检查，待开 ADR）、M4d（SSA `noalias`，待开 ADR）
