---
title: ADR-0024 volatile 读写内建（volatile_read / volatile_write）
adr_id: ADR-0024
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-17
source_of_truth: false
---

# ADR-0024 volatile 读写内建（`volatile_read` / `volatile_write`）

## 状态

`Accepted`（2026-12-17 经用户批准，进入 T-19 实施）。

## 背景

- `ADR-0023` §决策 2 已约定：显存与 MMIO 内存读写目前通过指针解引用完成；**后续若引入 IR 优化遍（M4），必须同步引入 `volatile_read` / `volatile_write` 内建函数以禁止消除或合并**。
- `documents/plan/roadmap.md` T-19 第 ① 项语言原语（需 ADR）：`volatile_read`/`volatile_write`、原子操作与内存屏障内建、函数指针评估、`freestanding` 下自定义 `malloc`/`free` 堆钩子契约。
- 现状（2026-12-17 核查）：`src/` 与 `compiler/src/` 均无 `volatile` 关键字、类型限定符或内建。内核通过普通 `dereference(p) = ...` 访问 VGA `0xB8000`，端口经 `inb`/`outb` + `asm { ... }` 访问。M4 优化遍尚不存在，普通解引用目前等价于一次 load/store，但**缺少可被未来优化遍识别的显式标记**——一旦引入 DCE/CSE/重排，MMIO 访问可能被静默消除或合并。
- 语言已有两类先例可直接沿用：
  1. `address()` / `dereference()` 是 parser 级特例（`TOK_ADDRESS` / `TOK_DEREFERENCE`），类型随指针元素类型推导，不依赖库声明，`--target=x64-freestanding` 下可用；
  2. `IR_INTRINSIC` + `is_intrinsic(name)` 名称特判（`__write_cp` 等 9 个），调用处无需用户声明（`resolve_function_call` 遇 `is_intrinsic` 返回 NULL 不报未声明）。
- 自举前端 `compiler/` 目前没有 intrinsic 机制（`__write_cp` 等均未实现），但内核由 `l2_stage3.exe` 双前端编译验收（`TC-0090`）；新内建必须双前端同步（I-05）且不动自举固定点。

## 约束

- **I-02**：`src/ir/` 保持平台无关——只记录「volatile 访问」这一语言语义，不出现寄存器/指令名。
- **I-03**：类型解析只在 `irgen` 做一次；宽度由指针元素类型确定，后端不得二次推断。
- **I-05**：C11 前端与 `compiler/` 自举前端同步支持同一语法；`bootstrap.ps1 -Mode l2` 12 模块固定点不得改变。
- **I-06**：必须配套测试（含 `compile_error` 的诊断文案断言）。
- **I-10**：本 ADR 即该语言行为变更的授权记录。
- 不新增关键字；`volatile_read` / `volatile_write` 仅作为内建调用名被识别，不改变既有源码的合法性。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 内建调用 `volatile_read(p)` / `volatile_write(p, v)`，按名字特判（同 `address`/`dereference` 与 `__*` 内建先例）；IR 复用 `IR_LOAD_IND`/`IR_STORE_IND` 并加 `IRF_VOLATILE` 标志 | 双前端改动小；不扩类型系统；宽度由指针元素类型推导；复用既有 x64 单条 `mov` 发射；freestanding 零库依赖 | 借用函数调用语法（内建非一等值、不可取地址），需文档写明 | **采纳** |
| B 类型限定符 `volatile`（如 `pointer(volatile u16)`） | C 语言习惯；可覆盖结构体字段 | 动类型系统编码、类型解析、赋值/传参兼容规则与双前端类型表示；还需定义限定符合并规则（`pointer(volatile T)` vs `volatile pointer(T)`） | 否决：超出 T-19 只做 MMIO 读写的范围，风险与工作量不成比例 |
| C 仅用手写 `asm { ... }` 访问 MMIO | 零语言改动 | 每处手写指令、无类型检查与宽度推导；优化遍也无法识别其内存语义 | 否决 |
| D 新增专用 IR 指令 `IR_VLOAD` / `IR_VSTORE` | 语义显式 | 需扩 IR dump、两套后端与 8086 路径；与现有 typed load/store 重复 | 否决（采纳 A 的 `IRF_VOLATILE` 标志） |

## 决策

1. **语法与类型**（内建名，无关键字、无需声明或 import；`--no-runtime` 与 freestanding 均可用）：
   - `volatile_read(p)`：`p` 须为 `pointer(T)`，返回 `T`；`T` 限定为 1/2/4/8 字节整数标量（`i8/u8/byte/char`、`i16/u16`、`i32/u32`、`i64/u64`、`isize/usize`）。
   - `volatile_write(p, v)`：`p` 须为 `pointer(T)`，`v` 按现有赋值转换规则可赋给 `T`；返回 `void`，作语句使用 `volatile_write(p, v);`。
   - 实参个数不对、`p` 非指针、`T` 为 `f32/f64`、`String`、结构体或数组 → 编译期诊断（固定文案由任务卡钉住并断言）。
2. **语义**（优化器契约）：
   - 恰好一次按 `sizeof(T)` 宽度的内存读/写；任何优化遍不得删除、复制、合并、拆分、加宽、收窄该访问，也不得让两次 volatile 访问相对重排。
   - **不**隐含原子性（无 `lock` 前缀、无读改写原子性），**不**隐含内存屏障（x64 TSO 下单一 load/store 已保序；其它架构另行复审）。
   - x64 发射与普通 typed load/store 相同的单条指令（宽度由 `T` 定），不引入函数调用/helper。
3. **IR 表示**：复用 `IR_LOAD_IND` / `IR_STORE_IND`，在 `IrInstr.flags` 新增 `IRF_VOLATILE = 64`。IR 层只承载语义标志（平台无关），后端保持现有发射路径；`--ir` dump 显示该标志。
4. **双前端**：`src/ir/irgen.c` 与 `compiler/src/codegen_x64.mtm` 同步按名字识别并降级为带标志的 load/store；两端语义一致，`bootstrap.ps1 -Mode l2` 固定点 12 模块不变。
5. **目标范围**：x64（宿主 `win64` 与 `--target=x64-freestanding`）为本轮承诺目标并配套测试；`--target=8086-rom` 走同一 IR 路径自然得到单条 load/store（后端忽略 `IRF_VOLATILE` 即可），不在本轮承诺与测试范围，若需差异行为另开 ADR。
6. **禁止项**：不引入 `volatile` 关键字；不让 `volatile_*` 走「未声明函数」报错路径；不改 `IR_LOAD_IND` / `IR_STORE_IND` 既有发射序列。

## 理由

- 选 A 的直接依据：`address`/`dereference` 证明了「不依赖库声明的 parser/irgen 特例」在 freestanding 与自举前端都可行；`IRF_VOLATILE` 复用既有 typed load/store 发射（`x64_ir.c` 的 `IR_LOAD_IND` / `IR_STORE_IND` 分支与 `emit_load_indirect`），新增代码与回归面最小。
- 选 A 而非 B 的核心理由：T-19 的目标是 MMIO 读写被优化遍保留；限定符方案牵连类型编码、赋值兼容与双前端类型打印，收益（结构体字段 volatile 等）当前无需求。
- 选 A 而非 C/D：手写 `asm` 无法被优化遍识别内存语义；专用 IR 指令与既有 load/store 语义重复且要改两套后端。

## 后果

- **正面**：内核与驱动可用带类型检查、宽度推导的表达式写 MMIO；未来 M4 优化遍有明确的不可动标记；freestanding 用户无需 import 任何库。
- **负面**：`volatile_read`/`volatile_write` 成为保留的调用名（用户不能定义同名普通函数）；`IRF_VOLATILE` 需在两套后端与 IR dump 中被认知（忽略即可但不该被误改）。
- **中性 / 后续义务**：同步 `06-low-level-design.md`（IR 契约 + 内建表）、`03-requirements.md`（FR-30 或新 FR 的验收口径）、`07-traceability.md`、`documents/plan/roadmap.md`（T-19 进度）与 `status.md`；新增测试套件/用例与 L2 自举前端对齐验证。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 管线单向 | 否 | lexer→parser→module→irgen→backend→platform 未变 |
| I-02 IR 平台无关 | 否 | 仅新增语义标志 `IRF_VOLATILE`，无平台字样 |
| I-03 语义只解析一次 | 否 | 宽度/类型由 irgen 解析一次，后端沿用现有发射 |
| I-04 外部汇编链接 | 否 | 不产目标文件、不改工具链 |
| I-05 自举确定性 | 是 | 双前端同步实现，须验证 12 模块固定点不变 |
| I-06 测试覆盖 | 是 | 新增用例（含 compile_error 文案断言） |
| I-08 文档升版 | 是 | 受控文档改动随提交 +0.1 |
| I-10 契约需 ADR | 是 | 本 ADR 即该变更的授权记录 |
| I-11 需求可追踪 | 是 | 实现后更新 FR 与追踪矩阵行 |

## 复审触发条件

- M4 引入 IR 优化遍（DCE / CSE / 重排）：本 ADR 的 volatile 语义成为优化遍判定依据，须复核实现与用例。
- 需要 `volatile` 结构体字段或宽于 8 字节的访问：扩类型集合或重开限定符方案。
- 新增第二目标架构（ARM64 等）需要屏障语义：重新评估「不隐含屏障」。
- 既有源码把 `volatile_read` / `volatile_write` 用作普通标识符（命名冲突信号）。

## 关联

- 需求：FR-30（x64 裸机目标与 OS 原语）
- ADR：ADR-0023（MMIO/端口原语契约 §决策 2）、ADR-0022（x64-freestanding）
- 文档：`documents/06-low-level-design.md` §2（IR 契约）、§7
- 追踪矩阵：`documents/07-traceability.md` FR-30 行（实现后更新）
- 任务卡：T-19 切片（待建，编号接续 `TC-0092`）
