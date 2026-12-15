---
card_id: TC-0087
title: M6 长期开发计划：Matum + Tatum x64 裸机引导与命令行操作系统（Bochs 验证）
level: L2
status: Ready
owner: funnyddq
created: 2026-12-16
related_fr: [M6, T-18]
related_adr: [ADR-0022, ADR-0023]
related_task: [T-18]
---

# TC-0087 M6 长期开发计划：Matum + Tatum x64 裸机引导与命令行操作系统

> 本文档为可接力的完整工程开发计划（L2/L3 拆分路线图）。任意后续 AI 协作者只需按本文档与 `AGENTS.md` 逐阶段推进即可。

## 1. 最终目标与验收标准

使用 `matumc`（C11 前端 + `compiler/` 自举前端）与 `tatum` / `tatum-link` 构建一个可在 **Bochs** 下运行的 x64 引导与操作系统镜像，满足：
1. **16 位 MBR → 32 位保护模式 → 64 位长模式** 完整引导进入 Matum 编写的 `kernel_main`。
2. **x64 内核基础驱动**：64 位 GDT/IDT、8259 PIC 重映射、VGA 文本显存（`0xB8000`）、COM1 串口（`0x3F8`）、PS/2 键盘 IRQ1 环形缓冲。
3. **基础命令行解释器（Shell）**：至少支持 `help`、`clear`、`echo <text>`、`mem`、`halt` / `reboot`。
4. **双前端对齐与门禁全绿**：C11 前端与 `l2_stage3.exe` 均可编译通过且产物行为一致；`.\verify.ps1` 与 `.\bootstrap.ps1 -Mode l2` 全绿。

---

## 2. 现状与已确认的技术缺口（2026-12-16 审计基线）

### 2.1 已有基础
- `tatum` 汇编器已支持 `bits 16` / `bits 32` / `bits 64`、`-f bin` / `-f win64` / `-f elf64`、`--syntax=tatum|nasm|asm86|masm`。
- Matum 语言已具备 `#[naked]`（无序言，[x64_ir.c](file:///c:/Users/marcv/src/hexminds/matum/src/backend/x64_ir.c#L1766-L1773)）、`#[interrupt]`（`iretq`/`iret`，[x64_ir.c](file:///c:/Users/marcv/src/hexminds/matum/src/backend/x64_ir.c#L1028-L1031)）、`asm { ... }` 内联汇编（[inline_asm.c](file:///c:/Users/marcv/src/hexminds/matum/src/backend/inline_asm.c#L11-L28)）。

### 2.2 待解决缺口
1. **无 x64 裸机目标**：[src/main.c](file:///c:/Users/marcv/src/hexminds/matum/src/main.c#L641-L646) `--target=` 仅支持 `8086-rom`；默认 x64 路径在 [backend_masm.c](file:///c:/Users/marcv/src/hexminds/matum/src/backend/backend_masm.c#L178-L220) 硬编码发射 `matum_start`、`ExitProcess`、`GetProcessHeap`/`HeapAlloc`，且 [win_masm.c](file:///c:/Users/marcv/src/hexminds/matum/src/platform/windows/win_masm.c#L328-L352) 硬编码调用 `tatum -f win64` + `tatum-link ... -l kernel32`。
2. **强制并入宿主运行库**：[src/main.c](file:///c:/Users/marcv/src/hexminds/matum/src/main.c#L793-L989) 无条件读取并合并 `src/lib/stdio.mtm` 等宿主库，缺少 `--freestanding` / `--no-runtime`。
3. **`8086-rom` 为 BIOS ROM 模型而非 MBR**：[backend_8086.c](file:///c:/Users/marcv/src/hexminds/matum/src/backend/backend_8086.c#L25-L34) 与 [rom8086.c](file:///c:/Users/marcv/src/hexminds/matum/src/platform/rom8086/rom8086.c#L61-L170) 硬编码 `CS=0xF000` / `0xFFF0` / 64KB ROM / `nasm -f bin`，且无 32 位保护模式后端（[01-charter.md](file:///c:/Users/marcv/src/hexminds/matum/documents/01-charter.md#L50)）。因此 16→32→64 引导阶段需由 `tatum` 汇编承担。
4. **内联汇编与中断限制**：`asm { ... }` 禁止 `db`/`dw`/`dd`/`dq`/`org`/`section`/`global`/`extern`（[inline_asm.c](file:///c:/Users/marcv/src/hexminds/matum/src/backend/inline_asm.c#L24-L75)）；`#[interrupt]` 目前仅替换 `ret` 为 `iretq`，不自动保存/恢复通用寄存器，也不处理带错误码的异常帧。

---

## 3. 分阶段实施计划（按顺序执行，每步独立建卡并过门禁）

### 阶段 1：架构决策冻结（L2 ADR，先于代码改动）
- [ ] **起草并提交评审 `documents/adr/0022-x64-freestanding-target.md`**（Proposed → Accepted）：
  - 定义 `--target=x64-freestanding`（及可选 `--entry <sym>`、`--no-runtime`）：
    - 不合并 `stdio.mtm` / `stdio_win.mtm` 等宿主运行库；
    - 不发射 `matum_start`、`ExitProcess`、`GetProcessHeap` / `HeapAlloc` / `HeapReAlloc` / `HeapFree`；
    - 规定在 freestanding 模式下使用宿主 `String` / `new` / `println` 的行为（编译期明确报错，或允许用户提供 `malloc`/`free` 符号）；
    - 规定外部汇编对象（`tatum` 产 `.obj`/`.o`）与 Matum 内核产物的链接/镜像生成方式（`-c`/`-S` 产 `.obj` 或 `tatum -f bin` / `tatum-link` 产出）。
- [ ] **起草并提交评审 `documents/adr/0023-os-interrupt-and-mmio-primitives.md`**（Proposed → Accepted）：
  - 规范 `#[interrupt]` 在 x64 下的寄存器保存语义，或明确以 `#[naked]` + 中断跳板保存/恢复全寄存器组；
  - 规范 MMIO / 端口 I/O 读写约定（指针读写语义与内联汇编端口指令）；
  - 同步更新 `documents/00-index.md`、`documents/03-requirements.md`、`documents/06-low-level-design.md`、`documents/07-traceability.md`、`documents/plan/roadmap.md`。

### 阶段 2：编译器裸机目标实现（T-18a，双前端同步）
- [ ] **C11 前端改动**：
  - `src/main.c`：增加 `--target=x64-freestanding`、`--no-runtime`、`--entry <sym>` 解析；freestanding 模式下跳过 `read_runtime_source`；
  - `src/backend/backend_masm.c`：增加 freestanding 标志，跳过 `matum_start` 与 Win32 Heap 胶水发射，按配置发射入口符号与纯 `.code`/`.data`；
  - `src/platform/windows/win_masm.c`：支持 freestanding 模式的 `tatum` 汇编（不强制链接 `kernel32`）。
- [ ] **自举前端对齐（`compiler/`）**：
  - `compiler/src/main.mtm`、`compiler/src/codegen_x64.mtm`：同步实现 `--target=x64-freestanding` / `--no-runtime` / `--entry` 与无 Win32 胶水代码生成；
  - 复验 `.\bootstrap.ps1 -Mode l2` 12 模块固定点一致。
- [ ] **测试套件**：
  - 新增 `tests/freestanding/`（至少覆盖：`compile_error` 禁用宿主 API、无 `kernel32`/`ExitProcess` 依赖检查、入口与裸机对象汇编通过 `tatum` 验证）。

### 阶段 3：Tatum 引导程序与 x64 内核基建（T-18b）
- [ ] **创建 `examples/x64_os/`（或 `tests/x64_os/`）工程目录**：
  - `boot/mbr.asm`（`tatum -f bin`）：`bits 16`、`org 0x7C00`、`0xAA55` 签名；通过 `INT 13h` 加载 Stage 2 与内核镜像；
  - `boot/loader.asm`（`tatum -f bin`）：开启 A20、`INT 15h E820` 内存探测、临时 GDT、32 位保护模式 → 四级恒等页表（PML4/PDPT/PD 2MiB 大页）→ 开启 PAE/LME/PG 进入 64 位长模式并跳转 `kernel_main`；
  - `kernel/isr.asm`（`tatum`）：64 位 GDT/IDT 加载与通用寄存器保存/恢复跳板；
  - `kernel/main.mtm`、`kernel/vga.mtm`、`kernel/serial.mtm`、`kernel/pic.mtm`、`kernel/kbd.mtm`：
    - 8259 PIC 重映射（`0x20–0x2F`）；
    - VGA `0xB8000` 80×25 文本输出与 CRTC 光标控制；
    - COM1 `0x3F8` 串口双写日志（用于无头自动化测试断言）；
    - PS/2 键盘（端口 `0x60`/`0x64`）IRQ1 扫描码解码与环形缓冲区。

### 阶段 4：基础命令行解释器（T-18c）
- [ ] **实现 `kernel/shell.mtm`**：
  - 零宿主依赖行编辑器（回显、退格、回车提交、缓冲区溢出防护）；
  - 固定容量 `argv` 切分器；
  - 内置命令：`help`、`clear`、`echo`、`mem`（输出 `E820` 内存映射）、`halt` / `reboot`（8042 复位 / `cli; hlt`）。

### 阶段 5：Bochs 自动化验收与门禁集成（T-18d）
- [ ] **构建与镜像打包脚本**：用 `tatum` + `matumc` 确定性生成磁盘镜像 `os.img`。
- [ ] **Bochs 无头验证**：
  - 配置 `bochsrc.bxrc`（COM1 输出至日志文件，非交互退出）；
  - 编写测试脚本校验：进入 x64 长模式横幅、键盘/串口输入 `help` / `echo` / `mem` 输出匹配预期；
  - 用 `l2_stage3.exe` 与 C11 `matumc.exe` 分别编译内核并验证行为一致。
- [ ] **文档与门禁收口**：
  - 同步 `documents/07-traceability.md`、`documents/plan/status.md`、`documents/plan/roadmap.md`；
  - 执行 `.\verify.ps1` 全绿。

---

## 4. 接手 AI 必读约束

1. **严格遵守 `AGENTS.md`**：不伪造测试结果、不跳过 `verify.ps1`、不改 `01-charter.md` 不变量（除非先有 `Accepted` ADR）、受控文档改动必升版 `+0.1`、未获用户明确许可不执行 `git commit` / `git push`。
2. **先做基线检查**：动手改代码前先运行 `. .\setup_env.ps1; .\verify.ps1` 确认当前基线全绿。
3. **每完成一个子阶段**：按阶段新建具体任务卡（如 `TC-0088` 起），更新 `.ai/sessions/` 交接记录。
