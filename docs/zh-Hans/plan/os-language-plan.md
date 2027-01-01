---
title: Matum 语言/编译器层 OS/Shell 支撑能力开发计划
doc_id: OS_LANG_PLAN
version: 0.12
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum 语言/编译器层 OS/Shell 支撑能力开发计划

本文件是 [plan/os-kernel-plan.md](./os-kernel-plan.md) 的姊妹篇。前者覆盖 M6 内核与 Shell 的**应用层**切片；本文件覆盖为支撑这些切片所必需的**语言/编译器层**能力缺口与推进顺序。阶段与门禁唯一权威出处为 [plan/roadmap.md](./roadmap.md)；架构选型蓝图见 [design/next-gen-architecture.md](../../design/next-gen-architecture.md)（Draft，未替代当前实现）。

> 定位：`source_of_truth: false`，属派生计划，不新增事实源、不改变任何不变量。

## 1. 范围与边界

- **在范围内**：语言语法/类型系统、内建原语、ABI 契约、IR/后端、标准库分层——即「改 Matum 语言与编译器本身」的工作。
- **不在范围内**：内核/Shell 的**应用层**逻辑（`kernel.mtm`、`isr.asm`、Shell 命令），见 [plan/os-kernel-plan.md](./os-kernel-plan.md)。

## 2. 基线（语言层已就绪能力）

| 能力 | 载体 | 状态 |
| --- | --- | --- |
| `#[naked]` / `#[interrupt]` | TC-0060 | ✅ |
| 内联汇编（tatum 受限子集） | ADR-0013 | ✅ |
| `--target=x64-freestanding` + `--no-runtime` + `--entry` | ADR-0022 | ✅ |
| `volatile_read` / `volatile_write` | ADR-0024 | ✅ |
| 原子/内存屏障（seq_cst 最小集） | ADR-0025 | ✅ |
| 受限函数指针 `function(...): R` + 间接调用 | ADR-0026 / TC-0097 | ✅ |

## 3. 未完成缺口（分层）

### A 层：阻塞下一内核里程碑

**A1 堆钩子契约（T-19d）**——`x64-freestanding` 下 `new`/`delete` 与用户自定义 `malloc`/`realloc`/`free` 的签名、链接规则，以及「未提供分配器」时的可读诊断语义。ADR-0022 已预埋方向，缺把签名、命名、诊断冻结成契约。**已落地（TC-0098，ADR-0027）**；分配器方向后续由 ADR-0034 显式分配器契约接续（TC-0116/0122/0125 落地）。
- 原阻塞：T-20c② `kmalloc`/`kfree` 内核堆、T-21 线程调度 TCB 分配、Shell 动态数据结构（内核应用层转 atalanta，见 roadmap）。

### B 层：OS/Shell 演进必需

| # | 缺口 | OS/Shell 为何需要 | 对应里程碑 |
| --- | --- | --- | --- |
| B1 | 错误模型：`Result(T,E)` + `?` + `panic`/`#[panic_handler]` | 内核 panic 当前硬编码 `cpu_halt_loop`；VFS/FS/块设备/Shell 需可传播、可恢复的错误。**`Result(T,E)`/`match`/`?` 已落地（ADR-0036～0039，TC-0126～0128 + TC-0131 标准库迁移）；`panic`/`#[panic_handler]` 仍未实现，属后续切片** | T-21 系统调用、T-22 FS |
| B2 | ABI 边界：`extern "C"/"efiapi"/"sysv64"/"win64"` + `#[export_name]` + `#[section]` | 当前仅宿主 Win64 调用约定（及 8086-rom 16 位约定）与 `<模块>__<原名>` mangling；内核以独立 `isr.asm` 承载中断桩；UEFI 需 `efiapi` | T-22 UEFI、链接脚本互操作 |
| B3 | `mmio_read`/`mmio_write` + `Atomic(T)` + `Ordering` | 当前 `volatile_*` + 按名原子内建（仅 seq_cst）；APIC/IOAPIC/PCI 配置空间需更细内存序与 MMIO 专用语义 | T-21 APIC、T-22 PCI |
| B4 | `slice(T)`/`mut_slice(T)` 长度视图 + 可空 `?pointer` | 当前仅 `String`({ptr,len}) 与裸 `pointer`；命令解析、磁盘缓冲、FS buffer 需携带长度的视图 | T-22 FS |
| B5 | `comptime function` 编译期求值 | GDT/IDT 描述符、页表、CRC 表编译期构建；当前仅 `static_assert`/`size_of`/`align_of`/`offset_of` | T-20/T-21 描述符表 |
| B6 | `#[cfg(target_arch/target_env/test)]` | 替代手写目标判断，多目标（x64/8086/UEFI）正交组合 | 全里程碑 |
| B7 | 单态化泛型（L3 解禁） | 内核容器（Vec/List/HashMap）零成本抽象。**已落地（ADR-0028，TC-0099 + TC-0101 直接覆盖）** | T-20c②、T-22 |

### C 层：编译器架构级（next-gen 蓝图，均 L3）

| # | 缺口 | 说明 |
| --- | --- | --- |
| C1 | Block-Argument SSA IR + 寄存器分配 + 优化遍（内联/DCE/常量折叠/`.mtmi` 跨模块内联） | 当前 mutable-slot TAC、无优化、无寄存器分配（栈槽）；ADR-0029 已 Accepted（2026-12-19，块参数 SSA + `irgen` 直接生成 + lower 到基本块/jump），`--ssa` 块参数 SSA IR 观察器六切片已落地（TC-0102 数据结构 + 观察器、TC-0103 `irgen` 直出、TC-0104 标量完备化、TC-0105 控制流与指针标量流、TC-0109 聚合类型、TC-0110 String/new-delete/原子）；寄存器分配、lower 到基本块/jump 与优化遍待开卡 |
| C2 | 标准库三层 `core`/`alloc`/`std` | `alloc` 层显式 Allocator 容器。**三层命名/L1 拆层/freestanding 分层门禁已落地（ADR-0030，TC-0132/0133/0134）**；`alloc` 容器与 Runtime 分离的剩余面待后续切片 |
| C3 | UEFI 目标 `x86_64-unknown-uefi` | 当前仅 x64-freestanding / win64 / 8086-rom；ADR-0031 已 Accepted（2026-12-19，`--target=uefi` 产 PE32+ `.efi`，入口 `EfiMain(handle, system_table)`，Microsoft x64 调用约定），实现待开卡 |
| C4 | `unsafe` 边界 + 局部逃逸分析 | 显式区隔指针解引用/整数转指针/FFI/asm；防返回局部栈引用；ADR-0032 已 Accepted（2026-12-19，显式 `unsafe` 块/函数标记，不引入 borrow checker），TC-0106 显式 `unsafe` 边界（块/函数标记 + 六类操作上下文检查，双前端同步）已落地；局部逃逸分析已由 TC-0181 落地（双前端纯 AST 保守 may-escape，拒绝返回指向局部栈变量的 `ref(T)`/`mut ref(T)`，不引入 borrow checker） |
| C5 | 引用类型 `ref(T)`/`mut ref(T)`、只读原始指针 `pointer(immut T)` 与通用 `const` 限定符 | 四类别名（`ref`/`mut ref`/`pointer(T)`/`pointer(immut T)`）+ 写透禁止（纯类型检查）+ `const`/`immut` 正交 + cast 宽化/窄化 + `borrow`/`borrow_mut` 创建语法 + 引用解引用安全边界 + 重绑定语义；ADR-0033 已 Accepted（2026-12-21），TC-0107 第一切片 + TC-0108 第二切片（决策 8/9/10）已交付 |

## 4. 分阶段计划与依赖

| 阶段 | 内容 | 治理 | 解锁 |
| --- | --- | --- | --- |
| P1 | A1 堆钩子契约（ADR + 任务卡） | L2 | T-20c②、T-21 TCB |
| P2 | B1 / B2 / B3（各独立 ADR，可并行） | L2/L3 | T-21、T-22、UEFI |
| P3 | B4 / B5 / B6（L2）+ B7 泛型解禁（L3） | L2 + L3 | T-22 FS、描述符表 |
| P4 | 内核应用层里程碑（依赖 P1~P3，见 os-kernel-plan.md） | L2 切片 | T-20c②③ / T-21 / T-22 |
| P5 | C1~C5（触及 I-02/I-03，另立长期专项） | L3 | — |

依赖链：`P1 → T-20c② / T-21 TCB`；`B1 → T-22 FS / 系统调用`；`B2 → UEFI / Ring3 ABI`；`B3 → T-21 APIC / T-22 PCI`；`B4 → T-22 FS`；`B7 → T-20c② / T-21 TCB / T-22`；`P5` 与 P1~P4 解耦。

## 5. 治理与验收

- 每项语言/ABI/IR 契约变更须守 `I-05`（双前端同步 + 固定点）与 `I-10`（ADR 先行）。
- L3 项（B7、C1~C5）须用户逐项显式批准后才进入 ADR 流程。
- 每片落地走：任务卡 → 基线 → TDD（先红）→ 双前端实现 → 固定点复验 → `python tools/verify.py` 全绿。
- 验收判定标准写在各 ADR 与任务卡；本文件不写运行数字（以 [development-status.md](../../development-status.md) 为准）。

## 6. 决策记录（2026-12-18 用户裁定）

1. **P1（A1）立即启动** —— 已批准：ADR-0027（x64 裸机堆钩子契约）`Accepted`，任务卡 TC-0098 已创建（T-19d 待实现）。
2. **B7 泛型解禁立项** —— 已批准并收口：ADR-0028 `Accepted`（落地 `type` 关键字、方括号类型实参、`__T<hash>` mangling），T-19 泛型切片待开卡（TC-0099）。
3. **C1~C4 进入 next-gen 长期专项 ADR 流程** —— 已批准并收口：ADR-0029（C1 SSA IR）、ADR-0030（C2 三层 stdlib）、ADR-0031（C3 UEFI）、ADR-0032（C4 unsafe 边界）均 `Accepted`（2026-12-19），实现各自待开任务卡。
4. **C5 引用类型立项** —— 已批准并收口：ADR-0033 `Accepted`（2026-12-21，`ref(T)`/`mut ref(T)`/`pointer(immut T)`/`const` 四类别名 + 写透禁止 + cast 纪律 + `borrow`/`borrow_mut` 创建语法 + 解引用安全边界 + 重绑定），TC-0107 第一切片 + TC-0108 第二切片（决策 8/9/10）已交付。
