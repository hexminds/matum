---
title: 内存模型 M4d：SSA noalias 标记与边界检查消除优化
adr_id: ADR-0064
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# ADR-0064 内存模型 M4d：SSA `noalias` 标记与边界检查消除优化

## 状态

`Accepted`（2026-12-30 用户批准，L3；拍板 Q1=`NA-A`、Q2=`BC-A`+双切片 `M4d-1`/`M4d-2`、Q3=`--ssa-stats` 4 项统计字段）

本 ADR 对应 [docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §4 规划的 **M4 第四个子切片（M4d）**，承接 M3（[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md) XOR 独占与非逃逸借用）、M4c（[ADR-0063](./0063-atomic-orderings-and-slice-bounds-check.md) 五档原子序与数组/切片默认边界检查）以及 Block-Argument SSA 优化底座（[ADR-0029](./0029-block-argument-ssa-ir.md)）。

**范围边界**：本 ADR **覆盖** ① 将安全区 `mut ref(T)` / 局部非逃逸借用的 `noalias` 独占性事实传递至 Block-Argument SSA IR 并保持可观测；② 在 SSA 中显式表达平台无关的边界检查 `IR_BOUNDS_CHECK`（解除 `emit_bounds_panic` 对 `ssa_func->incomplete = 1` 的阻塞）并实现确定性的编译期/循环边界检查消除优化遍；③ 确保 `ssa_optimize_program` 严格尊重 `IRF_VOLATILE`、`IRF_ATOMIC` 与 `IR_FENCE`（含 `Acquire` / `Release` / `AcqRel` 编译器屏障）而不重排或删除受保护内存访问。**不含** L2 自举前端全量 SSA 后端切换、**不含** LLVM 级跨函数别名分析或完整 Polyhedral 循环优化。

## 背景

以下均为已核实事实，不含结论：

1. **Block-Argument SSA 现状（[ADR-0029](./0029-block-argument-ssa-ir.md)）**：
   - `src/ir/ssa.h` / `src/ir/ssa.c` 已具备 `SsaProgram` / `SsaFunc` / `SsaBlock` / `SsaInstr` / `SsaValue` 数据结构、结构校验器（`ssa_validate_program`）、基础优化固定点（`ssa_optimize_program`，含单块叶子内联、常量折叠、不可达块清理、DCE、死块参数消除）以及 `ssa_lower_to_ir_with_meta` / `--ssa-opt` / `--ssa-stats` / `--ssa-codegen` 观察与试验开关。
   - `SsaFunc` / `SsaValue` / `SsaInstr` 目前均**无 `noalias` 标记字段**，前端在 M3（[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md)）验证的 `mut ref(T)` 独占性信息在进入 SSA 后丢失。
2. **默认边界检查与 SSA 脱节现状（[ADR-0063](./0063-atomic-orderings-and-slice-bounds-check.md) / `TC-0275`）**：
   - `src/ir/irgen.c`（L4046–4115）的 `emit_bounds_panic` 在生成 `panic("index out of bounds")` + `IRI_TRAP` 时，直接置位 `cx->ssa_func->incomplete = 1`。
   - `ssa_optimize_program`（`src/ir/ssa.c` L1885）遇到 `f->incomplete` 会直接跳过整个函数，导致**任何包含运行期数组/切片下标访问的函数都无法进入 SSA 优化与 `--ssa-codegen`**。
3. **原子内存序与编译器屏障现状（[ADR-0063](./0063-atomic-orderings-and-slice-bounds-check.md) / `TC-0274`）**：
   - `src/ir/ir.h`（L126–133、L165–166）已新增 `IR_ORD_SEQ_CST`～`IR_ORD_ACQ_REL` 以及 `IrInstr.atomic_order` / `atomic_fail_order`。
   - 在 x86-64 TSO 下，`IR_FENCE(Acquire/Release/AcqRel)` 仅作为编译器屏障（0 字节机器指令），后续任何 SSA 优化遍都不得删除或跨越它重排内存操作。

## 约束

- **I-01**：前端只输出独占性事实（`noalias`）与平台无关的 `IR_BOUNDS_CHECK` 语义；SSA 优化遍不反向依赖 AST 或前端语义表。
- **I-02**：`src/ir/` 禁止出现寄存器名、汇编助记符（`cmp`/`jae`/`mfence`/`lock`）或 ABI 常量；`noalias` 与 `IR_BOUNDS_CHECK` 均为纯平台无关表示。
- **I-03**：`noalias` 资格判定只在前端语义阶段完成一次（基于已通过 M3 借用检查的类型与 `unsafe` 边界）；SSA 优化遍仅消费该标记，不重新做类型/借用推导。
- **I-05**：`src/ir/ir.h` 与 `src/ir/ssa.*` 当前属 C11 侧 SSA 试验管线；L2 自举前端暂不要求同期实现 SSA 优化器，但必须保持语义与默认边界检查结果一致、L2 13 模块固定点不受影响。
- **I-06**：覆盖正常路径、边界条件（运行期越界仍必须触发 `panic`）、反例（裸指针 `pointer(T)` 不得标 `noalias`、含 `volatile`/`atomic`/`fence` 的访问不得被跨屏障消除）与 `--ssa-opt` / `--ssa-stats` 可观测输出。
- **I-07 / I-10**：涉及 IR/SSA 契约扩展（新增 `IR_BOUNDS_CHECK` 操作码或标志与 `noalias` 元数据），本 ADR 批准为 `Accepted` 前不得修改实现代码。
- **确定性（P-01）**：优化迭代次数有界、遍历顺序固定，输出文本与统计数字逐字节确定。
- **保守正确性**：**宁可漏消一次边界检查，绝不误消一次可能越界的访问**；对于无法证明 `0 <= idx < len` 的路径，必须保留运行期边界检查。

## 备选方案

### 方案 A：SSA `noalias` 表达方式

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **NA-A（推荐）**：在 `SsaValue` 与 `IrInstr`（标志 `IRF_NOALIAS`）上携带布尔 `noalias` 标记（仅对 `mut ref(T)` 形参、经 XOR 验证的局部非逃逸借用、以及 `Arena-1` 只读游标返回切片置位）；`--ssa` / `--ssa-opt` 输出显式打印 `[noalias]` | 零新语法、与现有 `SsaValue` 元数据模型（`is_array`/`is_param`/`is_string`）同构；前端判定一次即可随值传播；`--ssa-stats` 可直接统计 `noalias_values` / `noalias_params` | 仅表达“与本函数其他指针/全局不别名”的基础独占契约，不表达成对别名图（pair-wise alias set） | **推荐** |
| **NA-B**：在 SSA 层实现完整的 LLVM 风格 TBAA + AliasSet 矩阵 | 理论精度最高 | 复杂度与双前端维护成本剧增，超出 M4d 最小闭环目标 | 否决 |
| **NA-C**：仅在文档中承诺 `noalias`，不在 IR 中显式记录 | 零改动 | 违反 I-07 与“优化生效可观测”验收标准 | 否决 |

**正/反代码示例**：

```matum
// 正例：mut ref(T) 形参经过 ADR-0060 XOR 独占检查，SSA 可安全标注 [noalias]
function add_pair(dst: mut ref(i32), src: ref(i32)): void {
    dereference(dst) = dereference(dst) + dereference(src);
    // --ssa-opt 可观测：dst [noalias]，src 与 dst 不重叠，可缓存 src 值
}

// 反例：裸指针 pointer(T) 处于 unsafe 语义域，可能互为别名，禁止标 [noalias]
unsafe function copy_raw(dst: pointer(i32), src: pointer(i32)): void {
    dereference(dst) = dereference(src);
    // --ssa-opt：dst / src 无 [noalias] 标记，必须保守假设可能重叠
}
```

### 方案 B：SSA 边界检查表达与消除方式

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **BC-A（推荐）**：在 SSA 中保留/新增显式 **`IR_BOUNDS_CHECK(idx, len)`** 指令（替代直接置 `incomplete = 1`），`ssa_optimize_program` 对其执行保守消除：① 编译期常量 `0 <= idx < len`（如常量传播折叠后）直接删除；② 支配路径已证明相同 `(idx, len)` 检查通过的重复检查删除；③ 规范递增计数循环（`i = 0` 初值、`i < N` / `i < len` 守卫、块内无负向修改且步长 `> 0`）内的 `IR_BOUNDS_CHECK(i, len)` 消除；Lowering 时剩余的 `IR_BOUNDS_CHECK` 确定性展开为 `cmp >= unsigned` + `jz ok` + `panic("index out of bounds")` + `trap` | 彻底解除 `emit_bounds_panic` 对 SSA 的阻塞；优化遍无需脆弱地模式匹配 `IR_BINOP + IR_JZ + panic + trap` 四指令序列；`--ssa-opt` 与 `--ssa-stats` 能精确对比前后 `bounds_checks` 数量 | 需在 `ir.h` / `ssa.c` 新增 `IR_BOUNDS_CHECK` 指令及 Lowering 分支（单处改动，线性 `irgen` 可保持原路径） | **推荐** |
| **BC-B**：保持 `irgen` 展开为 `IR_BINOP >=` + `IR_JZ` + `panic`，在 SSA 中做模式匹配消除 | 不新增 `IrOp` | 模式脆弱，易受内联/常量折叠/块合并影响；且仍需为 `panic` + `trap` 补齐 SSA 发射 | 否决 |
| **BC-C**：将边界检查消除推迟到后端汇编层 | 不碰 SSA | 违背 I-01/I-03，无法复用于多个后端（x64/8086/未来 ARM64） | 否决 |

**正/反代码示例**：

```matum
// 正例：规范递增循环且上界 == 数组长度，M4d-2 可安全消除运行期 IR_BOUNDS_CHECK
function sum_arr(a: i32[8]): i32 {
    let s: i32 = 0;
    let i: i32 = 0;
    while i < 8 {
        s = s + a[i];   // 证明 0 <= i < 8：--ssa-opt 中 bounds_check 被消除，bounds_checks_removed = 1
        i = i + 1;
    }
    return s;
}

// 反例：外部传入未知索引，无法证明 idx < 8，必须保留 IR_BOUNDS_CHECK
function read_at(a: i32[8], idx: i32): i32 {
    return a[idx];      // --ssa-opt 中仍保留 bounds_check idx, 8，越界必 panic
}
```

## 决策（提案）

### 决策 1：SSA `noalias` 元数据与屏障保护（`M4d-1`）

1. 在 `src/ir/ir.h` 的指令标志枚举末尾追加 `IRF_NOALIAS = 1024`（不改变既有标志位值）。
2. 在 `src/ir/ssa.h` 中为 `SsaValue` 新增 `int is_noalias;`，在 `SsaFunc` 新增 `int *param_noalias;`（或由形参 `SsaValue` / 块 0 `params` 标注），并在 `ssa_print_program` 中对 `is_noalias == 1` 的参数/值打印 `[noalias]`。
3. **前端置位规则（仅在 `src/ir/irgen.c` 完成一次）**：
   - `mut ref(T)` 形参（经 M3 ADR-0060 校验独占）置 `is_noalias = 1`；
   - `pointer(T)` / `pointer(immut T)` 裸指针、全局可变变量地址、`volatile`/`atomic` 指针**一律保持 `is_noalias = 0`**；
   - 对带有 `IRF_NOALIAS` 的 `IR_LOAD_IND` / `IR_STORE_IND`，允许后续优化遍将其与其他非重叠地址区分；
4. **屏障保护铁律**：`ssa_optimize_program`（含 DCE、常量传播、内联与未来的 CSE/LICM）必须将 `IR_FENCE`（**全部五档内存序，含 `Acquire`/`Release`/`AcqRel` 编译器屏障**）、`IRF_VOLATILE`、`IRF_ATOMIC` 与 `IR_BOUNDS_CHECK` 视为有副作用/不可消除锚点，严禁删除或跨越它们重排内存访问。

### 决策 2：SSA `IR_BOUNDS_CHECK` 与保守消除遍（`M4d-2`）

1. 在 `src/ir/ir.h` 新增平台无关操作码 `IR_BOUNDS_CHECK`（语义：若 `unsigned(lhs) >= unsigned(rhs)`，触发 `"index out of bounds"` panic 并 trap；不产生返回值，无 `has_result`）。
2. 在 `src/ir/irgen.c` 的 `emit_runtime_bounds_check` 开启 SSA 双发射（`cx->ssa_on`）时，向 `cx->ssa_cur` 发射 `IR_BOUNDS_CHECK(ssa_idx, ssa_len)`，**不再**对数组/切片边界检查置位 `cx->ssa_func->incomplete = 1`。
3. 在 `src/ir/ssa.c` 的 `ssa_optimize_program` 中新增 `ssa_elim_bounds_checks_func(SsaFunc *f)`：
   - **规则 1（常量证明）**：当 `lhs` 与 `rhs` 均为 `IRV_IMM` 且 `(unsigned long long)lhs.imm < (unsigned long long)rhs.imm` 时，删除该 `IR_BOUNDS_CHECK`；若 `>=` 则保留（运行期仍会 panic）。
   - **规则 2（同块支配去重）**：同一基本块内若先前已有完全相同 `(lhs.id, rhs.id)` 的 `IR_BOUNDS_CHECK`（且无修改），删除后续重复检查。
   - **规则 3（规范计数循环证明）**：识别形如 `i = 0`（非负常量初值）→ 块头 `br (i < N)` → 循环体使用 `i` 作索引且 `len >= N` → 回到块头仅做 `i = i + 1`（严格正步长且无溢出的 `i32`/`i64`/`usize`）的规范结构，消除该 `IR_BOUNDS_CHECK(i, len)`。
4. 在 `ssa_lower_to_ir_with_meta` 中，剩余的 `IR_BOUNDS_CHECK` 确定性降级为 `IR_CAST(U64)` + `IR_BINOP(>=, IRF_WIDE|IRF_UNSIGNED)` + `IR_JZ ok` + `IRI_PANIC_DEFAULT("index out of bounds")`（或 `#[panic_handler]`）+ `IRI_TRAP` + `IR_LABEL ok`。
5. 在 `--ssa-stats` 输出中新增可观测统计字段：`noalias_values`、`bounds_checks_before`、`bounds_checks_after`、`bounds_checks_removed`。

### 决策 3：切片划分

- **`M4d-1`**：`IRF_NOALIAS` + `SsaValue.is_noalias` + `irgen.c` 独占参数置位 + `--ssa` / `--ssa-opt` `[noalias]` 打印 + `IR_FENCE`/`IRF_VOLATILE`/`IRF_ATOMIC` 屏障保护用例（`tests/ir_ssa/`）。
- **`M4d-2`**：`IR_BOUNDS_CHECK` + `emit_runtime_bounds_check` SSA 双发射 + `ssa_elim_bounds_checks_func`（三规则）+ `ssa_lower_to_ir_with_meta` 展开 + `--ssa-stats` 统计与正/负/边界用例（`tests/ir_ssa/` + `tests/arrays/`）。

## 理由

1. 兑现 [memory-model-plan.md](../plan/memory-model-plan.md) §3.2 暗礁 3：把 M3（XOR 独占）与 M4c（默认边界检查）在前端建立的静态安全事实真正喂给 ADR-0029 SSA 优化器，形成可观测的性能红利。
2. 保持双前端与后端简洁：不改动 L2 `compiler/` 与 `x64_ir.c`/`backend_8086.c` 的既有发射逻辑（`IR_BOUNDS_CHECK` 在 Lowering 时展开为已有 TAC 指令），爆炸半径完全收口在 `src/ir/` 与 `--ssa*` 观察器内。

## 负面后果

- **正**：含运行期数组/切片访问的函数首次可完整进入 SSA 优化与 `--ssa-codegen`；`noalias` 与边界检查消除均可经 `--ssa-opt` / `--ssa-stats` 量化验收。
- **负**：`IR_BOUNDS_CHECK` 属于 SSA 专有语义，线性 IR 暂不直接发射它（由 Lowering 展开），短期内存在两条路径的轻微不对称。
- **中性**：`SsaValue` 与 `SsaInstr` 仅增加平台无关标量字段，不影响 L2 13 模块固定点哈希。

## 不变量合规检查

| 不变量 | 影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 仍遵循单向管线，前端发事实，SSA 消费事实 |
| I-02 | 是 | `IRF_NOALIAS` 与 `IR_BOUNDS_CHECK` 均为纯平台无关表示 |
| I-03 | 是 | `noalias` 资格判定只在前端完成一次，优化遍不重推借用 |
| I-05 | 否 | 不影响 L2 固定点；运行期边界检查语义与 L2 完全一致 |
| I-06 | 是 | 新增正/反/边界/屏障与统计可观测用例 |
| I-07 | 是 | 批准前不写入实现代码，不宣称已具备优化能力 |
| I-10 | 是 | L3 IR 契约变更，本 ADR 先行 |

## 复审触发条件

- 若后续引入完整 SSA 后端（取代线性 IR），复审是否将 `IR_BOUNDS_CHECK` 推广至所有后端直接发射。
- 若发现规范循环消除在复杂 `continue` / `break` / 多步长场景漏消率影响内核热点，再另立 ADR 引入完整支配树与值域传播（Range Analysis）。

## 关联

- [docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §4（M4d 规划）
- [docs/adr/0029-block-argument-ssa-ir.md](./0029-block-argument-ssa-ir.md)（Block-Argument SSA）
- [docs/adr/0060-borrow-exclusivity-and-global-isolation.md](./0060-borrow-exclusivity-and-global-isolation.md)（XOR 独占与 `noalias` 前提）
- [docs/adr/0063-atomic-orderings-and-slice-bounds-check.md](./0063-atomic-orderings-and-slice-bounds-check.md)（五档原子序与默认边界检查）

## 待用户拍板项

以下 3 项决策直接决定 `M4d` 的 IR 契约、优化边界与验收方式，每项均附背景与实际例子说明。

### Q1：`noalias` 标记范围——是否仅覆盖 `mut ref(T)` 形参/局部独占借用，裸指针 `pointer(T)` 一律保守不标？（推荐：NA-A）

**背景介绍**：

- 在底层编译优化中，阻止编译器“少读一次内存、把值缓存在寄存器里”的最大障碍叫 **指针别名（Pointer Aliasing）**——编译器不知道两个指针 `dst` 和 `src` 是否指向同一块内存。如果怀疑它们可能重叠，每次写 `*dst` 后都必须假设 `*src` 的值可能被改写，从而被迫重新从内存加载。
- Matum 在 M3（[ADR-0060](./0060-borrow-exclusivity-and-global-isolation.md)）已经通过借用检查保证了：**安全区 `mut ref(T)` 存活期间，不存在指向同一对象的其他 `ref(T)` 或 `mut ref(T)`**。但在当前代码里，这个“保证不重叠”的事实进入 SSA IR（`src/ir/ssa.h`）后就丢掉了。
- 与此同时，处于 `unsafe` 语义域的裸指针 `pointer(T)`（例如 C FFI、MMIO 寄存器、侵入式链表节点）**没有**经过 XOR 独占检查，两个裸指针完全可能指向同一地址或同一硬件寄存器。

**实际例子**：

```matum
// 例 1（可标 [noalias]）：mut ref(T) 经 ADR-0060 保证 dst 与 src 绝不指向同一对象
function accum_twice(dst: mut ref(i32), src: ref(i32)): void {
    dereference(dst) = dereference(dst) + dereference(src);
    dereference(dst) = dereference(dst) + dereference(src);
}
// - 若不标 [noalias]：写回 dst 后，编译器必须怀疑 src 可能被改写，第二次被迫重新 load_ind src。
// - 若标 [noalias]：编译器确知 dst 与 src 不重叠，可直接复用第一次 load_ind src 的寄存器值。

// 例 2（严禁标 [noalias]）：裸指针可能别名（比如调用方传入 copy_raw(p, p) 或相邻重叠区）
unsafe function copy_raw(dst: pointer(i32), src: pointer(i32)): void {
    dereference(dst) = dereference(src);
    dereference(dst) = dereference(dst) + dereference(src);
}
// 若错误给 dst/src 标了 [noalias]，当 dst == src 时，优化器复用旧值就会算错。

// 例 3（严禁标 [noalias] + 严禁跨屏障重排）：内核发布/获取模式（ADR-0063）
unsafe function publish_flag(data: pointer(i32), ready: pointer(i32)): void {
    dereference(data) = 42;
    memory_barrier(Ordering::Release); // x64 TSO 下为 0 字节编译器屏障，绝不能删
    atomic_store(ready, 1, Ordering::Relaxed);
}
// 若删除或跨越 IR_FENCE 重排，ready = 1 可能先于 data = 42 发射，引发并发可见性 bug。
```

**选项对比**：`NA-A`（推荐，保守正确，仅 `mut ref(T)` / 局部独占借用标 `[noalias]`） vs 扩大到裸指针（危险，易引发误优化）。

---

### Q2：边界检查表达与切片划分——是否新增 `IR_BOUNDS_CHECK` 并将 `M4d` 拆为 `M4d-1` / `M4d-2` 两张卡？（推荐：BC-A + 双切片）

**背景介绍**：

- 在 `M4c-2`（[ADR-0063](./0063-atomic-orderings-and-slice-bounds-check.md) / `TC-0275`）中，为了默认内存安全，所有运行期数组/切片下标访问 `a[i]` 都自动插入了边界检查：若 `usize(i) >= len` 则调用 `panic("index out of bounds")` 并 trap。
- **但这里存在一个直接冲突**：`src/ir/irgen.c` 的 `emit_bounds_panic`（L4079）在开启 SSA 双发射时直接设置了 `cx->ssa_func->incomplete = 1`，而 `src/ir/ssa.c` 的 `ssa_optimize_program`（L1885）**只要看到 `incomplete == 1` 就跳过整个函数**。结果就是：现在任何一个包含 `a[i]` 运行期下标的函数（几乎涵盖所有真实算法与内核循环），都完全无法进入 SSA 优化或 `--ssa-codegen`。
- 如果不新增显式 `IR_BOUNDS_CHECK(idx, len)` 指令，优化遍就只能用脆弱的模式匹配去认 `IR_BINOP(>=) + IR_JZ + panic + trap` 四条散装指令，一旦中间插了内联或常量折叠就会认不出来。

**实际例子**：

```matum
// 例 1（规范递增循环 → 可安全消除）：
function sum_arr(a: i32[8]): i32 {
    let s: i32 = 0;
    let i: i32 = 0;
    while i < 8 {
        s = s + a[i];   // 现状：emit_bounds_panic 置 incomplete=1，整函数跳过 SSA 优化
                        // BC-A：发 IR_BOUNDS_CHECK(i, 8)；优化遍证明 0 <= i < 8 后删除检查
        i = i + 1;
    }
    return s;
}

// 例 2（同块重复检查 → 可安全去重）：
function sum_pair(a: i32[8], idx: i32): i32 {
    let x: i32 = a[idx]; // 第一次检查：保留 IR_BOUNDS_CHECK(idx, 8)（越界在此 panic）
    let y: i32 = a[idx]; // 第二次检查：idx 与 len 均未变，删除重复检查
    return x + y;
}

// 例 3（无法证明的外部索引 → 必须保留）：
function read_at(a: i32[8], idx: i32): i32 {
    return a[idx];       // 无法证明 0 <= idx < 8：保留 IR_BOUNDS_CHECK(idx, 8)，越界必 panic
}
```

**为什么拆成两张卡（`M4d-1` / `M4d-2`）**：
- `M4d-1`（`noalias` + 屏障保护）：只给 `SsaValue`/`IrInstr` 加元数据、打印 `[noalias]`、补齐 `IR_FENCE`/`IRF_VOLATILE`/`IRF_ATOMIC` 屏障测试，改动小、不改控制流，容易快速验证。
- `M4d-2`（`IR_BOUNDS_CHECK` + 三规则消除）：涉及新增 `IrOp`、解除 `incomplete = 1`、Lowering 展开为 `panic` 分支以及循环模式分析，单独成卡更容易定位回归并严格回归测试 `tests/arrays/` 与 `tests/ir_ssa/`。

---

### Q3：`--ssa-stats` 可观测指标——是否新增 `noalias_values`、`bounds_checks_before`、`bounds_checks_after`、`bounds_checks_removed`？（推荐：采纳）

**背景介绍**：

- 架构宪章与 `memory-model-plan.md` §4 对 `M4d` 写明的硬性验收门槛是：**「边界检查与 `noalias` 优化生效可观测」**。
- 在 Matum 中，目前没有一套 LLVM 风格的 pass 调试日志；现有 `--ssa-stats`（`src/main.c` L221）是唯一的量化优化前后对比入口。如果只靠人眼翻 `--ssa-opt` 文本，很难写自动化回归断言，也容易在后续重构时不小心把优化弄失效却没人发现（静默退化）。

**实际例子**（`matumc --ssa-stats tests/ir_ssa/test_ssa_bounds_elim.mtm` 预期输出片段）：

```text
=== SSA STATS ===
@sum_arr:
  instrs: 14 -> 13 (-1)
  noalias_values: 0
  bounds_checks_before: 1
  bounds_checks_after: 0
  bounds_checks_removed: 1

@sum_pair:
  instrs: 9 -> 8 (-1)
  noalias_values: 0
  bounds_checks_before: 2
  bounds_checks_after: 1
  bounds_checks_removed: 1

@read_at:
  instrs: 5 -> 5 (0)
  noalias_values: 0
  bounds_checks_before: 1
  bounds_checks_after: 1
  bounds_checks_removed: 0

@accum_twice:
  noalias_values: 1
  bounds_checks_before: 0
  bounds_checks_after: 0
  bounds_checks_removed: 0
```

有了这四个确定性字段，测试用例可以直接断言：
- `@sum_arr`：`bounds_checks_removed: 1`、`bounds_checks_after: 0`（证明循环消除真生效）；
- `@sum_pair`：`bounds_checks_before: 2`、`bounds_checks_after: 1`（证明同块去重真生效，且没误删第一次检查）；
- `@read_at`：`bounds_checks_after: 1`（证明未知索引没有被误消，安全底线守住）；
- `@accum_twice`：`noalias_values: 1`（证明 `mut ref(T)` 独占性真传到了 SSA）。

**选项**：采纳这 4 个字段并同步写入 `tests/ir_ssa/` 自动化断言。
