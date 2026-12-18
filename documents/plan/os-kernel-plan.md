---
title: Matum + Tatum x64 操作系统内核与 Shell 开发计划（AI 接手指南）
doc_id: OS_KERNEL_PLAN
version: 0.7
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-18
source_of_truth: false
---

# Matum + Tatum x64 操作系统内核与 Shell 开发计划（AI 接手指南）

本文件是 [plan/roadmap.md](./roadmap.md) 中 **M6（`T-18`～`T-22`）** 的可执行拆解手册，面向需要接手后续开发的 AI 与人类协作者。唯一阶段/门禁权威出处仍为 [plan/roadmap.md](./roadmap.md)，实测运行数字以 [plan/status.md](./status.md) 为准。

---

## 1. AI 接手必读约束（不可违反）

在动任何代码前，必须遵守 [AGENTS.md](../../AGENTS.md) 与 [01-charter.md](../01-charter.md)：

1. **红线与不变量（`I-01`～`I-12`）**：
   - `src/ir/` 严禁出现任何平台寄存器名、段名或汇编方言（`I-02`）；
   - 语义解析只在前端/IR 生成阶段发生一次（`I-03`）；
   - 不自研汇编器/链接器，目标码必须通过 `tatum` / `tatum-link` 生成（`I-04`）；
   - **双前端同步**：凡涉及语言特性、内建原语或 `--target=x64-freestanding` 行为变更，C11 前端（`src/`）与 L2 自举前端（`compiler/src/`）必须同步实现，且 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致（`I-05`）。
2. **ADR 先行（`I-10`）**：新增语言语法、内建原语、ABI 契约或跨模块接口，必须先有 `Accepted` 状态的 ADR（如 `ADR-0022`～`ADR-0025`），再改代码。
3. **跨仓只读与交接单（红线 11）**：`tatum` 仓库对 Matum 会话**只读**。需要 `tatum` / `tatum-link` 新增能力时，只能在 `tatum/.ai/inbox/` 下新建交接单（按「事实 → 依据 → 请求事项 → 验收建议 → 回执方式」五段写），严禁直接修改 `tatum/` 源码。
4. **TDD 与可判定验收**：每个切片先写红阶段用例（`tests/freestanding/`、`tests/os_primitives/`、`tests/x64_os/`），再实现转绿；不伪造数字，不弱化断言。
5. **版本控制边界**：未经用户明确许可，不得执行 `git commit` / `git push`；受控文档改正文必须 `version` +0.1（本文件之后由接手者按规则升版）。

---

## 2. 当前基线与已有资产（接手起点）

截至 **2026-12-17**（基线提交 `d2687c3`），以下能力已落地并有回归套件守卫：

### 2.1 已完成阶段与契约
- **T-18（达成，`TC-0088`～`TC-0091`）**：
  - [ADR-0022](../adr/0022-x64-freestanding-target.md)：`--target=x64-freestanding`、`--no-runtime`、`--entry <sym>`（剥离 `stdio.mtm` 与 `kernel32` 导入）。
  - [ADR-0023](../adr/0023-os-interrupt-and-mmio-primitives.md)：中断帧保存双层策略与 MMIO/端口契约。
  - 双前端对齐：`tests/x64_os/` 使用 `pointer(u8)` + NUL 扫描，同时通过 C11 `matumc.exe` 与 L2 自举 `l2_stage3.exe` 编译并通过 Bochs 3.1 验收；`isr.asm` 已改用 `tatum` 原生 `iretq`。
- **T-19 已落地切片（`TC-0092`、`TC-0093`）**：
  - [ADR-0024](../adr/0024-volatile-memory-access-builtins.md)（`TC-0092`）：`volatile_read` / `volatile_write` 内建，IR 标记 `IRF_VOLATILE`（`.volatile`），x64 发射单条 `mov`。
  - [ADR-0025](../adr/0025-atomic-operations-and-memory-barrier-builtins.md)（`TC-0093`）：`atomic_load` / `atomic_store` / `atomic_fetch_add` / `atomic_exchange` / `atomic_compare_exchange` / `memory_barrier` 六个内建。
- **T-20a（达成，`TC-0094`）**：0～31 号异常统一跳板与诊断转储——`isr.asm` 落地区分有/无 Error Code 的 32 个异常 stub + `isr_common_stub`（统一压入标准 `InterruptFrame` 后调用 `isr_dispatch`）+ `read_cr2`/`trigger_ud`；`kernel.mtm` 落地 `InterruptFrame` 结构与 `isr_dispatch`（对 `#DF`/`#GP`/`#PF` 打印 VEC/ERR/RIP/CS/RFLAGS 并在 `vec==14` 时打印 CR2 后停机）；Shell 新增 `ud`/`pf` 命令触发 `#UD`/`#PF` 供 Bochs 验收。
- **T-20b（达成，`TC-0095`）**：4 KiB 页帧位图分配器（PMM）——`kernel.mtm` 落地 `pmm_init`（解析 `0x5000` E820 表取 `type==1` 最大结束地址，位图覆盖 `[0, max_usable_end)` 且先全置 1 再按可用区清 0）、`pmm_bit_set`/`pmm_bit_clear`/`pmm_bit_get`（`>>3`/`&7` 定位 + 8 元素掩码查表）、`pmm_alloc_page`/`pmm_free_page`/`pmm_free_count`；Shell `mem` 命令追加 `PMM total/used/free frames` 统计、新增 `pmmtest` 自检命令；位图用全局 `u8[]` 数组下标访问规避 L2 前端 `dereference(pointer(u8))` 字节存储缺陷，双前端 Bochs 14/14 一致。
- **T-20c 第一子切片（达成，`TC-0096`）**：动态虚拟内存（VMM）映射/解映射——`kernel.mtm` 落地 `vmm_map_page`/`vmm_unmap_page`（提取四级页表索引，PDE 空缺时经 PMM 分配并清零 4 KiB 页表后写入 `present|writable`，PTE 写入 `phys|flags` / 解映射清零，基址沿用 `loader.asm` 固定布局 PML4@0x90000 / PDPT@0x91000 / PD@0x92000）；`isr.asm` 新增 `invlpg_addr` 汇编封装（`invlpg [rcx]`，规避双前端 inline-asm 白名单差异）；Shell 新增 `vmmtest` 自检命令（映射 `0x20000000`→新页帧→读写双向校验→解映射→访问触发 `#PF` 且 `CR2=0x20000000` 闭环）。内核堆（`kmalloc`/`kfree`）已放弃（`TC-0100`），高半核迁移留待后续子切片，双前端 Bochs 16/16 一致。

### 2.2 关键代码与测试入口
| 资产 | 路径 | 说明 |
| --- | --- | --- |
| 16 位 MBR 引导 | `tests/x64_os/boot/mbr.asm` | 512B，`INT 13h AH=42h` 加载 `loader.bin` 与内核 |
| 16→32→64 加载器 | `tests/x64_os/boot/loader.asm` | E820 探测（`0x5000`）、A20、4 级恒等页表（16MiB）、PE64 加载到 `0x100000` |
| 汇编中断/I/O 胶水 | `tests/x64_os/kernel/isr.asm` | `lidt_load`、`outb`/`inb`、`cpu_sti`/`cli`/`hlt`、`isr_irq1_stub`（`iretq`）、0～31 号异常 stub + `isr_common_stub` + `read_cr2`/`trigger_ud`/`invlpg_addr`（`invlpg` 封装） |
| Matum x64 内核 | `tests/x64_os/kernel/kernel.mtm` | 8259 PIC、64 位 IDT、VGA `0xB8000`、COM1 `0x3F8`、PS/2 IRQ1 环形队列、基础 Shell |
| Bochs 验收套件 | `tests/x64_os/test.py` | 镜像构建 + Bochs 3.1 无头串口验收（C11 + L2 双前端） |
| 裸机与 OS 原语套件 | `tests/freestanding/`、`tests/os_primitives/` | 无宿主胶水汇编/COFF64、volatile/atomic 语义与诊断 |

### 2.3 常用基线验证命令
```powershell
. .\setup_env.ps1
.\build.ps1 -SkipTest
.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2
.\test.ps1 -Category freestanding,os_primitives,x64_os -NoReport
.\verify.ps1
```

---

## 3. 详细开发路线与可执行切片

### 阶段 1（T-19 剩余项）：语言原语与裸机工具链补齐

| 切片 | 内容与范围 | 前置依赖 | 交付物 | 验收标准（可判定） |
| --- | --- | --- | --- | --- |
| **T-19c** 函数指针评估与实现 | 评估并设计受限函数指针（如 `fn(Args): Ret` 或等价类型语法），用于 Shell 命令注册表、IDT 回调、VFS 操作表与线程入口；若引入语法需 L2/L3 ADR | `ADR`（先批后写） | `src/` + `compiler/src/` 双前端支持、类型检查与间接 `call` 发射 | `tests/functions/` 或 `tests/os_primitives/` 新增函数指针传参/表分发正例与类型错误反例；`l2` 固定点一致 |
| **T-19d** `freestanding` 堆钩子与裸机核心库 | ① 明确 `x64-freestanding` 下用户自定义 `malloc`/`realloc`/`free` 签名与链接契约（支持内核 `new`/`delete`）；② 新增纯裸机可复用库（`src/lib/freestanding/` 或 `tests/x64_os/lib/`：`kmem`/`kstr`/`kprintf`/端口与控制寄存器封装） | `ADR-0022` | 契约文档 + 裸机核心库 + `tests/freestanding/` 用例 | 未提供 `malloc` 且使用 `new` 时有明确诊断或链接失败；提供自定义分配器时 `new`/`delete` 在 Bochs 下正常分配释放 |
| **T-19e** `tatum-link` 高半核/ELF64 裸机链接（跨仓交接，已交付） | 向 `tatum/.ai/inbox/` 发交接单：请求 `tatum-link` 支持高半核链接基址（如 `0xFFFFFFFF80000000`）、VMA/LMA 分离或轻量链接脚本与标准 `elf64` 裸机内核输出 | `tatum` 现状调研 | `tatum` P28 已交付：`--image-base`/`--lma-base`、边界符号（`__bss_end`/`_end` 等，`PROVIDE` 可覆盖）、`--oformat=binary` + `--section-first`、ELF64 `.symtab`/DWARF 透传、`tatum-ar` 静态库（`TC-382`、`TC-391`~`TC-394`） | 已交付（`T-19e` 收口）：`matumc` + `tatum-link` 产出的高半核内核可被引导器加载；`T-20`~`T-22` 工具链行由同批复用（详见 §4） |

---

### 阶段 2（T-20）：内核异常体系与内存管理子系统

目标：将 `kernel.mtm` 从「16 MiB 恒等映射 + 单 IRQ1」升级为具备异常保护、物理页帧分配与动态分页的内核。

| 切片 | 内容与范围 | 前置依赖 | 交付物 | 验收标准（可判定） |
| --- | --- | --- | --- | --- |
| **T-20a** 统一异常跳板与诊断转储（TC-0094 已达成） | 在 `isr.asm` 落地 0～31 号 CPU 异常统一入口（区分无/有 Error Code 向量，统一压入 `InterruptFrame` 调用 `isr_dispatch`）；在 `kernel.mtm` 实现 `#DF`/`#GP`/`#PF` 捕获并向 COM1/VGA 打印 `VEC`/`ERR`/`RIP`/`RSP`/`CR2` | `T-18`、`ADR-0023` | `isr.asm` + `kernel.mtm` 异常模块 + `tests/x64_os/` 故意触发 `#PF` 或 `#UD` 验证用例 | Bochs 串口输出匹配异常向量号与故障地址，不发生静默 Triple Fault |
| **T-20b** 物理页帧分配器（PMM）（TC-0095 已达成） | 解析 `loader.asm` 写入 `0x5000` 的 E820 表，排除内核自身占用与低端保留区，实现 4 KiB 页帧位图分配器（`pmm_alloc_page` / `pmm_free_page` / 统计空闲页） | `T-20a` | `kernel.mtm` PMM 模块 + Shell `mem` 命令增强（显示已用/空闲物理页）+ `pmmtest` 自检 | 分配/释放/边界耗尽测试通过；Bochs `mem` 命令输出与 E820 可用内存一致 |
| **T-20c** 动态虚拟内存（VMM）与内核堆 | ① 4 级页表动态映射/解映射（`vmm_map_page` / `vmm_unmap_page` + `invlpg`，TC-0096 已达成）；② 内核堆分配器（`kmalloc`/`kfree`）对接 `T-19d` 堆钩子（已放弃 `TC-0100`）；③ 内核迁移至高半核（若 `T-19e` 就绪） | `T-20b`、`T-19d` | ① 已并入 `kernel.mtm` + `isr.asm`；②③ `kheap.mtm` 等 | ① 动态映射新虚拟页并读写成功；`unmap` 后访问触发 `T-20a` `#PF` 且 `CR2` 等于该地址；②③ `new`/`delete` 在内核正常运作 |

---

### 阶段 3（T-21）：定时器、多任务调度与 Ring 3 用户态

目标：建立时间片、内核并发调度与用户空间隔离。

| 切片 | 内容与范围 | 前置依赖 | 交付物 | 验收标准（可判定） |
| --- | --- | --- | --- | --- |
| **T-21a** 定时器与 APIC 演进 | 接入 PIT（IRQ0，如 100 Hz）驱动全局 `g_ticks` 与 `uptime`/`sleep` 命令；评估并迁移至 Local APIC + IOAPIC（使用 `ADR-0024` `volatile_read`/`volatile_write` 访问 MMIO 寄存器） | `T-19`（`volatile`）、`T-20` | `timer.mtm` / `apic.mtm` + Shell `uptime` 命令 | Bochs 串口实测时钟滴答单调递增，`sleep` 延迟可观测 |
| **T-21b** 内核线程与抢占式调度 | 定义任务控制块（TCB），实现汇编上下文切换（保存/恢复 callee-saved 寄存器与 `RSP`/`CR3`），支持至少 2 个并发内核线程抢占/让出切换；使用 `ADR-0025` 原子操作实现自旋锁保护共享队列 | `T-21a`、`ADR-0025` | `sched.mtm` + `switch.asm` | Bochs 串口输出两个并发内核线程交替打印的可判定序列，无死锁/崩溃 |
| **T-21c** TSS 与 Ring 3 用户态 | 在 GDT 中配置用户代码/数据段与 64 位 TSS（`RSP0`/`IST`）；实现 `syscall`/`sysret`（配置 `STAR`/`LSTAR`/`SFMASK` MSR）与最小系统调用（`sys_write`/`sys_exit`） | `T-21b` | `syscall.mtm` + 首个 Ring 3 测试程序 | Ring 3 用户代码执行 `syscall` 打印字符串到 COM1 并安全退出回内核 |

---

### 阶段 4（T-22）：存储驱动、文件系统与可扩展 Shell

目标：使操作系统具备持久化存储与从磁盘加载执行程序的能力。

| 切片 | 内容与范围 | 前置依赖 | 交付物 | 验收标准（可判定） |
| --- | --- | --- | --- | --- |
| **T-22a** PCI 枚举与块设备驱动 | 通过端口 `0xCF8`/`0xCFC` 枚举 PCI 总线；实现 ATA PIO（或 AHCI）磁盘读写驱动（`blk_read`/`blk_write`），在 Bochs 配置挂载数据盘镜像 | `T-20`、`T-21a` | `pci.mtm` + `ata.mtm` + `tests/x64_os/` 磁盘镜像夹具 | 内核从虚拟磁盘读取已知魔数扇区并在 Bochs 串口校验通过 |
| **T-22b** 文件系统与用户程序加载 | 实现只读/读写简单文件系统（FAT32 子集或自定义简化 FS）；实现 ELF64/PE64 用户态加载器，Shell 新增 `ls`、`cat`、`exec <prog>` 命令 | `T-22a`、`T-21c`、`T-19c` | `fs.mtm` + `loader_elf.mtm` + 扩展 Shell | Bochs 串口自动化输入 `ls`、`cat readme.txt`、`exec hello` 全部输出期望结果 |

---

### 可选分支：32 位 x86（IA-32 保护模式）支持
- 当前 [01-charter.md](../01-charter.md) §3.2 将 32 位 x86 列为未实现项。除非用户明确要求启动该分支，否则全部 OS 开发聚焦 **x86-64**。
- 若启动 32 位 x86：必须先走 L3 ADR 修改宪章边界，并在 `src/backend/` 与 `compiler/src/` 新增 `x86-freestanding` 目标（`tatum` 侧已原生支持 `bits 32` 与 `elf32`/`win32`）。

---

## 4. 跨仓协同清单（Matum ↔ Tatum）

| 需求项 | 责任方 | 交互方式 | 状态 |
| --- | --- | --- | --- |
| `iretq`/`iretd`/`iretw` 指令编码 | Tatum | `tatum` `TC-378` 已落地 | 已完成并合入 `TC-0091` |
| `tatum-link` 裸机高半核基址、VMA/LMA 分离或链接脚本、`elf64` 裸机镜像输出 | Tatum | `tatum` P28 已交付（`tatum` `TC-382`、`TC-391`~`TC-394`；见 `tatum` `docs/plan/p28-os-kernel-toolchain.md`） | 已交付（`T-19e` 收口，`T-20`~`T-22` 工具链行由同批复用） |
| `tatum --syntax=nasm` 宏与 16/32/64 混合引导汇编 | Tatum | 现有能力已满足 `mbr.asm` / `loader.asm` / `isr.asm` | 可用 |

---

## 5. 其他 AI 接手执行 SOP（单切片标准流程）

每次只认领 **1 个切片**（例如 `T-19c` 或 `T-20a`），严格按以下步骤推进：

1. **进场上下文**：读 `AGENTS.md` → `documents/plan/status.md` → 最新 `.ai/sessions/SESSION-*.md` → 本文件对应切片。
2. **建任务卡（DoR）**：在 `.ai/task-cards/` 新建 `TC-XXXX-<slug>.md`（模板见 `documents/process/task-card.md`），写明文件白名单与可判定验收标准；若触及语言/ABI 契约，先开并获批 ADR。
3. **跑基线**：先跑 `.\verify.ps1` 或相关套件确认基线全绿。
4. **TDD 实施**：
   - 先写会红的测试用例（`tests/freestanding/`、`tests/os_primitives/` 或 `tests/x64_os/`）；
   - 修改 C11 前端与 `compiler/src/` 自举前端（若涉及编译器）或内核代码；
   - 跑 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 确认 12 模块固定点一致。
5. **文档与全量门禁**：
   - 若修改了受控文档，正文改动必须配合 `version` +0.1（`python tools/doc_version.py --bump <files>`）及 `python tools/gen_docs_site.py`；
   - 跑 `.\verify.ps1` 全绿（含构建、全部测试与文档门禁）。
6. **会话交接**：在 `.ai/sessions/` 新建交接记录，写清改动清单、实测命令与结果、未完成项，供下一位 AI 无缝接手；**未获用户许可不执行 `git commit`**。
