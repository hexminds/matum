---
title: x64 裸机堆钩子契约（malloc/realloc/free 保留符号与 new/delete 接线）
adr_id: ADR-0027
version: 0.2
status: Superseded
owner: funnyddq
last_reviewed: 2026-12-21
source_of_truth: false
---

# ADR-0027 x64 裸机堆钩子契约（`malloc`/`realloc`/`free` 保留符号与 `new`/`delete` 接线）

## 状态

`Superseded`（2026-12-21，静态分配契约部分由 [ADR-0034](./0034-explicit-allocator-trait.md) 替代；2026-12-18 曾为 `Accepted`）

> **替代范围**：ADR-0034 的 `Allocator` trait + 静态单态化分派成为新的分配器顶层契约；本 ADR 冻结的 `malloc`/`realloc`/`free` 未 mangled 保留符号在 win64 宿主目标继续作为兼容实现存在，未被删除或改签名。`new`/`delete` 的最终语义（是否切到 trait/RAII 路径）由第 3 题 RAII 迁移 ADR 决定，本 ADR 不改其现行 lowering。动态擦除不在 ADR-0034 v1 范围，须先复审 ADR-0028。

## 背景

T-19 的「语言原语」清单最后一项是「`freestanding` 下自定义 `malloc`/`free` 堆钩子契约」，此前一直未冻结。现状（实测于 `src/backend/x64_ir.c`）：

- `new T` 已 lowering 为 `call malloc`（`sub rsp,32 / call malloc / add rsp,32`，[x64_ir.c](../../src/backend/x64_ir.c#L1001)），`delete p` 已 lowering 为 `call free`（[x64_ir.c](../../src/backend/x64_ir.c#L1580)）——即「堆调用落到名为 `malloc`/`free` 的符号」这一步**已经存在**。
- win64 宿主后端会发射 `malloc`/`realloc`/`free` 三个 PROC 桩，其内部再 `call GetProcessHeap` / `HeapAlloc` / `HeapReAlloc` / `HeapFree`（[backend_masm.c](../../src/backend/backend_masm.c#L190-L240)），并把这些符号列入 `masm_builtin_externs`（[backend_masm.c](../../src/backend/backend_masm.c#L591)）。
- `x64-freestanding`（`g_freestanding == 1`）下，后端**跳过** `PUBLIC malloc/realloc/free` 的发射（[x64_ir.c](../../src/backend/x64_ir.c#L2060-L2063) 被 `!g_freestanding` 挡住）。于是若 freestanding 程序使用 `new`/`delete`/堆 `String`，会得到**未定义符号 `malloc`/`free`**，而非可读诊断。

因此「自定义分配器」的机制骨架已在，缺的是把**签名、命名、链接规则、未提供分配器时的诊断语义**冻结成契约。ADR-0022 决策第 2 条已预埋方向：「若程序未自定义 `malloc`/`free` 却使用 `new`/`delete`/`String` 等堆分配特性，交由链接阶段报未定义符号或在语义检查阶段给出明确诊断」。

阻塞项：T-20c③ `kmalloc`/`kfree` 内核堆、T-21 线程 TCB 分配、Shell 动态数据结构均依赖本契约。属 L2 变更（触及类型/ABI/IR 契约与双前端），须先有本 ADR。

## 约束

- I-02：IR 不出现汇编方言/寄存器名；`new`/`delete`/`String` 的堆接线以 IR 调用符号表达，寄存器选择在后端。
- I-03：符号解析、类型/签名匹配只在 `irgen` 发生一次，发射阶段不二次推断。
- I-05：C11 前端与 L2 自举前端（`compiler/src/codegen_x64.mtm`）必须同口径，`bootstrap.ps1` 固定点一致。
- I-06：正例 + `compile_error` 负例，负例断言诊断文案片段。
- 遵守 FR-13 既有调用约定：x64 Win64 ABI，前 4 个整型/指针参数走 GP 槽（`rcx`/`rdx`/`r8`/`r9`）。
- FR-28：`8086-rom` 对 `new`/`delete`/`String` 已显式 `compile_error`，本 ADR 不改变该拒绝，不新增 16 位堆钩子。
- 不引入属性式全局分配器注册（`#[global_allocator]`）、不引入 `Allocator` trait 体系、不引入函数指针接线——那是 next-gen 蓝图（`core`/`alloc` 三层 stdlib）的长期项，不属于本契约。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳）保留未 mangled 符号名 `malloc`/`realloc`/`free` + 固定签名，freestanding 下用户以同名顶层函数提供分配器，`new`/`delete`/`String` 直接接线，未提供时报可读诊断 | 与现行 lowering（`call malloc`/`call free`）与宿主桩（`malloc`/`realloc`/`free`）零迁移成本；契约最小、可测试、可审计；直接解锁 `kmalloc`/`kfree` | 把三个名字变成语言保留符号，占用命名空间；多目标并存时需明确 freestanding 与宿主两套发射的切换点 | 采纳 |
| B：属性式 `#[global_allocator]` 注册一个分配器实例 | 可换分配器、贴近 Rust 心智模型 | 需要 allocator trait/实例/全局可变状态，远超 T-19d 范围；与现有「符号接线」实现背道而驰 | 否决，理由：范围失控，先做符号级契约 |
| C：运行期函数指针表接线（内核启动时注册 `kmalloc`/`kfree` 地址） | 分配器可晚绑定 | 需要全局状态 + 启动时序 + 函数指针（ADR-0026 才刚落地）；在裸机早期（PMM 就绪前）无法分配，反而制造引导顺序问题 | 否决，理由：静态符号链接更简单且无启动时序依赖 |
| D：维持现状（freestanding 用堆就未定义符号） | 零工作量 | 未定义符号对内核开发者不可读，无法区分「忘了提供分配器」与「拼错符号名」；不满足 I-06 可测诊断 | 否决，理由：把已知负债固化为验收缺口 |

## 决策

采纳 A：把 `malloc`/`realloc`/`free` 冻结为**未 mangled 的运行时分配器保留符号**，并规定 `new`/`delete`/堆 `String` 的接线与「未提供分配器」的诊断。

可执行边界：

1. **保留符号名**：`malloc`、`realloc`、`free` 为语言运行期分配器 ABI 的保留名，**不参与 `<模块>__<原名>` 名字改编**，与既有运行时符号 `memcpy`/`memmove` 同族（未 mangled、可 PUBLIC）。
2. **签名冻结**（Win64 ABI，与现行 win64 宿主桩逐槽一致）：
   - `malloc(size: u64): pointer(byte)` —— `rcx` = `size`。
   - `realloc(ptr: pointer(byte), new_size: u64): pointer(byte)` —— `rcx` = `ptr`，`rdx` = `new_size`；**`realloc(null, n)` 语义等价于 `malloc(n)`**。
   - `free(ptr: pointer(byte))` —— `rcx` = `ptr`；**`free(null)` 为 no-op**。
3. **接线**：`new T` → `malloc(size_of(T))`（随后构造）；`delete p` → `free(p)`；`String` 扩容 → `realloc(p, new_cap)`。三者均以 IR 调用符号表达，不新增汇编方言。
4. **链接规则（`x64-freestanding`）**：后端**不**发射宿主 `malloc`/`realloc`/`free` 桩，也不引用 `GetProcessHeap`/`HeapAlloc`/`HeapReAlloc`/`HeapFree`；改为发射对未 mangled `malloc`/`realloc`/`free` 的引用，由用户提供。提供方式二选一：
   - Matum 源顶层定义同名函数 `malloc`/`realloc`/`free`——编译器识别其为分配器定义，发射为**未 mangled PUBLIC 符号**；
   - `extern` 声明 + 外部汇编/对象文件提供同名符号。
5. **诊断**：`x64-freestanding` 下使用 `new`/`delete`/堆 `String`，而当前编译单元既未定义也未 `extern` 声明对应的 `malloc`（`new`/堆 `String` 检查 `malloc` 与 `realloc`，`delete` 检查 `free`）时，报 `compile_error`，文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`。链接期未定义符号仅作为兜底。
6. **win64 宿主目标行为不变**：仍发射宿主桩（本 ADR 不修改 [backend_masm.c](../../src/backend/backend_masm.c) 的既有发射）。
7. **8086-rom**：维持 FR-28 既有拒绝（`new`/`delete`/`String` 显式 `compile_error`），不新增 16 位堆钩子。
8. **双前端**：C11 与 L2 自举前端同步实现；固定点复验通过。

## 理由

- 直接对齐现状：`new`/`delete` 已 lowering 到 `call malloc`/`call free`，宿主桩也已叫 `malloc`/`realloc`/`free`，方案 A 是「把已存在的约定显式化」，迁移成本最低，且与 ADR-0007 的 vtable 后端抽象、ADR-0022 的无运行时契约方向一致。
- 满足 I-02：符号接线在 IR 层表达，寄存器/`sub rsp,32` 等细节仍由后端按既有调用约定统一处理，不新增方言文本。
- 满足 I-03：分配器符号是否「已定义/已声明」的解析在语义/`irgen` 阶段完成一次，发射阶段只按符号名输出引用。
- 否决 B/C 的判据是「可证伪 + 范围」：B 需要 allocator 抽象、C 需要启动时序与函数指针，均超出 T-19d 且引入裸机早期不可分配的顺序问题；方案 A 用「静态符号 + 固定签名」即可用 `compile_error` 负例守住 I-06。
- 保留 `realloc(null,n) ≡ malloc(n)` 与 `free(null)` no-op 两个语义，与现行宿主桩行为逐字一致（见 [backend_masm.c](../../src/backend/backend_masm.c#L203-L215)），使内核分配器可用同一套语义直接替换，避免两套堆语义漂移。

## 后果

- **正面**：
  - T-20c③ 内核堆（`kmalloc`/`kfree`）、T-21 TCB、Shell 动态结构获得明确的分配器接线契约，`new`/`delete`/`String` 在裸机下可用。
  - 未提供分配器时报**可读的编译期诊断**（含 `malloc`/`free` 关键词），而非链接期裸的未定义符号。
- **负面**：
  - `malloc`/`realloc`/`free` 三个名字成为语言保留符号，占用用户命名空间；任何在 freestanding 下误用这三个名字定义非分配器函数者会被当作分配器接线。
  - 双前端都要加「分配器符号存在性检查」，语义检查面扩大。
- **中性 / 后续义务**：
  - `06-low-level-design.md` 需登记保留符号表与 `new`/`delete`/`String` 的接线约定；`03-requirements.md` FR-11/FR-28 行补堆钩子用例；`07-traceability.md` 对应更新。
  - 新增测试：`tests/freestanding/`（或 `tests/os_primitives/`）正例（用户定义 `malloc`/`free` 后 `new`/`delete`/`String` 正常）、负例（用堆未提供分配器 → `compile_error` 断言诊断片段）；双前端固定点复验。
  - 实现前更新 `roadmap.md` T-19 状态，并开任务卡。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 仍沿单向流水，无跨层回调 |
| I-02 | 是 | 堆接线以 IR 调用符号表达，不出现方言/寄存器/段名 |
| I-03 | 是 | 分配器符号存在性解析只在 `irgen` 完成一次 |
| I-05 | 是 | 双前端同步实现，固定点复验 |
| I-06 | 是 | 新增正例 + `compile_error` 负例（断言诊断片段） |
| I-10 | 是 | 本 ADR 即为该 L2 变更的授权记录 |
| I-12 | 否 | 符号接线不属平台相关代码，ABI 细节留在后端 |

## 复审触发条件

- 需要属性式/多实例分配器（`#[global_allocator]`、`Allocator` trait 体系）——出现首个需求方即复审本 ADR，届时应走向 next-gen 蓝图的三层 stdlib（ADR-0030）。
- 需要把分配器接线改为运行期晚绑定（函数指针/注册表）。
- 需要非 x64 目标（如 RISC-V、AArch64）的堆钩子，或需要 8086-rom 支持 `new`/`delete`。
- 固定点连续两次失败，且定位到堆钩子语义差异。

## 关联

- 需求：FR-11（`new`/`delete`）、FR-13（函数与调用约定，`malloc`/`realloc`/`free` 签名 ABI）、FR-28（8086-rom 拒绝）、FR-30（x64 裸机与 OS 原语）
- 文档：`06-low-level-design.md`（保留符号表 + 接线约定）、`plan/os-language-plan.md` §3 A1
- ADR：ADR-0022（x64 裸机目标与无运行时契约）、ADR-0007（后端 vtable 抽象）
- 追踪矩阵：FR-11/FR-28 行补堆钩子用例；`roadmap.md` T-19 状态推进（本项收口后 T-19 ① 语言原语清单全部落地）
