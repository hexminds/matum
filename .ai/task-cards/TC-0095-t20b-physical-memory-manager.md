---
card_id: TC-0095
title: T-20b 物理页帧分配器（PMM）：E820 位图分配器 + Shell mem/pmmtest 增强
level: L1
status: Done
owner: funnyddq
created: 2026-12-17
related_fr: [FR-30]
related_adr: [ADR-0023]
related_task: [T-20]
---

# TC-0095 T-20b 物理页帧分配器（PMM）：E820 位图分配器 + Shell mem/pmmtest 增强

## 目标

在 `tests/x64_os/` 原型内核内（沿用当前单文件 `kernel.mtm` 约定）落地 4 KiB 页帧位图分配器（PMM）：解析 `loader.asm` 写入物理地址 `0x5000` 的 E820 表，排除低端保留区、内核自身占用与位图自身占用，实现 `pmm_alloc_page` / `pmm_free_page` / `pmm_free_count` 并统计空闲页；Shell 增强 `mem` 命令（在既有 E820 统计之外追加 PMM 已用/空闲页帧数）并新增 `pmmtest` 命令（分配/释放/页对齐/边界耗尽/复位自检）。配套在 `tests/x64_os/test.py` 增加 `mem` 统计与 `pmmtest` 的 Bochs 验收用例，双前端（C11 + L2）各跑一组。

## 依据（原文引用）

- `documents/plan/roadmap.md` T-20 ②（原文）：「② 基于 E820 的物理页帧分配器（PMM）」。
- `documents/plan/os-kernel-plan.md` T-20b（原文）：「解析 `loader.asm` 写入 `0x5000` 的 E820 表，排除内核自身占用与低端保留区，实现 4 KiB 页帧位图分配器（`pmm_alloc_page` / `pmm_free_page` / 统计空闲页）」；验收标准（原文）：「分配/释放/边界耗尽测试通过；Bochs `mem` 命令输出与 E820 可用内存一致」。
- `documents/03-requirements.md` FR-30 验收标准（原文，本轮将同步用例数）：「`tests/x64_os/`（`tatum` 16→32→64 引导 + Matum 内核 + Bochs Shell 验收，C11 与 L2 各 5 条）」。
- `documents/adr/0023-os-interrupt-and-mmio-primitives.md`（Accepted）决策 1：E820 表已由 `loader.asm` 写入 `0x5000`（前 4 字节为区域计数，其后每区域 24 字节：base 8B / len 8B / type 4B / attr 4B），PMM 仅读取该表，不改引导器布局。

## 变更级别与理由

L1（黄区）：只改 `tests/x64_os/` 测试资产（`kernel.mtm`）与测试脚本（`test.py`），不新增语言特性、不改 IR 指令集、不改调用约定、不碰 `src/` 与 `compiler/src/` 编译器源码。PMM 数据源（E820 表）与位图基址决策均不触及 ABI/公开契约，无需新 ADR。另需同步受控文档（数字 / 状态），属「文档同步」，一轮 `+0.1`。

## 加载的上下文

- [x] AGENTS.md（含红区与不变量）
- [x] documents/plan/status.md（v0.105，全量 382/382，x64_os 10/10）
- [x] documents/plan/roadmap.md（T-20 行，状态「进行中（① 已达成，② ③ 待办）」）
- [x] documents/plan/os-kernel-plan.md（T-20b 切片 + §5 AI 接手 SOP）
- [x] documents/03-requirements.md（FR-30）
- [x] documents/07-traceability.md（FR-30 行）
- [x] documents/process/task-card.md（模板）
- [x] tests/x64_os/boot/loader.asm（E820 表布局：`0x5000` 前 4 字节计数，每区域 24 字节）
- [x] tests/x64_os/kernel/kernel.mtm（当前 `cmd_mem` 仅统计展示 E820，无分配逻辑）
- [x] tests/x64_os/test.py（`pack_image`/`boot_and_drive`/`run_group`，三镜像规避排他锁）
- [x] .ai/task-cards/TC-0094-*.md（格式与 T-20a 交付参照）

## 允许改动的文件（白名单）

- `tests/x64_os/kernel/kernel.mtm`（PMM 位图分配器函数、`mem` 命令增强、`pmmtest` 命令、`kernel_main` 接入 `pmm_init`、help 文案）
- `tests/x64_os/test.py`（新增 `mem` 统计与 `pmmtest` Bochs 用例，双前端各跑一组；新增第 4 个独立镜像规避排他锁）
- `.ai/task-cards/TC-0095-*.md`（本卡）
- `.ai/sessions/SESSION-20261217-*.md`（交接记录，新建）
- 受控文档（各 `+0.1`）：`documents/03-requirements.md`、`documents/07-traceability.md`、`documents/plan/roadmap.md`、`documents/plan/status.md`、`documents/plan/os-kernel-plan.md`

## 明确禁止

- 不得修改 `src/` 编译器源码、`compiler/src/` 自举前端；不得引入新语言特性或内建。
- 不得修改 `tests/x64_os/boot/mbr.asm`、`tests/x64_os/boot/loader.asm`（引导器 / E820 写入逻辑 / 16 MiB 恒等映射不动）。
- 不得修改 `tests/x64_os/kernel/isr.asm`（异常跳板与 IRQ 胶水不动）。
- 不得放宽现有 x64_os 用例断言（`build_image` / `bochs_boot_long_mode` / `bochs_shell_cli` / `exception_ud` / `exception_pf` 期望串保持不变）。
- 不得改动 8086-rom、freestanding、os_primitives 等其他套件；不得引入第三方依赖。
- 不得自行 `git commit`（提交需用户另行授权）。
- 不实现动态分页（VMM）、`invlpg`、内核堆或高半核迁移——这些是 T-20c 范围。

## 实现要点

1. **PMM 数据结构（`kernel.mtm` 内，单文件约定）**：
   - 全局：`g_pmm_bitmap: pointer(u8)`、`g_pmm_total_frames: u64`、`g_pmm_free_frames: u64`、`g_pmm_used_frames: u64`、`g_pmm_next_hint: u64`。
   - 位图基址固定 `0x400000`（4 MiB，位于 16 MiB 恒等映射内、内核镜像（1 MiB）与长模式栈（2 MiB）之上，注释说明）。
   - 页帧大小 4096；位图以 1 bit / 4 KiB 帧覆盖整个物理地址范围 `[0, max_usable_end)`。
2. **`pmm_init()`**（`kernel_main` 中在 `g_boot_info` 赋值后调用一次）：
   - 解析 E820：`count`（u32 @0x5000），遍历每区域（`8 + i*24`），取所有 `type==1` 区域的最大结束地址 `max_end`。
   - `g_pmm_total_frames = (max_end + 4095) / 4096`；位图字节数 `(total_frames + 7) / 8`。
   - 位图先全部置 1（视为已用），再对每个 `type==1` 区域逐帧清 0（视为空闲）；随后把 `[0, 0x400000 + 位图字节数)` 覆盖的帧重新置 1（低端保留区 + 内核 + 位图自身占用）。
   - 统计 `g_pmm_free_frames`（0 位计数），`g_pmm_used_frames = total - free`，`g_pmm_next_hint = 0`。
3. **位图辅助**：`pmm_bit_set(frame)` / `pmm_bit_clear(frame)` / `pmm_bit_get(frame): i32`（帧号按 `>>3` 定位字节、`&7` 定位位，位掩码用 `1 << bit`，清位用 `0xFF - mask` 避免依赖 `~`/`^`）。
4. **分配/释放**：
   - `pmm_alloc_page(): u64`：自 `g_pmm_next_hint` 起线性扫描第一个空闲帧，命中则置位、`free--`/`used++`、推进 hint、返回 `frame * 4096`；扫满一圈无空闲返回 `0`。
   - `pmm_free_page(addr: u64): void`：`frame = addr / 4096`，越界忽略；仅在已占用时清位并 `free++`/`used--`。
   - `pmm_free_count(): u64`：返回 `g_pmm_free_frames`。
5. **Shell 增强**：
   - `cmd_mem`：在既有「E820 regions… / Usable RAM: …」之后追加 `PMM total frames: N`、`PMM used frames: N`、`PMM free frames: N`、`PMM free memory: N KiB`（`free_frames * 4`）。
   - 新增 `pmmtest` 命令 → `pmm_self_test()`：记录初始空闲 `f0` → 连续分配 3 页断言非零/互异/4 KiB 对齐且 `free==f0-3` → 释放 3 页断言 `free==f0` → 耗尽分配（循环 `pmm_alloc_page()` 直到返回 0，计数 `allocated`）断言 `allocated==f0` 且 `free==0` → `pmm_init()` 复位断言 `free==f0`；全过打印 `PMM self-test: OK (free=<f0>)`，任一失败打印 `PMM self-test: FAIL`。
   - `help` 文案追加 ` pmmtest`（保持现有断言子串 `Commands: help clear echo mem info halt reboot` 仍为前缀）。
6. **test.py**：`run_group` 内新增第 4 个独立镜像 `os_pmm.img` 与 Boot 4；发送 `mem\n` 断言 `PMM free frames:`、`PMM total frames:`；发送 `pmmtest\n` 断言 `PMM self-test: OK`。新增记录 `pmm_mem_stats` 与 `pmm_self_test`（C11 与 L2 各一遍，共 4 条新记录）。

## 测试计划（先于实现填写）

- 新增用例：`tests/x64_os/test.py` 增加 `x64_os/pmm_mem_stats`、`x64_os/pmm_self_test`、`x64_os_l2/pmm_mem_stats`、`x64_os_l2/pmm_self_test`（每组各 1 条 `pmm_mem_stats` + 1 条 `pmm_self_test`，共 4 条新记录）。
- 红阶段命令与预期失败：**只改 `test.py`**（先落 4 条新用例，不改 `kernel.mtm`），`.\test.ps1 -Category x64_os -NoReport`。预期：`pmmtest` 命令当前不存在（落入 `Unknown command`），COM1 无 `PMM self-test: OK`，`mem` 无 `PMM free frames:`，4 条新用例全部 FAIL；原有 10 条保持 PASS（不因新增用例回退）。

## 验收

- [x] 红阶段：只改 `test.py` 先落 4 条用例并看到失败（`.\test.ps1 -Category x64_os -NoReport` → 10 PASS / 4 FAIL；`pmmtest` 落入 `Unknown command`，无 `PMM self-test: OK`/`PMM free frames:`）
- [x] 绿阶段：`kernel.mtm` 实现后 `.\test.ps1 -Category x64_os -NoReport` 全绿（x64_os **14/14**：C11 7/7 + L2 7/7）
- [x] `.\verify.ps1` 全量通过（**386/386**，原 382 + 4）
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致（本卡不改编译器源码，预期未变）
- [x] 受控文档已 `--bump` 且本卡只升一轮（5 份各 +0.1；`doc_version.py --check` 0 error）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/plan/roadmap.md` — T-20 状态「进行中（① 已达成，② ③ 待办）」→「进行中（①② 已达成，③ 待办）」
- [x] `documents/plan/status.md` — 实测数字（全量 382→386、x64_os 10/10→14/14）+ TC-0095 摘要 + 工作区状态
- [x] `documents/03-requirements.md` — FR-30 验收「C11 与 L2 各 5 条」→「各 7 条」
- [x] `documents/07-traceability.md` — FR-30 行「后续任务 / 状态」补 T-20b（TC-0095）已落地
- [x] `documents/plan/os-kernel-plan.md` — T-20b 切片标注达成（TC-0095）

## 实际改动 / 偏离项（完成后填写）

- `tests/x64_os/kernel/kernel.mtm`：落地 PMM 位图分配器。全局 `g_pmm_bitmap: u8[2048]`（覆盖 16 MiB 内存 / 4 KiB 帧 = 4096 帧，位图 512 字节，取 2048 对齐便于后续扩展，数组下标访问）、`g_pmm_total_frames`/`g_pmm_free_frames`/`g_pmm_used_frames`/`g_pmm_next_hint: u64`。`pmm_bit_set`/`pmm_bit_clear`/`pmm_bit_get`（`>>3` 定位字节、`&7` 定位位，掩码用 8 元素查表数组 `bit_masks: u8[8]` 规避双前端变量移位差异，清位用 `not_mask` 查表）；`pmm_init`（解析 `0x5000` E820 表取 `type==1` 最大结束地址，位图先全置 1 再按可用区清 0，随后 `[0, 0x400000 + 位图字节数)` 覆盖的帧重标占用并统计）；`pmm_alloc_page`/`pmm_free_page`/`pmm_free_count`；`cmd_mem` 追加 `PMM total/used/free frames` 与 `PMM free memory`；新增 `pmmtest` 命令 → `pmm_self_test`（分配 3 页断言非零/互异/4 KiB 对齐且 free==f0-3 → 释放恢复 free==f0 → 耗尽分配断言 allocated==f0 且 free==0 → `pmm_init` 复位断言 free==f0）；`kernel_main` 接入 `pmm_init`，help 文案追加 `pmmtest`。
- `tests/x64_os/test.py`：新增第 4 个独立镜像 `os_pmm.img`（Boot 4）规避 Bochs 排他锁；新增 4 条用例 `pmm_mem_stats`/`pmm_self_test`（C11 与 L2 各一遍），断言 `PMM free frames:`/`PMM total frames:` 与 `PMM self-test: OK`。
- **偏离项 1（位图存储）**：实现要点原设计 `g_pmm_bitmap: pointer(u8)` + `dereference` 读写。实测发现 L2 自举前端对 `dereference(pointer(u8))` 赋值错误发射 8 字节 `mov qword ptr [rcx], rax`（相邻字节被清零，耗尽循环反复分配同一批帧），C11 则发射单字节 `mov byte ptr [rcx], al`。改为全局 `u8[]` 数组 + 下标访问后双前端均发射单字节 `mov byte`，逐字节一致，无需改编译器源码，符合 L1 黄区约束。
- **偏离项 2（位图尺寸）**：实现要点未明确位图字节数，落地为 `u8[2048]`（覆盖 16 MiB 恒等映射上界，位图自身占用仍计入 `[0, 0x400000 + 位图字节数)` 重标区间）。
- 受控文档 5 份各 `+0.1`：`03-requirements.md` 0.14→0.15、`07-traceability.md` 0.32→0.33、`plan/roadmap.md` 0.44→0.45、`plan/status.md` 0.105→0.106、`plan/os-kernel-plan.md` 0.2→0.3。文档站点 `documents/site/*.html` 已重新生成。
