---
title: 内存模型 M4c：五档原子内存序与切片边界检查 / get_unchecked
adr_id: ADR-0063
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# ADR-0063 内存模型 M4c：五档原子内存序与切片边界检查 / `get_unchecked`

## 状态

`Accepted`（2026-12-30 用户批准，L3；0.2 修订：拍板 **必填显式 + 编译器静态识别伪命名空间 `Ordering::*`**、**Q2 = 编译期常量越界报错**、**Q3 = 拆分为 `M4c-1` / `M4c-2`**）

本 ADR 对应 [docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.3、§4 规划的 **M4 第三个子切片（M4c）**，承接 M4a（[ADR-0061](./0061-maybe-uninit-and-init-tightening.md) / `TC-0268`）与 M4b（[ADR-0062](./0062-nonblocking-allocator-arena-and-new-delete.md) / `TC-0269`～`TC-0272`）。

**范围边界**：本 ADR **覆盖** ① 在 [ADR-0025](./0025-atomic-operations-and-memory-barrier-builtins.md) 现有 `seq_cst` 原子与屏障内建基础上扩展标准五档内存序（`Relaxed` / `Acquire` / `Release` / `AcqRel` / `SeqCst`），以及 ② 安全区切片/定长数组下标访问默认边界检查（越界触发 `panic`）与 `unsafe` 逃生舱 `get_unchecked`；**不含** SSA `noalias` 标记与循环边界检查消除优化遍（归 M4d，待另开 ADR 衔接 [ADR-0029](./0029-block-argument-ssa-ir.md)）、**不含** 16 字节原子（`cmpxchg16b`）或 `Atomic(T)` 泛型封装容器。

## 背景

以下均为已核实事实，不含结论：

1. **原子与屏障现状（[ADR-0025](./0025-atomic-operations-and-memory-barrier-builtins.md)）**：
   - `src/ir/ir.h` 已定义 `IRF_ATOMIC = 128`（用于 `IR_LOAD_IND`/`IR_STORE_IND`）以及 `IR_ATOMIC_FETCH_ADD`、`IR_ATOMIC_EXCHANGE`、`IR_ATOMIC_CMPXCHG`、`IR_FENCE` 四条平台无关指令，但**无内存序字段或标志**，语义固定为 `seq_cst`。
   - `src/backend/x64_ir.c` 当前对 `IR_STORE_IND`（`IRF_ATOMIC`）统一发射 `lock xchg`（L2216–2220），对 `IR_ATOMIC_FETCH_ADD` / `IR_ATOMIC_EXCHANGE` / `IR_ATOMIC_CMPXCHG` 分别发射 `lock xadd` / `lock xchg` / `lock cmpxchg`，对 `IR_FENCE` 统一发射 `mfence`（L2713–2743）。
   - 六个原子/屏障内建（`atomic_load` / `atomic_store` / `atomic_fetch_add` / `atomic_exchange` / `atomic_compare_exchange` / `memory_barrier`）均已在 [ADR-0032](./0032-unsafe-boundary.md) 下纳入 `unsafe` 约束（`src/ir/irgen.c` L666–671）。
   - x86-64 TSO 内存模型下，自然对齐的普通 `mov` store/load 本身满足 `Release`/`Acquire`/`Relaxed` 硬件顺序，无需 `lock xchg` 或 `mfence`；内核（Atalanta）热路径自旋锁解锁、引用计数递减、无锁环形缓冲发布指针在现有 `seq_cst` 下会承受不必要的 `lock xchg` 与 `mfence` 开销。
2. **切片与数组边界检查现状**：
   - `src/ir/irgen.c` 与 `compiler/src/codegen_x64.mtm` 当前对 `AST_INDEX`（定长数组下标访问）均**不生成**运行期边界检查。
   - `src/lib/memory.mtm` 定义了 `struct Slice { data: pointer(byte); length: usize; }`、`struct Str { ptr: pointer(byte); length: usize; }` 及 `RawSlice` / `RawStr`（L75–96），当前无安全下标边界检查契约，也无 `get_unchecked` 逃生舱。
   - [ADR-0051](./0051-panic-and-panic-handler.md) 已落地 `panic(msg: String): void` 内建（`src/ir/irgen.c` `lower_panic` L3712），在 hosted 与 freestanding（`#[panic_handler]`）目标下均有确定终止语义。

## 约束

- **I-01**：前端只做内存序合法性、参数数量、`unsafe` 边界与索引类型检查；IR 携带平台无关的内存序枚举与边界检查语义，后端按目标发射，不反向依赖。
- **I-02**：`src/ir/` 禁止出现 `lock`、`xchg`、`mfence`、`lfence`、`sfence`、寄存器名或 ABI 常量；内存序只用平台无关枚举（如 `IR_ORD_RELAXED`～`IR_ORD_SEQ_CST`）。
- **I-03**：内存序校验、非对称/非法组合拦截与 `get_unchecked` 的 `unsafe` 校验只在前端（C11 `src/ir/irgen.c` 与 L2 `compiler/src/sema_mem.mtm`/`codegen_x64.mtm`）完成一次。
- **I-05**：C11 与 L2 双前端同步支持同一语法、同一 IR/语义契约与逐字一致的诊断文案，并保持 L2 13 模块固定点 SHA256 一致。
- **I-06**：覆盖正常路径、边界条件（0 长度切片、`idx == len` 越界、合法 `idx == len - 1`）、非法内存序 `compile_error`（固定诊断文案）与 `--ir` / `-S` 审计，双前端全绿。
- **I-10**：涉及语言内建签名扩展、IR 契约与默认运行期行为变更（L3），本 ADR 批准为 `Accepted` 前不得修改实现代码。
- **确定性（P-01）**：同样的输入产出逐字节相同的 IR 与汇编；边界检查报错不依赖路径或运行期哈希。
- **零隐式依赖（P-02）**：原子原语与边界检查不引入外部 helper 库符号；freestanding 仍可直接复用 `panic` / `#[panic_handler]`。

## 备选方案

### 方案 A：原子内存序表达方式

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **O-A（采纳，0.2 修订）**：六个原子/屏障内建改为**必填显式** `Ordering::*` 伪命名空间参数（编译器静态识别，不定义运行期 `enum Ordering`，也不保留省略尾参的变参特例） | 调用点内存序与硬件开销 100% 显式，契合 Matum「带着镣铐跳舞」哲学；无隐式 `lock xchg` 惊喜；不给内建开变参/默认参数特权；零 `core` 依赖、零运行期分发；未来可无缝升级为 `enum Ordering` | 需一次性迁移存量测试文件中约 40 余行原子调用点（`src/lib/` 与 `compiler/src/` 实际调用点均为 0） | **采纳**（用户 2026-12-30 拍板） |
| **O-A0（撤回）**：可选尾参默认 `SeqCst` | 兼容 ADR-0025 既有写法 | 在调用点隐藏昂贵的 `lock xchg` 开销，且为 6 个内建引入语言层不一致的变参特例 | 否决（用户 2026-12-30 讨论后决定不背历史包袱） |
| **O-B**：拆成独立函数名族（`atomic_load_relaxed` / `atomic_load_acquire` / ... / `atomic_compare_exchange_acq_rel_acquire`） | 完全不改现有函数参数个数 | 组合数量爆炸（仅 CAS 双序组合就有十余种），双前端派发与测试维护成本高 | 否决 |
| **O-C**：引入真实 `core::Ordering` 运行期枚举类型 | 可存变量、`match` 分发、写通用转发函数 | 需要 `core` 预置/导入；若无 LLVM 级常量折叠优化，易在热路径产生隐藏的 `match` 跳表或“看似类型却不能传变量”的割裂 | 否决：违背零魔法与诚实心智模型 |

### 方案 B：切片与数组边界检查范围与触发方式

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **B-A（推荐）**：安全区对**定长数组 `a[i]`** 与**内置切片/视图 `s[i]`（含 `Slice`/`Str` 索引辅助函数）** 默认生成 `if (usize(i) >= len) panic("index out of bounds")`；提供 `unsafe { get_unchecked(target, i) }`（或 `s.get_unchecked(i)`）作为零检查逃生舱；在 `unsafe` 内常规 `a[i]` 仍默认检查，仅显式调用 `get_unchecked` 才跳过检查 | 默认安全（防越界读/写）；`unsafe` 内仍保留默认防护，避免在 `unsafe` 块里误伤边界，只有显式写出 `get_unchecked` 才放弃检查；编译期常量索引且已知 `< len` 时可在前端直接折叠省去分支 | 非零常量或循环变量在 M4d SSA 值域消除落地前，会有一次无符号比较 + 条件跳转开销（`cmp` + `jae`） | **推荐** |
| **B-B**：`unsafe` 块内自动关闭 `a[i]` / `s[i]` 边界检查 | 无需新增 `get_unchecked` 名字 | 隐式行为危险——`unsafe` 块里往往只是为了调 MMIO 或 `linear_into_raw`，顺手写的普通数组索引会被静默剥离保护，违背「带着镣铐跳舞」 | 否决 |
| **B-C**：仅在 Debug 构建检查，Release 构建默认关闭 | Release 零开销 | 违反系统安全基线——生产/内核 Release 环境反而最易受越界漏洞攻击 | 否决 |

### 方案 C：IR 层边界检查表达

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **IR-A（推荐）**：在 `irgen` 阶段直接展开为平台无关条件分支 `IR_CMP (>= unsigned)` + `IR_JZ` + `panic("index out of bounds")`（或在 `IrOp` 中保留轻量语义标志，待 M4d SSA 优化时再抽 `IR_BOUNDS_CHECK`） | 不新增 IR 后端发射分支，`x64_ir.c` 与 `8086-rom` 零改动即可自动生效，双前端 100% 行为一致 | M4d 做循环边界检查消除时，需要按模式识别或届时引入 `IR_BOUNDS_CHECK` | **推荐（M4c）** |
| **IR-B**：本切片直接新增 `IR_BOUNDS_CHECK` 指令并改写全部后端 | 对 M4d 优化遍最友好 | 需同时修改 `x64_ir.c` / `backend_8086.c` / `ssa.c` 与 L2 代码生成，扩大 M4c 爆炸半径 | 延后至 M4d 按需引入 |

## 决策（提案）

### 决策 1：五档原子内存序契约（兼容 ADR-0025）

1. **五档枚举值（平台无关，写入 `src/ir/ir.h`）**：
   - `IR_ORD_SEQ_CST = 0`（默认值，与既有零初始化 `IrInstr` 完全兼容）
   - `IR_ORD_RELAXED = 1`
   - `IR_ORD_ACQUIRE = 2`
   - `IR_ORD_RELEASE = 3`
   - `IR_ORD_ACQ_REL = 4`
2. **表面语法（必填显式 `Ordering::*`，0.2 修订；不再保留省略尾参）**：
   - `atomic_load(p, order): T`（2 参）— 合法序：`Relaxed`、`Acquire`、`SeqCst`；
   - `atomic_store(p, v, order): void`（3 参）— 合法序：`Relaxed`、`Release`、`SeqCst`；
   - `atomic_fetch_add(p, delta, order): T`（3 参）— 合法序：全部五档；
   - `atomic_exchange(p, v, order): T`（3 参）— 合法序：全部五档；
   - `atomic_compare_exchange(p, expected, desired, success_order, failure_order): bool`（5 参）
     - `failure_order` 合法序：`Relaxed`、`Acquire`、`SeqCst`，且不得强于 `success_order`（即禁 `Release`/`AcqRel`；`success=Relaxed` 时禁 `failure=Acquire/SeqCst`；`success=Acquire/AcqRel` 时禁 `failure=SeqCst`）。
   - `memory_barrier(order): void`（1 参）— 合法序：`Acquire`、`Release`、`AcqRel`、`SeqCst`（禁 `Relaxed`）。
   - 内存序实参**必须是编译期静态路径** `Ordering::Relaxed` / `Ordering::Acquire` / `Ordering::Release` / `Ordering::AcqRel` / `Ordering::SeqCst`（用户 2026-12-30 拍板 Q1 = A，伪命名空间）。首版由双前端按静态路径节点直接识别（零 `core` 依赖、零运行时开销、零新枚举类型负担），后续如引入受限 `comptime` 可零迁移平滑升级。
3. **x64-64 后端发射契约（`src/backend/x64_ir.c`，TSO 模型）**：

| IR 指令 | `Relaxed` | `Acquire` | `Release` | `AcqRel` | `SeqCst`（兼容 ADR-0025） |
| --- | --- | --- | --- | --- | --- |
| `IR_LOAD_IND` + `IRF_ATOMIC` | `mov` | `mov` | *(非法)* | *(非法)* | `mov` |
| `IR_STORE_IND` + `IRF_ATOMIC` | `mov` | *(非法)* | `mov` | *(非法)* | `lock xchg` |
| `IR_ATOMIC_FETCH_ADD` | `lock xadd` | `lock xadd` | `lock xadd` | `lock xadd` | `lock xadd` |
| `IR_ATOMIC_EXCHANGE` | `lock xchg` | `lock xchg` | `lock xchg` | `lock xchg` | `lock xchg` |
| `IR_ATOMIC_CMPXCHG` | `lock cmpxchg` | `lock cmpxchg` | `lock cmpxchg` | `lock cmpxchg` | `lock cmpxchg` |
| `IR_FENCE` | *(非法)* | 仅编译器屏障（0 指令） | 仅编译器屏障（0 指令） | 仅编译器屏障（0 指令） | `mfence` |

> 说明：在 x86-64 TSO 下，所有 `lock` 前缀指令均隐含完整硬件顺序屏障，普通对齐 `mov` 读写天然满足 `Acquire`/`Release`。`IR_FENCE(Acquire/Release/AcqRel)` 作为**编译器屏障**保留在 IR 中（不得被后续优化遍删除或重排内存访问跨过它），在 x64 上发射空操作注释/0 字节指令。未来非 TSO 目标（如 ARM64）须在同一 `IR_ORD_*` 枚举上映射 `ldar`/`stlr`/`dmb`。

4. **`--ir` 转储格式**：
   - `SeqCst` 保持既有输出或显式带后缀（为兼容已有 `--ir` 文本断言，**`SeqCst` 保持既有 `load_ind.atomic` / `store_ind.atomic` / `fence` 输出不变**，仅非 `SeqCst` 时追加 `.relaxed` / `.acquire` / `.release` / `.acq_rel` 后缀）。
   - `IR_ATOMIC_CMPXCHG` 若 `failure_order` 不同于派生默认，追加 `, fail=<ord>`。

### 决策 2：数组与切片默认边界检查 + `get_unchecked` 逃生舱

1. **默认边界检查（所有构建模式均启用）**：
   - **定长数组 `a[i]`**（编译期已知长度 `N`）：
     - 若 `i` 为编译期整数字面量且 `0 <= i < N`，跳过运行期检查（零开销）；
     - 若 `i` 为编译期负整数字面量或 `>= N`，在前端直接报 `compile_error: index out of bounds`（用户 2026-12-30 拍板 Q2）；
     - 其余运行期索引 `i`：先做无符号比较 `cmp (usize)i, N`（负有符号数转为 `usize` 后自动变为超大数，`>= N` 一并捕获），若 `>= N` 则调用 `panic("index out of bounds")`。
   - **切片/视图 `s[i]`**（`Slice` / `Str` 及内置切片）：
     - 通过统一内建或标准库方法 `slice_get(s, i)` / `slice_set(s, i, v)`（或在语言层支持 `Slice[i]` 后同样展开）：
     - 比较 `cmp (usize)i, s.length`，若 `>= s.length` 则调用 `panic("index out of bounds")`。
   - **明确不做边界检查的对象**：裸指针 `pointer(T)` 解引用与指针算术（本身已受 `unsafe` 管辖，ADR-0032）。
2. **`unsafe` 逃生舱 `get_unchecked`**：
   - 提供 `slice_get_unchecked(s, i)` / `slice_set_unchecked(s, i, v)` / `get_unchecked(arr, i)`（或方法形式 `s.get_unchecked(i)`，视双前端现有派发能力在实施卡钉住唯一形式）；
   - **强制要求 `unsafe` 上下文**：在安全区调用直接报 `compile_error`（复用 [ADR-0032](./0032-unsafe-boundary.md) 风格文案）；
   - 跳过运行期比较与 `panic` 分支，直接按元素大小计算偏移并读写内存（与手写 C `p[i]` 指令等价，零额外指令）。
3. **freestanding 与 `8086-rom` 兼容**：
   - hosted 与 freestanding 目标均复用 [ADR-0051](./0051-panic-and-panic-handler.md) 的 `panic` 出口（freestanding 下走用户 `#[panic_handler]`）；
   - `8086-rom` 若未链接 `panic`，边界检查失败走最小 `halt` 或按目标显式诊断（在实施卡中对齐 `backend_8086` 既有约定）。

### 决策 3：双前端诊断文案（逐字一致）

| 触发场景 | 诊断文案 |
| --- | --- |
| 原子操作传入非常量或未知内存序 | `invalid atomic memory ordering` |
| `atomic_load` 传入 `Release`/`AcqRel` | `atomic_load() does not allow Release or AcqRel ordering` |
| `atomic_store` 传入 `Acquire`/`AcqRel` | `atomic_store() does not allow Acquire or AcqRel ordering` |
| `atomic_compare_exchange` 的 `failure_order` 非法 | `atomic_compare_exchange() failure ordering must be Relaxed, Acquire, or SeqCst and not stronger than success ordering` |
| `memory_barrier` 传入 `Relaxed` | `memory_barrier() does not allow Relaxed ordering` |
| 安全区调用 `get_unchecked`（或 `slice_get_unchecked`） | `get_unchecked() requires an unsafe block` |
| 运行期数组/切片越界触发 `panic` | `index out of bounds` |

## 实施切片（Q3 已拍板拆分）

| 切片 | 任务卡 | 内容 |
| --- | --- | --- |
| **M4c-1** | `TC-0274` | 五档原子内存序（必填显式 `Ordering::*` 伪命名空间 + `IR_ORD_*` + x64 TSO 映射 + 双前端诊断与 `--ir`/`-S` 审计） |
| **M4c-2** | `TC-0275` | 数组/切片默认边界检查（编译期常量越界 `compile_error` + 运行期 `panic("index out of bounds")`）与 `unsafe { arr.get_unchecked(...) }` / `Slice`/`Str` 方法逃生舱（已落地，双前端同步） |

## 理由

1. **零破坏兼容**：可选尾参 + 默认 `SeqCst` 保持既有 ADR-0025 全部代码与 `--ir` 测试零改动通过，同时为内核解锁/引用计数热路径释放 TSO 原生性能（`store(Release)` 从 `lock xchg` 降级为普通 `mov`）。
2. **默认安全 + 显式逃生**：所有构建模式默认检查数组/切片越界，杜绝静默内存踩踏；只有显式 `unsafe { get_unchecked(...) }` 才跳过检查。
3. **双前端边界最小**：边界检查在 `irgen` 展开为普通无符号比较与 `panic`，后端零改动；原子内存序仅在 `IrInstr` 上增加两个整数域并在 `x64_ir.c` 中做 TSO 查表分支。
4. **为 M4d 留好接口**：IR 中显式保留 `IR_ORD_*` 与 `IR_FENCE` 语义，后续 Block-Argument SSA（[ADR-0029](./0029-block-argument-ssa-ir.md)）优化遍可精确区分不可重排边界，并在此基础上叠加范围分析消除循环越界检查。

## 后果

- **正面**：
  - 内核自旋锁解锁、引用计数与无锁队列可获得正确的 `Acquire`/`Release`/`Relaxed` 语义与 TSO 零额外 `lock` 指令开销；
  - 数组与切片默认拦截越界读/写，运行期失败走统一 `panic` 出口。
- **负面**：
  - 在 M4d SSA 值域分析落地前，非编译期已知的数组/切片访问增加一次无符号比较与分支指令（极热路径需用 `unsafe { get_unchecked(...) }`）；
  - 双前端 `irgen.c` 与 `codegen_x64.mtm` 需同步更新原子派发与数组索引降级，重验 L2 13 模块固定点。
- **中性 / 后续义务**：
  - 本 ADR 已批准为 `Accepted`，按 `M4c-1`（原子序）→ `M4c-2`（边界检查 + `get_unchecked`）开实施卡（L3），同步更新 `docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`，收口必跑 `python tools/verify.py --bootstrap`。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 仍遵循 lexer → parser → irgen → x64_ir 单向管线 |
| I-02 | 是 | `src/ir/` 仅新增平台无关 `IR_ORD_*` 枚举与整数域，不含 `mov`/`lock`/`mfence` 等方言 |
| I-03 | 是 | 内存序校验与 `get_unchecked` 的 `unsafe` 检查在前端一次性完成 |
| I-04 | 否 | 不影响外部汇编器与链接器 |
| I-05 | 是 | C11 与 L2 双前端同步实现，13 模块固定点 SHA256 一致 |
| I-06 | 是 | 覆盖五档序正/负例、越界 `panic` 与 `get_unchecked` 正/负例 |
| I-07 | 是 | 已批准为 `Accepted`；未落地切片不得写成既有能力 |
| I-08 | 是 | 初始版本 `0.1`，索引同步 `+0.1` |
| I-09 | 否 | 不涉及生成物作为事实源 |
| I-10 | 是 | 本 ADR 即为 M4c（L3）的前置授权记录 |
| I-11 | 是 | 批准并实施时同步 FR 与追踪矩阵 |
| I-12 | 是 | TSO 指令映射仅存在于 `src/backend/x64_ir.c` |

## 复审触发条件

- **新增非 x86-64 目标（如 ARM64）**：须复审 `IR_ORD_*` 在弱内存序架构下的指令映射（`ldar`/`stlr`/`dmb`）。
- **M4d 引入 SSA 优化遍**：须复审是否将边界检查提升为显式 `IR_BOUNDS_CHECK` 指令以配合值域消除，并验证优化遍严格遵守 `IR_ORD_*` 不可重排契约。
- **需要 16 字节原子（`cmpxchg16b`）或 `Atomic(T)` 泛型封装容器**：另开 ADR 评估，不在本 ADR 内模糊扩展。

## 关联

- 规划与路线图：[docs/plan/memory-model-plan.md](../plan/memory-model-plan.md) §2.3、§4、[docs/plan/roadmap.md](../plan/roadmap.md)（T-25）
- 前置 ADR：[ADR-0025](./0025-atomic-operations-and-memory-barrier-builtins.md)（seq_cst 最小集）、[ADR-0032](./0032-unsafe-boundary.md)（`unsafe` 边界）、[ADR-0051](./0051-panic-and-panic-handler.md)（`panic` 与 `#[panic_handler]`）、[ADR-0061](./0061-maybe-uninit-and-init-tightening.md)（M4a）、[ADR-0062](./0062-nonblocking-allocator-arena-and-new-delete.md)（M4b）
- 后续切片：M4d（SSA `noalias` 标记与边界检查消除，衔接 [ADR-0029](./0029-block-argument-ssa-ir.md)，待另开 ADR）
