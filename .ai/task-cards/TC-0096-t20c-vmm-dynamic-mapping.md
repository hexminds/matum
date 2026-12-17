---
card_id: TC-0096
title: T-20c ① VMM 动态映射/解映射（vmm_map_page/vmm_unmap_page + invlpg + vmmtest + Bochs #PF CR2 验收）
level: L1
status: Done
owner: funnyddq
created: 2026-12-17
related_fr: [FR-30]
related_adr: [ADR-0023]
related_task: [T-20]
---

# TC-0096 T-20c ① VMM 动态映射/解映射

## 目标

在 `tests/x64_os/` 原型内核内落地 4 级页表动态映射/解映射（VMM）：实现 `vmm_map_page(virt, phys, flags)` / `vmm_unmap_page(virt)`，在 `isr.asm` 新增 `invlpg` 的汇编封装（特权指令，双前端 inline-asm 白名单差异规避，沿用 `trigger_ud` 先例），Shell 新增 `vmmtest` 命令做「映射新虚拟页 → 写读校验（虚拟/物理一致）→ 解映射 → 访问触发 #PF 且 CR2 等于该地址」的闭环自检；配套在 `tests/x64_os/test.py` 增加 `vmmtest` 的 Bochs 验收用例，双前端（C11 + L2）各跑一组。

本轮只做 T-20c 的「动态映射/解映射 + invlpg」子切片。内核堆（`kmalloc`/`kfree`）与 `new`/`delete` 依赖 T-19d 堆钩子契约，待 T-19d ADR 落地后另开任务卡对接，不在本卡范围。

## 依据（原文引用）

- `documents/plan/os-kernel-plan.md` T-20c（原文）：「实现 4 级页表动态映射/解映射（`vmm_map_page` / `vmm_unmap_page` + `invlpg`）；实现内核堆分配器（`kmalloc`/`kfree`）对接 `T-19d` 堆钩子；内核迁移至高半核（若 `T-19e` 就绪）」；验收标准（原文）：「动态映射新虚拟页并读写成功；`unmap` 后访问触发 `T-20a` `#PF` 且 `CR2` 等于该地址；`new`/`delete` 在内核正常运作」。本卡落地前两条（动态映射读写成功 + unmap 后 #PF/CR2），第三条（`new`/`delete`）留待 T-19d。
- `documents/plan/roadmap.md` T-20（原文）：「③ 动态虚拟内存（VMM）与内核堆」。
- `documents/adr/0023-os-interrupt-and-mmio-primitives.md`（Accepted）决策：页表布局由 `loader.asm` 固定为 PML4@0x90000、PDPT@0x91000、PD@0x92000（PD[0..7] 为 8×2MiB 恒等映射 0~16 MiB，PS 位置位），CR3=0x90000；VMM 仅在此布局上按 4KiB 页动态挂接一级页表（PT），不改引导器。
- `documents/03-requirements.md` FR-30 验收标准（原文，本轮将同步用例数）：「`tests/x64_os/`（`tatum` 16→32→64 引导 + Matum 内核 + Bochs Shell 验收，C11 与 L2 各 7 条）」。

## 变更级别与理由

L1（黄区）：只改 `tests/x64_os/` 测试资产（`kernel.mtm`、`isr.asm`）与测试脚本（`test.py`），不新增语言特性、不改 IR 指令集、不改调用约定、不碰 `src/` 与 `compiler/src/` 编译器源码。`invlpg` 是特权指令，双前端 inline-asm 白名单不一致（L2 拒绝 `ud2` 已见 `trigger_ud` 先例），故封装到汇编侧由 `tatum` 汇编。另需同步受控文档（数字 / 状态），属「文档同步」，一轮 `+0.1`。

## 加载的上下文

- [x] AGENTS.md（含红区与不变量）
- [x] documents/plan/status.md（v0.106，全量 386/386，x64_os 14/14）
- [x] documents/plan/roadmap.md（T-20 行，状态「进行中（①② 已达成，③ 待办）」）
- [x] documents/plan/os-kernel-plan.md（T-20c 切片 + §5 AI 接手 SOP）
- [x] documents/03-requirements.md（FR-30）
- [x] documents/07-traceability.md（FR-30 行）
- [x] documents/process/task-card.md（模板）
- [x] tests/x64_os/boot/loader.asm（页表布局：PML4@0x90000 / PDPT@0x91000 / PD@0x92000，PD[0..7] 8×2MiB 恒等映射）
- [x] tests/x64_os/kernel/kernel.mtm（PMM、`isr_dispatch` #PF 打印 `PF cr2=`、Shell 结构）
- [x] tests/x64_os/kernel/isr.asm（`read_cr2`/`trigger_ud` 先例，特权指令汇编封装）
- [x] tests/x64_os/test.py（`pack_image`/`boot_and_drive`/`run_group`，多镜像规避排他锁）
- [x] .ai/task-cards/TC-0095-*.md（格式与 T-20b 交付参照）

## 允许改动的文件（白名单）

- `tests/x64_os/kernel/kernel.mtm`（`vmm_map_page`/`vmm_unmap_page`/`vmm_self_test` 函数、`vmmtest` 命令、`extern function invlpg_addr`、help 文案）
- `tests/x64_os/kernel/isr.asm`（新增 `invlpg_addr` 特权指令封装，`global` 导出）
- `tests/x64_os/test.py`（新增第 5 个独立镜像 `os_vmm.img` 与 Boot 5；新增 `vmm_self_test` 用例，双前端各一遍）
- `.ai/task-cards/TC-0096-*.md`（本卡）
- `.ai/sessions/SESSION-20261217-*.md`（交接记录，新建）
- 受控文档（各 `+0.1`）：`documents/03-requirements.md`、`documents/07-traceability.md`、`documents/plan/roadmap.md`、`documents/plan/status.md`、`documents/plan/os-kernel-plan.md`

## 明确禁止

- 不得修改 `src/` 编译器源码、`compiler/src/` 自举前端；不得引入新语言特性或内建。
- 不得修改 `tests/x64_os/boot/mbr.asm`、`tests/x64_os/boot/loader.asm`（引导器 / E820 写入逻辑 / 16 MiB 恒等映射与页表布局不动）。
- 不得放宽现有 x64_os 用例断言（`build_image` / `bochs_boot_long_mode` / `bochs_shell_cli` / `exception_ud` / `exception_pf` / `pmm_mem_stats` / `pmm_self_test` 期望串保持不变）。
- 不得改动 8086-rom、freestanding、os_primitives 等其他套件；不得引入第三方依赖。
- 不得自行 `git commit`（提交需用户另行授权）。
- 不实现内核堆（`kmalloc`/`kfree`）、`new`/`delete` 堆钩子或高半核迁移——这些是 T-19d / T-20c 后续子切片范围。

## 实现要点

1. **`isr.asm` 特权指令封装**：新增 `global invlpg_addr`，`invlpg_addr: invlpg [rcx] / ret`（RCX = 线性地址，`default rel` 下 `[rcx]` 即该地址，非内存间接）。命名避开 `invlpg` 助记符以防符号冲突。
2. **`vmm_map_page(virt: u64, phys: u64, flags: u64): i32`（`kernel.mtm`）**：
   - 提取四级索引：`pml4_idx=(virt>>39)&0x1FF`、`pdpt_idx=(virt>>30)&0x1FF`、`pd_idx=(virt>>21)&0x1FF`、`pt_idx=(virt>>12)&0x1FF`。
   - 固定基址 PML4=0x90000，逐级 `dereference` 读条目，`&1` 校验 Present，基址取 `&0xFFFFF000`。
   - 若 PDE 不存在：`pmm_alloc_page()` 分配一级页表帧（4KiB），逐 256 项清零，`PD[pd_idx] = pt_phys | 0x3`（Present+Write，PS 位清 0 表示 4KiB 表）；若 PDE 已存在且 PS 位（0x80）置位（2MiB 大页），返回 0（本卡不拆分大页）。
   - `PT[pt_idx] = phys | flags`，`invlpg_addr(virt)`，返回 1。
3. **`vmm_unmap_page(virt: u64): void`**：同款四级遍历；任一中间条目不存在或 PDE 为 2MiB 大页则直接返回；否则 `PT[pt_idx] = 0`，`invlpg_addr(virt)`。不释放 PT 帧（页表复用，释放留待后续）。
4. **`vmm_self_test()` + `vmmtest` 命令**：
   - `data_phys = pmm_alloc_page()`；`vmm_map_page(0x20000000, data_phys, 0x3)`。
   - 通过虚拟地址写魔数（`0x12345678`），再分别经虚拟地址与 `data_phys`（恒等映射）读回，断言二者一致且等于魔数。
   - 打印 `VMM map/verify: OK (virt=0x20000000 phys=<data_phys>)`；失败打印 `VMM map/verify: FAIL` 并返回。
   - `vmm_unmap_page(0x20000000)`；打印 `VMM unmap: OK, accessing unmapped page...`；随后 `dereference(0x20000000)=0` 触发 #PF（预期 CR2=0x20000000，随后 `isr_dispatch` 打印 `PF cr2=0x20000000` 并停机）。
   - `help` 文案在 `pmmtest` 后追加 ` vmmtest`（保持 `Commands: help clear echo mem info halt reboot` 前缀不变）。
5. **`test.py`**：`run_group` 内新增第 5 个独立镜像 `os_vmm.img` 与 Boot 5；发送 `vmmtest\n`，标记等待 `PF cr2=0x20000000`；断言 `VMM map/verify: OK` 与 `PF cr2=0x20000000` 均出现。新增记录 `vmm_self_test`（C11 与 L2 各一遍，共 2 条新记录）。

## 测试计划（先于实现填写）

- 新增用例：`tests/x64_os/test.py` 增加 `x64_os/vmm_self_test`、`x64_os_l2/vmm_self_test`（共 2 条新记录）。
- 红阶段命令与预期失败：**只改 `test.py`**（先落 2 条新用例，不改 `kernel.mtm`/`isr.asm`），`.\test.ps1 -Category x64_os -NoReport`。预期：`vmmtest` 命令当前不存在（落入 `Unknown command`），COM1 无 `VMM map/verify: OK` 也无 `PF cr2=0x20000000`，2 条新用例全部 FAIL；原有 14 条保持 PASS（不因新增用例回退）。

## 验收

- [x] 红阶段：只改 `test.py` 先落 2 条用例并看到失败（`.\test.ps1 -Category x64_os -NoReport` → 14 PASS / 2 FAIL；`vmmtest` 落入 `Unknown command`，无 `VMM map/verify: OK`/`PF cr2=0x20000000`）
- [x] 绿阶段：`kernel.mtm` + `isr.asm` 实现后 `.\test.ps1 -Category x64_os -NoReport` 全绿（x64_os **16/16**：C11 8/8 + L2 8/8）
- [x] `.\test.ps1 -NoReport` 全量通过（**389/389**，原 386 + 2（本卡 x64_os）+ 1（`2b6f913` arrays 回归），见偏离项）
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致（本卡不改编译器源码，预期未变）
- [x] 受控文档已 `--bump` 且本卡只升一轮（5 份各 +0.1；`doc_version.py --check` 0 error）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/plan/roadmap.md` — T-20 状态「进行中（①② 已达成，③ 待办）」→「进行中（①② 已达成，③ VMM 动态映射/解映射已达成（TC-0096），内核堆与高半核迁移待办）」
- [x] `documents/plan/status.md` — 实测数字（全量 386→389、x64_os 14/14→16/16）+ TC-0096 摘要 + 工作区状态
- [x] `documents/03-requirements.md` — FR-30 验收「C11 与 L2 各 7 条」→「各 8 条」
- [x] `documents/07-traceability.md` — FR-30 行「后续任务 / 状态」补 T-20c VMM（TC-0096）已落地
- [x] `documents/plan/os-kernel-plan.md` — T-20c 切片标注 VMM 子切片达成（TC-0096）、内核堆仍待 T-19d

## 实际改动 / 偏离项（完成后填写）

- **实现按计划落地**：`isr.asm` 新增 `invlpg_addr`（`invlpg [rcx]` + `ret`）；`kernel.mtm` 新增 `vmm_map_page`（四级索引提取，PDE 空缺经 `pmm_alloc_page` 分配并清零 4KiB PT、写 `present|writable`，2MiB 大页 PDE 返回 0）、`vmm_unmap_page`（PTE 清零，不释放 PT 帧）、`vmm_self_test`（映射 `0x20000000`→新页帧→魔数 `0x12345678` 虚拟/物理双向读回校验→解映射→`dereference(0x20000000)` 触发 #PF 且 CR2=0x20000000）、`vmmtest` 命令与 help 文案；`test.py` 新增第 5 个独立镜像 `os_vmm.img` + Boot 5 + `vmm_self_test`（双前端各一遍）。
- **偏离 1（全量用例数）**：验收预填「388/388（原 386 + 2）」实为 **389/389**。原因：本卡之外另有已提交的 `2b6f913 fix(compiler): 修复全局指针解引用按 8 字节发射的宽度缺陷`，同步新增 `tests/arrays/test_global_ptr.mtm` 回归用例（`arrays` 4→5），使本卡全量基线由 386 抬到 387，本卡 x64_os +2 后为 389。此偏离不改本卡白名单，仅文档数字按实测登记。
- **边界遵守**：未改 `src/` 编译器源码与 `compiler/src/` 自举前端（`2b6f913` 为另一张独立任务卡范围，非本卡）；未改 `mbr.asm`/`loader.asm` 引导器；未实现内核堆/高半核迁移；未放宽既有 x64_os 用例断言。
- **证据**：`.\test.ps1 -NoReport` 389/389（x64_os 16/16 C11 8 + L2 8、`arrays` 5/5）；`.\test.ps1 -Category x64_os -NoReport` 16/16；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致（未变）。
