---
card_id: TC-0094
title: T-20a 统一异常跳板与诊断转储（#PF/#GP/#DF 寄存器/CR2 转储）
level: L1
status: Done
owner: funnyddq
created: 2026-12-17
related_fr: [FR-30]
related_adr: [ADR-0023]
related_task: [T-20]
---

# TC-0094 统一异常跳板与诊断转储（#PF/#GP/#DF 寄存器/CR2 转储）

## 目标

在不触碰编译器 `src/` 与 IR/ABI 契约的前提下，把 `tests/x64_os/` 原型内核从「仅 IRQ1 + spurious 跳板」升级为具备 0～31 号 CPU 异常统一入口的内核：在 `isr.asm` 落地区分「有 / 无 Error Code」的异常跳板与 `isr_common_stub`（统一压入 `InterruptFrame` 后调用 Matum 的 `isr_dispatch`）；在 `kernel.mtm` 落地 `isr_dispatch`，对 `#DF`/`#GP`/`#PF` 等打印 `VEC`/`ERR`/`RIP`/`RSP`/`CR2` 到 COM1/VGA 后停机。配套在 `tests/x64_os/test.py` 增加故意触发 `#UD`（无 Error Code）与 `#PF`（有 Error Code）的 Bochs 验收用例，双前端（C11 + L2）各跑一组。

## 依据（原文引用）

- `documents/plan/roadmap.md` T-20 ①（原文）：「① 0～31 号异常统一跳板（区分有/无 Error Code）与 `#PF`/`#GP`/`#DF` 寄存器/CR2 转储」。
- `documents/plan/os-kernel-plan.md` T-20a 内容与范围（原文）：「在 `isr.asm` 落地 0～31 号 CPU 异常统一入口（区分无/有 Error Code 向量，统一压入 `InterruptFrame` 调用 `isr_dispatch`）；在 `kernel.mtm` 实现 `#DF`/`#GP`/`#PF` 捕获并向 COM1/VGA 打印 `VEC`/`ERR`/`RIP`/`RSP`/`CR2`」；验收标准（原文）：「Bochs 串口输出匹配异常向量号与故障地址，不发生静默 Triple Fault」。
- `documents/03-requirements.md` FR-30 验收标准（原文，本轮将同步用例数）：「`tests/x64_os/`（`tatum` 16→32→64 引导 + Matum 内核 + Bochs Shell 验收，C11 与 L2 各 3 条）」。
- `documents/adr/0023-os-interrupt-and-mmio-primitives.md`（Accepted，2026-12-17）决策 1 之「OS 标准做法（推荐）」（原文）：「IDT 入口统一指向 `tatum` 编写（或 `#[naked]`）的统一跳板（`isr_common_stub`），按固定结构压入中断号、错误码与 15 个通用寄存器，再以 SysV/Win64 ABI 调用 Matum 编写的 `isr_dispatch(frame: pointer(InterruptFrame))`，返回后恢复现场并 `iretq`」。

## 变更级别与理由

L1（黄区）：只改 `tests/x64_os/` 测试资产（`isr.asm`、`kernel.mtm`）与测试脚本（`test.py`），不新增语言特性、不改 IR 指令集、不改调用约定、不碰 `src/` 编译器源码。中断契约已由 Accepted 的 ADR-0023 定义，本卡仅落地其「OS 标准做法」分支。另需同步受控文档（数字 / 状态），属「文档同步」，一轮 `+0.1`。

## 加载的上下文

- [x] AGENTS.md（含红区与不变量，来自上一会话）
- [x] documents/plan/status.md（v0.104，全量 378/378，x64_os 6/6）
- [x] documents/plan/roadmap.md（T-20 行，状态「待办」）
- [x] documents/plan/os-kernel-plan.md（T-20a 切片 + §5 AI 接手 SOP）
- [x] documents/03-requirements.md（FR-30）
- [x] documents/07-traceability.md（FR-30 行）
- [x] documents/adr/0023-os-interrupt-and-mmio-primitives.md
- [x] documents/process/task-card.md（模板）
- [x] tests/x64_os/kernel/isr.asm
- [x] tests/x64_os/kernel/kernel.mtm
- [x] tests/x64_os/test.py
- [x] src/backend/inline_asm.c（`check_mnemonic` 仅校验标识符/指令/`%`/`ptr`，`ud2` 可放行）
- [x] .ai/task-cards/TC-0093-*.md（格式参照）

## 允许改动的文件（白名单）

- `tests/x64_os/kernel/isr.asm`（新增 0～31 号异常跳板 + `isr_common_stub` + `read_cr2` + 跳板地址表）
- `tests/x64_os/kernel/kernel.mtm`（`InterruptFrame` 结构、`isr_dispatch`、IDT 接线、`ud`/`pf` 触发命令、`read_cr2` extern、help 文案）
- `tests/x64_os/test.py`（新增 `#UD`/`#PF` Bochs 用例，双前端各跑一组）
- `.ai/task-cards/TC-0094-*.md`（本卡）
- `.ai/sessions/SESSION-20261217-*.md`（交接记录，新建）
- 受控文档（各 `+0.1`）：`documents/03-requirements.md`、`documents/07-traceability.md`、`documents/plan/roadmap.md`、`documents/plan/status.md`、`documents/plan/os-kernel-plan.md`

## 明确禁止

- 不得修改 `src/` 编译器源码（含 `src/ir/`、`src/backend/x64_ir.c`、`src/backend/inline_asm.c`）、`compiler/src/` 自举前端；本卡不改 `#[interrupt]` 的既然后端语义。
- 不得修改 `tests/x64_os/boot/mbr.asm`、`tests/x64_os/boot/loader.asm`（引导器 / E820 布局不动）。
- 不得放宽现有 x64_os 三条例的断言（`build_image` / `bochs_boot_long_mode` / `bochs_shell_cli` 的期望串保持不变）。
- 不得改动 8086-rom、freestanding、os_primitives 等其他套件；不得引入第三方依赖。
- 不得自行 `git commit`（提交需用户另行授权）。
- 不实现 `#DF`/`#GP` 的「恢复执行」或异常返回语义——本卡所有 0～31 异常均为致命，打印后 `cpu_halt_loop()` 停机。

## 实现要点

1. **isr.asm 跳板**（沿用现有 `isr_irq1_stub` 的寄存器保存风格）：
   - 为 0～31 每个向量生成一个 `isr_excN_stub`。带 Error Code 的向量（8/10/11/12/13/14/17/21/29/30，实现时对照 Intel SDM Vol 3 Table 6-1 复核）硬件已压错误码，跳板只 `push N`；其余向量跳板先 `push 0`（占位错误码）再 `push N`，随后 `jmp isr_common_stub`。
   - `isr_common_stub`：依序 `push rax..r15`（rax 先），`mov rbp, rsp`、`mov rcx, rbp`（RCX = 帧指针）、`and rsp, -16`、`sub rsp, 32`、`call isr_dispatch`、`mov rsp, rbp`、逆序 `pop r15..rax`、`add rsp, 16`（丢弃 vec+err）、`iretq`。
   - `InterruptFrame` 内存布局（偏移 0 = 保存后 `rsp`，与 push 逆序一致）：`r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax`（各 8 字节，共 120）→ `vec`(120) → `err`(128) → `rip`(136) → `cs`(144) → `rflags`(152)。长模式下同特权级异常 CPU 不压 SS/RSP。
   - `read_cr2`：`mov rax, cr2` / `ret`。新增 `isr_exc_stub_table`（32 个 `dq` 地址）与 `isr_exc_stub_table_addr`（`lea rax, [rel isr_exc_stub_table]`）；保留 `isr_irq1_stub`/`isr_spurious_stub` 及其 `*_addr` 不动。
2. **kernel.mtm**：
   - 新增 `struct InterruptFrame { ... }`（字段顺序严格对应上表）。
   - 新增 `extern function isr_exc_stub_table_addr(): u64;` 与 `extern function read_cr2(): u64;`。
   - `idt_init`：先按现有逻辑全向量挂 spurious、`0x21` 挂 IRQ1，再读 `isr_exc_stub_table` 的 32 个 qword，对 `i` 在 0～31 逐个 `idt_set_gate(i, table[i])` 覆盖。
   - `export function isr_dispatch(frame: pointer(InterruptFrame)): void`：读 `frame.vec`/`frame.err`/`frame.rip`/`frame.cs`/`frame.rflags`，打印 `EXC vec=<d> err=<d> rip=<hex> cs=<hex> rflags=<hex>\n`；当 `vec == 14` 再打印 `PF cr2=<hex>\n`（`read_cr2()`）；随后打印 `Fatal exception: kernel halted.\n` 并 `cpu_halt_loop()`。打印用现有 `kput_u64`/`kput_hex`（经 `kputc` 同时落 COM1 与 VGA）。
   - Shell 新增 `ud`（`asm { ud2 }` 触发 #UD）与 `pf`（对 `cast(pointer(u64), 0xDEADBEEF)` 解引用触发 #PF，CR2=0xDEADBEEF）命令；`help` 文案追加 ` ud pf`（保持现有断言子串 `Commands: help clear echo mem info halt reboot` 仍为前缀）。
3. **test.py**：新增异常用例，双前端各跑一组（前缀 `x64_os` / `x64_os_l2`），与 T-18 双前端契约一致：
   - `exception_ud`：发送 `ud\n`，断言 COM1 含 `vec=6`。
   - `exception_pf`：发送 `pf\n`，断言 COM1 含 `vec=14` 与 `cr2=0xDEADBEEF`。
   - 触发后内核停机，用例在断言命中后 `proc.kill()` 收尾；不把「静默 Triple Fault / 无输出」当作通过。

## 测试计划（先于实现填写）

- 新增用例：`tests/x64_os/test.py` 增加 `x64_os/exception_ud`、`x64_os/exception_pf`、`x64_os_l2/exception_ud`、`x64_os_l2/exception_pf`（每组各 1 条 `exception_ud` + 1 条 `exception_pf`，共 4 条新记录）。
- 红阶段命令与预期失败：**只改 `test.py`**（先落 4 条新用例，不改 `isr.asm`/`kernel.mtm`），`.\test.ps1 -Category x64_os -NoReport`（或等价 `python tests/x64_os/test.py`）。预期：`ud`/`pf` 命令当前不存在（落入 `Unknown command`），COM1 无 `vec=6`/`vec=14`/`cr2=0xDEADBEEF`，4 条新用例全部 FAIL；原有 6 条保持 PASS（不因新增用例回退）。

## 验收

- [x] 红阶段：只改 `test.py` 先落 4 条用例并看到失败（`.\test.ps1 -Category x64_os -NoReport` → 6 PASS / 4 FAIL；`ud`/`pf` 落入 `Unknown command`，无 `vec=6`/`vec=14`/`cr2`，无 Triple Fault）
- [x] 绿阶段：`isr.asm`/`kernel.mtm` 实现后 `.\test.ps1 -Category x64_os -NoReport` 全绿（x64_os **10/10**：C11 5/5 + L2 5/5）
- [x] `.\verify.ps1` 全量通过（**382/382**，原 378 + 4）
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致（本卡不改编译器源码，预期未变；已跑留证）
- [x] 受控文档已 `--bump` 且本卡只升一轮（5 份各 +0.1；`doc_version.py --check` 0 error）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/plan/roadmap.md` — T-20 状态「待办」→「进行中（① 已达成，② ③ 待办）」
- [x] `documents/plan/status.md` — 实测数字（全量 378→382、x64_os 6/6→10/10）+ TC-0094 摘要 + 工作区状态
- [x] `documents/03-requirements.md` — FR-30 验收「C11 与 L2 各 3 条」→「各 5 条」
- [x] `documents/07-traceability.md` — FR-30 行「后续任务 / 状态」补 T-20a（TC-0094）已落地
- [x] `documents/plan/os-kernel-plan.md` — T-20a 切片标注达成（TC-0094）

## 实际改动 / 偏离项（完成后填写）

**改动文件（全部在白名单内）：**
- `tests/x64_os/kernel/isr.asm`：新增 32 个异常 stub（带 Error Code 向量 8/10/11/12/13/14/17/21/29/30 只 `push N`，其余先 `push 0` 再 `push N`，统一 `jmp isr_common_stub`）+ `isr_common_stub`（`push rax..r15` 保存 15 个 GPR → `mov rcx, rbp` 传帧指针 → `and rsp, -16` / `sub rsp, 32` 对齐 → `call isr_dispatch` → `mov rsp, rbp` → 逆序 `pop r15..rax` → `add rsp, 16` → `iretq`）+ `read_cr2`（`mov rax, cr2`）+ `trigger_ud`（`ud2`）+ `isr_exc_stub_table`（32 `dq`）+ `isr_exc_stub_table_addr`；保留 `lidt_load`/`outb`/`inb`/`isr_irq1_stub`/`isr_spurious_stub` 不变。
- `tests/x64_os/kernel/kernel.mtm`：新增 `#[layout(C)] struct InterruptFrame`（r15..rax → vec/err/rip/cs/rflags，字段顺序严格对应栈布局）、`export function isr_dispatch(frame)`（打印 `EXC vec= err= rip= cs= rflags=`，`vec==14` 时追加 `PF cr2=`，随后 `cpu_halt_loop` 停机）、extern `isr_exc_stub_table_addr`/`read_cr2`/`trigger_ud`、`idt_init` 覆盖 0～31 号门、Shell `ud`/`pf` 命令与 help 文案。
- `tests/x64_os/test.py`：抽离 `pack_image()`/`boot_and_drive()`；`run_group()` 分三次独立 Bochs 启动（`os.img`/`os_ud.img`/`os_pf.img`，规避磁盘镜像排他锁竞态）；新增 4 条用例 `x64_os/exception_ud`、`x64_os/exception_pf`、`x64_os_l2/exception_ud`、`x64_os_l2/exception_pf`。

**红/绿证据：**
- 红阶段：`.\test.ps1 -Category x64_os -NoReport` → **6 PASS / 4 FAIL**（`ud`/`pf` 落入 `Unknown command`，无 `vec=`/`cr2`，无 Triple Fault）。
- 绿阶段：`.\test.ps1 -Category x64_os -NoReport` → **10/10**（C11 5/5 + L2 5/5）；`.\verify.ps1` → **382/382**；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → 12 模块 SHA256 固定点一致；`python tools/doc_version.py --check` → 0 error。

**版本升级清单（各 +0.1，仅一轮）：**
- `documents/03-requirements.md` 0.13→0.14；`documents/07-traceability.md` 0.31→0.32；`documents/plan/roadmap.md` 0.43→0.44；`documents/plan/status.md` 0.104→0.105；`documents/plan/os-kernel-plan.md` 0.1→0.2。

**偏离项：**
- `ud2` 未按原「Shell 内联 `asm { ud2 }`」方案落地：L2 自举前端 `check_mnemonic` 白名单拒绝 `ud2`（C11 前端放行），故将 `ud2` 移入 `isr.asm` 作为 `trigger_ud()`、`kernel.mtm` 经 extern 调用，规避双前端 inline-asm 差异（仍在白名单内、不触碰编译器源码）。
- `InterruptFrame` 未含 `ss`/`rsp`：长模式同特权级异常 CPU 不压 SS/RSP（卡内已说明），结构仅含 `rip`/`cs`/`rflags` 及跳板压入字段。
- `status.md` 额外校正「工作区基线提交/工作区状态」为实际 HEAD `9cb995c`（TC-0093 已在 `d2687c3` 提交、os-kernel-plan 在 `9cb995c` 提交），修正原 v0.104 的陈旧描述。

**提示音：done。**

**未解决问题：**
- 无。T-20a 收口；`#DF`/`#GP` 已由统一跳板 + `isr_dispatch` 覆盖（按向量号打印并停机），但本卡只落 `#UD`/`#PF` 两条 Bochs 触发用例，符合卡内验收口径（「故意触发 `#PF` 或 `#UD`」）。
