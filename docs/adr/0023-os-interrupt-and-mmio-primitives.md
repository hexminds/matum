---
title: ADR-0023 x64 裸机中断帧保存与 MMIO / 端口原语契约
adr_id: ADR-0023
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-16
source_of_truth: false
---

# ADR-0023 x64 裸机中断帧保存与 MMIO / 端口原语契约

## 状态

`Accepted`（2026-12-16 经用户批准，进入 T-18a/T-18b 实施）。

## 背景

`x64_ir.c` 已支持 `#[naked]`（跳过序言）与 `#[interrupt]`（将函数尾声的 `ret` 替换为 `iretq`）。但在实际 x64 操作系统内核（IDT 异常处理、8259 PIC IRQ1 PS/2 键盘中断）中：
1. `#[interrupt]` 目前**不会**自动保存和恢复通用寄存器（`rax`–`r15`），若直接在 `#[interrupt]` 函数中执行表达式或调用子函数，会破坏被中断上下文的寄存器状态；
2. 对于硬件自动压入错误码（error code）的异常向量（如 `#DF`、`#GP`、`#PF`），直接 `iretq` 不会弹出栈顶错误码；
3. 内核访问 VGA 显存（`0xB8000`）与设备 MMIO 寄存器时，需要明确的读写原语保证不被后续优化遍消除或重排。

## 约束

- 遵守 **I-02 / I-03**：寄存器保存与栈帧调整属于后端发射（`x64_ir.c` / `codegen_x64.mtm`）或明确定义的汇编跳板职责，不污染 `src/ir/`。
- 遵守 **P-02（语义显式）**：中断处理函数是否保存全寄存器、是否含错误码，必须在语法或约定中显式写明，不允许隐式猜测。
- 与 `ADR-0013`（`asm { ... }` 受限子集）保持兼容。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 明确双层策略：内核关键 ISR 使用 `tatum` / `#[naked]` 通用跳板保存全寄存器并调用 Matum 处理函数；同时为 `#[interrupt]` 补齐易失寄存器自动压栈/出栈（或限定无调用纯叶函数） | 工程可靠、可控性强，支持带/不带错误码全部 256 个 IDT 向量，改动风险低 | 需要配套一个标准 `isr_stub.asm` 跳板模式 | **采纳** |
| B 在 `x64_ir.c` 中引入完整 `InterruptFrame` ABI 自动生成 256 个硬件特化序言 | Matum 源码无需手写跳板 | 改动 `x64_ir` 栈槽布局复杂度高，且需区分是否有 error code | 否决（留待后续增强） |

## 决策

1. **中断处理契约**：
   - `#[interrupt]` 在 x64 下的语义升级为：若函数体被直接作为无错误码硬件中断入口，后端在序言保存被修改的易失寄存器并在 `iretq` 前恢复；
   - **OS 标准做法（推荐）**：IDT 入口统一指向 `tatum` 编写（或 `#[naked]`）的统一跳板（`isr_common_stub`），按固定结构压入中断号、错误码与 15 个通用寄存器，再以 SysV/Win64 ABI 调用 Matum 编写的 `isr_dispatch(frame: pointer(InterruptFrame))`，返回后恢复现场并 `iretq`。
2. **MMIO 与端口 I/O 契约**：
   - 端口 I/O（`inb`/`outb`、`inw`/`outw`）通过 Matum 封装函数 + `asm { ... }` 实现（`in al, dx` / `out dx, al`）；
   - 显存与 MMIO 内存读写（如 `0xB8000`）在语言层面通过指针解引用完成；后续若引入 IR 优化遍（M4），必须同步引入 `volatile_read` / `volatile_write` 内建函数以禁止消除或合并。
3. **内联汇编系统指令覆盖**：
   - 确认 `inline_asm.c`（与自举前端对应实现）对 `cli`、`sti`、`hlt`、`in`、`out`、`lgdt`、`lidt`、`ltr`、`rdmsr`、`wrmsr`、`invlpg`、`mov cr0/cr3/cr4` 放行并纳入 `tests/asm` 或 `tests/freestanding` 回归测试。

## 理由

- 统一 `isr_common_stub` 跳板是工业级 x64 内核（包括 C/Rust OS 内核）的标准实践，既能统一处理带/不带错误码异常，又能把全部业务逻辑（PIC EOI、PS/2 扫描码解码）留在安全的 Matum 代码中。
- 将 `volatile` 约束与未来优化遍绑定，避免在当前无优化阶段过度设计。

## 后果

- **正面**：T-18b 可以立即以极低风险实现稳定的 PS/2 键盘中断与异常捕获，不会因寄存器破坏导致 Bochs 三重故障（Triple Fault）。
- **负面**：内核工程需包含一个小型 `isr.asm` 跳板文件（交由 `tatum` 汇编）。
- **中性 / 后续义务**：在 `tests/freestanding/` 中增加系统指令内联汇编编译测试与中断跳板链接测试。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-02 IR 平台无关 | 否 | 寄存器保存逻辑仅在 x64 后端或 `tatum` 跳板 |
| I-06 测试覆盖 | 是 | 需为系统指令内联汇编补齐测试用例 |
| I-10 契约需 ADR | 是 | 本 ADR 即为中断与 MMIO 契约的正式记录 |

## 复审触发条件

- M4 启动 IR 优化遍（死代码消除 / 公共子表达式消除），需要立即落盘 `volatile` 内建原语；
- `#[interrupt]` 语法新增带参数变体（如 `#[interrupt(error_code)]`）。

## 关联

- 任务组：`T-18`（M6 裸机与 OS 开发支持）
- 任务卡：`TC-0087`
- 关联 ADR：`ADR-0013`、`ADR-0022`
