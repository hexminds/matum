---
card_id: TC-0089
title: T-18b/c/d：Tatum 16→32→64 引导器、Matum x64 内核与命令行解释器（Bochs 验证）
level: L2
status: Done
owner: funnyddq
created: 2026-12-16
related_fr: [M6, T-18]
related_adr: [ADR-0022, ADR-0023]
related_task: [T-18]
---

# TC-0089 Tatum 16→32→64 引导器、Matum x64 内核与命令行解释器

## 目标
在 `tests/x64_os/` 构建并验证完整的 x64 引导与命令行操作系统：
1. `boot/mbr.asm`（`tatum -f bin`）：512 字节 MBR（`0x7C00`、`0xAA55`），BIOS `INT 13h` 加载 `loader.bin`（`0x7E00`）与 `kernel.exe`（`0x10000`）；
2. `boot/loader.asm`（`tatum -f bin`）：`INT 15h E820` 探测内存、开启 A20、16→32 保护模式、4 级恒等页表（2MiB 大页）→ 64 位长模式，解析加载 PE64 `kernel.exe` 到 `0x100000` 并调用 `kernel_main(boot_info)`；
3. `kernel/isr.asm`（`tatum --syntax=nasm -f win64`）：`lgdt_load`、`lidt_load`、通用寄存器保存的 `isr_irq1_stub`（`iretq`）；
4. `kernel/kernel.mtm`（`matumc --target=x64-freestanding`）：8259 PIC 重映射、64 位 IDT、VGA `0xB8000`、COM1 `0x3F8`、端口 `0xE9`、PS/2 键盘 IRQ1 环形队列与内置命令行解释器（`help`/`clear`/`echo`/`mem`/`info`/`halt`/`reboot`）；
5. `tests/x64_os/test.py`：使用 C11 `matumc.exe` 与 `l2_stage3.exe` 分别编译内核，打包 `os.img` 并在 Bochs 3.1 下无头启动与交互命令验收。
