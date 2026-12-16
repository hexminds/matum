---
title: ADR-0025 原子操作与内存屏障内建（seq_cst 最小集）
adr_id: ADR-0025
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-17
source_of_truth: false
---

# ADR-0025 原子操作与内存屏障内建（seq_cst 最小集）

## 状态

`Accepted`（2026-12-17 经用户批准，进入 T-19 实施）。

## 背景

- `documents/plan/roadmap.md` T-19 第 ① 项语言原语（需 ADR）：`volatile_read`/`volatile_write`、原子操作与内存屏障内建、函数指针评估、`freestanding` 下自定义 `malloc`/`free` 堆钩子契约。`ADR-0024` 已落地 volatile 读写内建（`TC-0092`），并明确「**不**隐含原子性、**不**隐含内存屏障」。
- 现状（2026-12-17 核查）：
  1. `src/` 与 `compiler/src/` 无任何原子操作或内存屏障内建；`src/ir/` 无相关 IR 指令或标志。
  2. `asm { ... }` 可写 `lock` 前缀（`src/backend/inline_asm.c` 的前缀表含 `lock`/`rep`，助记符不做白名单），tatum 实测支持 `lock xadd`、`lock cmpxchg`、`lock xchg`、`mfence`/`lfence`/`sfence` 的 1/2/4/8 字节形式；但 `asm` 只是语句块，不能出现在表达式里（无法直接写 `x = atomic_fetch_add(...)`），也没有类型/宽度检查与 IR 语义标记，未来优化遍无法识别其内存语义。
  3. 语言无泛型、无 `Atomic(T)` 类型、无内存序枚举参数（`uint` 等语法未设计）；`address`/`dereference`、`volatile_read`/`volatile_write` 展示了「按名特判的调用内建 + 指针元素类型推导宽度」这一既有扩展路径。
- OS 内核与驱动需要的最小同步原语：受保护计数器/标志的原子读、写、取加、交换、比较交换，以及显式的全内存屏障；这些必须在不依赖宿主 CRT/运行时的 `--target=x64-freestanding` 下可用（无隐式函数调用）。

## 约束

- **I-02**：`src/ir/` 保持平台无关——只新增语义指令/标志（`atomic_*`、`fence`、`IRF_ATOMIC`），不出现 `lock`、`xadd`、`mfence`、寄存器名或 ABI 常量。
- **I-03**：类型与宽度（`T` 的大小、符号性）只在 `irgen` 解析一次；后端按 `in->type` 发射，不二次推断。
- **I-05**：C11 前端与 `compiler/` 自举前端同步支持同一语法，`bootstrap.ps1 -Mode l2` 12 模块自举固定点一致（自举收敛，不得缩小模块集）。
- **I-06**：必须配套测试（含 `compile_error` 的固定诊断文案断言），并覆盖 C11 与 L2 双前端。
- **I-10**：本 ADR 即该语言行为与 IR 契约变更的授权记录；转 `Accepted` 前不得改代码。
- 不新增关键字；六个内建名仅作为调用名保留，不改变既有源码中普通函数/变量名的合法性（若既有源码已把这些名字当普通标识符，需改名或走复审）。
- 不引入 `Atomic(T)` 类型、泛型、内存序参数或 `unsafe` 块。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 按名特判的内建调用 `atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`，从 `pointer(T)` 推导宽度；IR 复用 `IR_LOAD_IND`/`IR_STORE_IND` + `IRF_ATOMIC`，RMW 与屏障用新 IR 指令 `IR_ATOMIC_FETCH_ADD`/`IR_ATOMIC_EXCHANGE`/`IR_ATOMIC_CMPXCHG`/`IR_FENCE`；x64 内联发射 `lock`/`xchg`/`mfence` | 双前端改动小；表达式内可用；freestanding 零库依赖；IR 语义显式可 dump；复用 volatile 的指针类型检查与宽度约束先例；不扩类型系统 | 六个保留内建名；无显式内存序（统一 seq_cst，可能偏慢）；RMW 需新增 4 条 IR 指令 | **采纳** |
| B 引入 `Atomic(T)` 类型 + 内存序枚举/参数（`Ordering::SeqCst` 等，见 `design/next-gen-architecture.md`） | 语义完整，接近 C++/Rust | 动类型系统编码、构造/赋值/传参规则、泛型或每种宽度特化、枚举参数求值与双前端类型打印；远超 T-19「补原语」范围 | 否决：当前无泛型与 `const`，风险与工作量不成比例 |
| C 每类操作拆成独立内存序名字（`atomic_load_acquire`/`atomic_store_release` 等）或布尔/整型序参数 | 精确表达 acquire/release/relaxed | 名字爆炸或魔法数字参数；无优化遍时收益低；先定 seq_cst 最小集，后续按需另开 ADR 扩展 | 否决：T-19 只需可用且语义无歧义的同步原语 |
| D 全部用 `asm { ... }` 手写 `lock`/`mfence` | 零语言与 IR 改动 | 不是表达式、无类型/宽度检查、每处手抄；优化遍无法识别原子/屏障语义 | 否决 |
| E 内建降级为对外部 `__atomic_*` helper 的调用（类似 `__write_cp`） | IR 复用 `IR_INTRINSIC`，后端不新增指令 | freestanding/`--no-runtime` 无 helper 可链；调用开销；仍需后端为每个小于 8 字节的宽度实现；违背 T-19 无运行时目标 | 否决 |
| F 六项全部走 `IR_INTRINSIC` 新编号（不新增 IR opcode） | 只改 `IRI_*` 枚举 | `IR_INTRINSIC` 现为运行时 helper 参数走 `in->args` 栈槽的模型；原子操作需直接操作地址/值寄存器并影响优化遍，语义上是内存指令而非运行时调用；`--ir` 只显示 `intrinsic#N` 可读性差 | 否决：选 A 的新 IR 指令更贴合语义与 dump |

## 决策

1. **语法与类型**（六个内建名，无关键字、无声明、无 import；`--no-runtime` 与 `--target=x64-freestanding` 均可用）：
   - 记 `T` 为 1/2/4/8 字节整数标量（`i8/u8/byte/char`、`i16/u16`、`i32/u32`、`i64/u64`、`isize/usize`、`bool`，按既有 `type_is_integer` 判定；与 `ADR-0024` 相同约束）。
   - `atomic_load(p): T`：`p` 须为 `pointer(T)`，返回当前值的原子读。
   - `atomic_store(p, v): void`：`p` 须为 `pointer(T)`，`v` 按既有赋值转换规则转为 `T` 后原子写入。
   - `atomic_fetch_add(p, delta): T`：`p` 须为 `pointer(T)`，`delta` 按既有赋值转换规则转为 `T`；原子地把 `*p` 加上 `delta`（按宽度模运算回绕），返回**加之前**的旧值。
   - `atomic_exchange(p, v): T`：`p` 须为 `pointer(T)`，`v` 转为 `T`；原子地把 `*p` 置为 `v` 并返回旧值。
   - `atomic_compare_exchange(p, expected, desired): bool`：`p` 须为 `pointer(T)`，`expected`/`desired` 转为 `T`；当且仅当 `*p` 与 `expected` 按 `T` 宽度逐位相等时，原子地写入 `desired` 并返回 `true`；否则不写入并返回 `false`（不回写 `expected`）。
   - `memory_barrier(): void`：无参数；全内存屏障（编译器 + 硬件）。
   - 参数个数不对、`p` 非指针、`p` 指向非整数标量或宽度不属于 {1,2,4,8}、`memory_barrier` 带参数 → 编译期诊断（固定文案由任务卡钉住并断言，形如 `atomic_load() requires a pointer`、`atomic_load() requires an integer pointer`、`atomic_load() requires 1 argument`、`memory_barrier() requires 0 arguments`，其余内建同样式）。
2. **内存模型与语义**：
   - 六个内建均为**顺序一致（seq_cst）**语义：每个操作相对于所有线程扮演单一全序中的一点；编译器/优化遍不得删除、复制、合并、拆分、加宽/收窄、缓存到寄存器，也不得把任何内存访问移过这些内建；`memory_barrier()` 是完整的编译器 + 硬件屏障，不得被删除或移动。
   - 原子性只在「对同一位置的全部访问都是原子/带锁操作」的前提下成立；与其他普通（含 `volatile_*`）访问混用属于数据竞争（未定义行为），调用方负责。
   - 前置条件：`p` 非空且自然对齐（`addr % sizeof(T) == 0`）；违反属未定义行为，不做运行期检查（编译期无法静态证明对齐；`#GP`/分割锁由硬件处理）。
   - 不承诺 16 字节原子（`cmpxchg16b`）；不提供 acquire/release/relaxed 变体（统一 seq_cst，后续按需开 ADR）。
3. **IR 表示**（平台无关）：
   - 新增指令标志 `IRF_ATOMIC = 128`（紧随 `IRF_VOLATILE = 64`），标在 `IR_LOAD_IND` / `IR_STORE_IND` 上表示顺序一致原子读写；`--ir` 显示为 `load_ind.atomic` / `store_ind.atomic`；`in->type` 为 `T`（宽度与符号性来自指针元素类型）。
   - 新增 IR 指令：`IR_ATOMIC_FETCH_ADD`（`dst = 旧值(T)`，`a = 指针`，`b = delta(T)`，`type = T`）、`IR_ATOMIC_EXCHANGE`（`dst = 旧值(T)`，`a = 指针`，`b = 新值(T)`，`type = T`）、`IR_ATOMIC_CMPXCHG`（`dst = bool`，`a = 指针`，`b = expected(T)`，`c = desired(T)`，`type = T`）、`IR_FENCE`（无操作数，`type = void`）；`--ir` 分别显示 `atomic_fetch_add` / `atomic_exchange` / `atomic_compare_exchange` / `fence`。
   - `src/ir/` 只出现上述语义名与标志；`lock`、`xchg`、`xadd`、`cmpxchg`、`mfence` 等指令文本只允许出现在 `src/backend/x64_ir.c`（I-02/I-12）。
4. **x64 发射契约**（`src/backend/x64_ir.c`；宽度由 `in->type` 决定，1/2/4 字节结果按 `T` 的符号性做 `movsx`/`movzx`/`movsxd` 扩展，与普通 typed load 一致）：
   - `atomic_load` → 单条 `mov`（`[addr]` 载入，1/2 字节 `movsx/movzx`，4 字节 `mov` 或 `movsxd`，8 字节 `mov`）；x86-TSO 下该 `mov` 即原子 `seq_cst` 读，不得被优化遍省略。
   - `atomic_store` → `lock xchg`（`byte/word/dword/qword ptr [addr], al/ax/eax/rax`；`XCHG mem,reg` 本身隐式锁定，显式 `lock` 前缀统一形式），旧值丢弃。
   - `atomic_fetch_add` → `lock xadd`（`byte/word/dword/qword ptr [addr], reg`），从同一寄存器读回旧值并按 `T` 扩展后存入 `dst`。
   - `atomic_exchange` → `lock xchg`（同上），从寄存器读回旧值并按 `T` 扩展后存入 `dst`。
   - `atomic_compare_exchange` → `lock cmpxchg`（`byte/word/dword/qword ptr [addr], desired_reg`，期望值在 `al/ax/eax/rax` 累加器），随后用 `sete` + `movzx` 把零标志转换为 `bool`（0/1）。
   - `memory_barrier` → 单条 `mfence`。
   - 上述全部内联发射，**不产生任何函数调用或运行期 helper 引用**；不改变既有 `IR_LOAD_IND`/`IR_STORE_IND`（无标志）与 `IRF_VOLATILE` 的发射路径。
5. **双前端**：`src/ir/irgen.c` 与 `compiler/src/codegen_x64.mtm` 同步按名识别并降级/发射；六个内建的参数个数与指针/宽度校验在两端口径一致，诊断文案一致；`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块自举固定点保持收敛。
6. **目标范围**：x64 路径（宿主 `win64`、`--target=x64-freestanding`，共用 `src/backend/x64_ir.c` 发射）为本轮承诺目标并配套测试；`--target=8086-rom` 不在承诺与测试范围——其 IR 分派走既有 `IR operation %d is not supported on target 8086-rom` 显式失败诊断，本轮不为其实现原子语义。
7. **禁止项**：
   - 不引入 `Atomic(T)` 类型、关键字、内存序枚举/参数或 `unsafe` 块；
   - 不把六个内建做成运行库函数或 `IR_INTRINSIC` helper 调用；
   - 不用 `mov` + `mfence` 替代 `atomic_store` 的 `lock xchg`（统一单指令形态，便于 `-S` 验收与编码审计）；
   - 不把 `IRF_ATOMIC` 与 `IRF_VOLATILE` 混设（两个内建集合互斥）；
   - 不改 `asm { ... }` 既有前缀/指令渲染规则，不改 tatum 侧任何文件。

## 理由

- 选 A：与 `ADR-0024`（volatile）和 `address`/`dereference` 的扩展路径完全同构——名字特判 + 指针元素类型定宽度 + IR 语义标记；`src/backend/x64_ir.c` 内联发射即可满足 freestanding 无运行时约束。tatum 侧实测已支持全部所需指令的 1/2/4/8 字节形式（`lock xadd`/`lock cmpxchg`/`lock xchg`/`mfence`），无需跨仓提单。
- 选 A 而非 B/C：语言当前没有泛型和 `const`（宪章 non-goal），`Atomic(T)` 会牵连类型编码与双前端；内存序参数在尚无优化遍的 M3 阶段是过早复杂度，统一 `seq_cst` 语义无歧义且正确，后续需要时再在 IR 上扩标志/枚举。
- 选 A 而非 D/E/F：`asm` 无法在表达式内返回值；外部 helper 与 freestanding/无运行时目标冲突；`IR_INTRINSIC` 是运行时调用通道，与「内联、无调用、可被优化遍识别」的语义不符。
- 选 `lock xchg` 做 `atomic_store`：单条指令实现 x86-64 的 seq_cst 存储（避免 `mov` + `mfence` 两条指令的中间窗口，也让 `-S` 断言只需匹配 `lock xchg`）。

## 后果

- **正面**：内核/驱动可在表达式内写原子计数、自旋锁（CAS）、标志发布，并有显式 `memory_barrier()`；freestanding 不引入任何库调用；`--ir` 可审计原子与屏障语义，为 M4 优化遍预留不可动标记；后续 SMP/中断共享逐步有原语可用。
- **负面**：六个名字成为保留调用名（用户不能定义同名普通函数/全局）；统一 seq_cst 在 x86 上意味着每次 `atomic_store` 都有锁总线/缓存行开销，热路径可能偏慢（后续可加 relaxed/acquire/release 变体）；`atomic_load` 在 x64 上只是普通 `mov`，硬件原子性依赖自然对齐与缓存架构，错误使用（未对齐、与非原子访问混用）不会在编译期报错。
- **中性 / 后续义务**：实现时同步 `06-low-level-design.md` §2（IR 契约/标志/内建表）、`03-requirements.md` FR-30、`07-traceability.md`、`plan/roadmap.md`（T-19 进度）与 `status.md`；新增 `tests/os_primitives/` 用例（语义、宽度、`--ir` 标记、`-S` 指令审计、6+ 条 `compile_error`、双前端与 freestanding）；8086-rom 明确不支持且不在本轮范围。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 管线单向 | 否 | 仅 irgen 与 x64 后端内部新增分支，无反向依赖 |
| I-02 IR 平台无关 | 否 | 新增 `IR_ATOMIC_*`/`IR_FENCE`/`IRF_ATOMIC` 均为语义名；指令文本只在 `x64_ir.c` |
| I-03 语义只解析一次 | 否 | 指针元素类型与宽度在 irgen/自举前端解析一次，后端按 `in->type` 发射 |
| I-04 外部汇编链接 | 否 | 不自行产目标文件，仍经 tatum/链接器 |
| I-05 自举确定性 | 是 | 双前端同步实现，须验证 `bootstrap.ps1 -Mode l2` 12 模块固定点收敛 |
| I-06 测试覆盖 | 是 | 新增语义/宽度/IR/汇编/`compile_error` 用例并断言诊断文案 |
| I-07 文档与实现一致 | 是 | 未落地前仅以 `Proposed` 存在；落地后同步受控文档，8086 明确标注不支持 |
| I-08 文档升版 | 是 | 受控文档改动随提交 +0.1 |
| I-09 生成物非事实源 | 否 | 仅重生成 `documents/site/`，不手改 |
| I-10 契约需 ADR | 是 | 本 ADR 即该变更授权记录 |
| I-11 需求可追踪 | 是 | 实现后更新 FR-30 与追踪矩阵行 |
| I-12 平台相关代码边界 | 是 | 指令发射只在 `src/backend/x64_ir.c` |

## 复审触发条件

- M4 引入 IR 优化遍或寄存器分配：必须按本 ADR 的 seq_cst 契约实现不可删/不可重排/不可缓存规则并复核 `atomic_*` 与 `fence`。
- 需要 acquire/release/relaxed 等弱内存序，或需要 16 字节原子（`cmpxchg16b`）：另开 ADR 扩展 IR 标志/操作数，不在本 ADR 内模糊扩展。
- 新增非 x86-64 目标（ARM64 等）并需要原子/屏障语义：重审各目标映射；8086-rom 启用原子需求时单独开 ADR。
- 需要原子读写非整数宽度（指针、浮点）、未对齐/打包结构体字段原子访问，或需要 `Atomic(T)` 类型与泛型：重新评估类型系统方案（备选 B）。
- 既有源码把六个内建名用作普通函数/变量名（保留名冲突信号）。
- 需要 `atomic_compare_exchange` 回写 `expected` 的 C11 风格签名或弱比较交换：复审签名。

## 关联

- 需求：FR-30（x64 裸机目标与 OS 原语）
- ADR：ADR-0024（volatile 读写内建，不隐含原子性/屏障）、ADR-0023（OS 中断/MMIO 原语契约）、ADR-0022（x64-freestanding）、ADR-0013（内联汇编 tatum 子集）
- 文档：`documents/06-low-level-design.md` §2（IR 契约）、§7；`documents/03-requirements.md`；`documents/07-traceability.md`
- 追踪矩阵：`documents/07-traceability.md` FR-30 行（实现后更新）
- 任务卡：T-19 切片（待建，编号接续 `TC-0092` 后的下一张卡）
