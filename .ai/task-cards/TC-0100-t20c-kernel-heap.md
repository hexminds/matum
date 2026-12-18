---
card_id: TC-0100
title: T-20c ② 内核堆分配器（malloc/realloc/free 对接堆钩子 + heaptest + Bochs new/delete 验收）
level: L1
status: Abandoned
owner: funnyddq
created: 2026-12-18
related_fr: [FR-30]
related_adr: [ADR-0023, ADR-0027]
related_task: [T-20]
---

# TC-0100 T-20c ② 内核堆分配器对接堆钩子契约

## 放弃决议（2026-12-18）

用户裁定放弃本卡，理由：内核堆分配器属**内核应用层逻辑**，不在语言项目范围（[01-charter.md](../../documents/01-charter.md) §1/§3.1；[os-language-plan.md](../../documents/plan/os-language-plan.md) §1「不在范围内：内核/Shell 的应用层逻辑」）。

处置：`tests/x64_os/kernel/kernel.mtm` 与 `tests/x64_os/test.py` 已还原至 HEAD（`git restore`），临时文件 `_tmp_head_kernel.mtm` 已删除；无代码变更保留。ADR-0027 堆钩子契约本身已在 TC-0098（`tests/freestanding/`）落地验证，不受本卡放弃影响。

## 目标

在 `tests/x64_os/` 原型内核内落地内核堆分配器，对接 ADR-0027 堆钩子契约：实现未 mangled 的 `malloc`/`realloc`/`free`（基于 PMM 4 KiB 页帧的首次适配空闲链表 + 分裂），Shell 新增 `heaptest` 命令做「对齐 / 复用 / realloc 内容保留 / new-delete 闭环」自检；配套在 `tests/x64_os/test.py` 增加 `heaptest` 的 Bochs 验收用例，双前端（C11 + L2）各跑一组，验证 `new`/`delete` 在内核正常运作。

本轮只做 T-20c 的「内核堆」子切片。高半核迁移（T-20c ③）留待后续任务卡，不在本卡范围。

## 依据（原文引用）

- `documents/plan/os-kernel-plan.md` T-20c（原文）：「② 实现内核堆分配器（`kmalloc`/`kfree`）对接 `T-19d` 堆钩子；③ 内核迁移至高半核」；验收标准（原文）：「②③ `new`/`delete` 在内核正常运作」。本卡落地 ② 与 `new`/`delete` 验收；③ 高半核迁移留待后续。
- `documents/adr/0027-heap-hook-contract.md`（Accepted）：`malloc`/`realloc`/`free` 冻结为未 mangled 的运行时分配器保留符号，`new T` → `call malloc(size(T))`、`delete p` → `call free(p)`；`free(null)` 为 no-op；`realloc(null, n)` 等价 `malloc(n)`。
- `documents/03-requirements.md` FR-30 验收标准（原文，本轮将同步用例数）：「`tests/x64_os/`（…C11 与 L2 各 8 条，含 VMM 动态映射/解映射 `vmmtest` 自检）」。

## 变更级别与理由

L1（黄区）：只改 `tests/x64_os/` 测试资产（`kernel.mtm`）与测试脚本（`test.py`），不新增语言特性、不改 IR 指令集、不改调用约定、不碰 `src/` 与 `compiler/src/` 编译器源码。`malloc`/`realloc`/`free` 为堆钩子保留符号（非 mangled PUBLIC），已在 ADR-0027/T-19d 落地，本卡仅消费该契约。另需同步受控文档（数字 / 状态），属「文档同步」，一轮 `+0.1`。

## 加载的上下文

- [x] AGENTS.md（含红线与不变量）
- [x] documents/plan/status.md（v0.111，全量 398/398，x64_os 16/16）
- [x] documents/plan/roadmap.md（T-20 行，状态「进行中（①② 已达成；③ VMM 已达成，内核堆与高半核迁移待办）」）
- [x] documents/plan/os-kernel-plan.md（T-20c 切片 + §5 AI 接手 SOP）
- [x] documents/03-requirements.md（FR-30）
- [x] documents/07-traceability.md（FR-30 行）
- [x] documents/adr/0027-heap-hook-contract.md（堆钩子签名与语义）
- [x] tests/x64_os/kernel/kernel.mtm（PMM `pmm_alloc_page`、Shell 结构、`isr_dispatch`）
- [x] tests/x64_os/test.py（`pack_image`/`boot_and_drive`/`run_group`，多镜像规避排他锁）
- [x] tests/freestanding/test.py（堆钩子正例：`function malloc(size: usize): pointer(byte)` 签名与 `new Box(7)`/`delete b` 接线参照）
- [x] .ai/task-cards/TC-0096-*.md（格式与 T-20c ① 交付参照）

## 允许改动的文件（白名单）

- `tests/x64_os/kernel/kernel.mtm`（`malloc`/`realloc`/`free`/`heap_self_test` 函数、`KBox` 类、`heaptest` 命令、help 文案）
- `tests/x64_os/test.py`（新增第 6 个独立镜像 `os_heap.img` 与 Boot 6；新增 `heap_self_test` 用例，双前端各一遍）
- `.ai/task-cards/TC-0100-*.md`（本卡）
- `.ai/sessions/SESSION-20261218-*.md`（交接记录，新建）
- 受控文档（各 `+0.1`）：`documents/03-requirements.md`、`documents/07-traceability.md`、`documents/plan/roadmap.md`、`documents/plan/status.md`、`documents/plan/os-kernel-plan.md`

## 明确禁止

- 不得修改 `src/` 编译器源码、`compiler/src/` 自举前端；不得引入新语言特性或内建。
- 不得修改 `tests/x64_os/boot/mbr.asm`、`tests/x64_os/boot/loader.asm`、`tests/x64_os/kernel/isr.asm`（引导器 / 页表布局 / 汇编胶水不动）。
- 不得放宽现有 x64_os 用例断言（`build_image` / `bochs_boot_long_mode` / `bochs_shell_cli` / `exception_ud` / `exception_pf` / `pmm_mem_stats` / `pmm_self_test` / `vmm_self_test` 期望串保持不变）。
- 不得改动 8086-rom、freestanding、os_primitives 等其他套件；不得引入第三方依赖。
- 不得自行 `git commit`（提交需用户另行授权）。
- 不实现高半核迁移（T-20c ③）、不做块合并（coalescing）或页释放——这些超出本卡范围。

## 实现要点

1. **堆布局（`kernel.mtm`）**：每个堆块携带 16 字节头（两个 `u64` 字）：`word[0]` = 块总长（16 的倍数）`|` 使用标志（bit0），`word[1]` = 空闲链表 next 指针（0 = 无）。空闲链表头存于全局 `g_heap_free: u64`。首次适配 + 分裂（余量 ≥ 32 字节才分裂）；不做合并、不回收整页（内核堆常驻，PMM 已覆盖耗尽路径）。
2. **`malloc(size: usize): pointer(byte)`**：`payload = (size + 15) & ~15`、`required = payload + 16`；`required > 4096` 返回 `null`。遍历空闲链表取首个 `total >= required` 的块，摘链后若 `total - required >= 32` 则分裂并回链余块，写回头并返回 `cur + 16`；链表空则 `pmm_alloc_page()` 取 4 KiB 新页整体入链后重试，`pmm_alloc_page` 返回 0（耗尽）时返回 `null`。
3. **`realloc(p: pointer(byte), new_size: usize): pointer(byte)`**：`p == null` → `malloc(new_size)`；`new_size == 0` → `free(p)` + 返回 `null`；否则 `malloc(new_size)` 后按 8 字节字拷贝 `min(old_payload, new_payload)` 字节、`free(p)`、返回新指针。
4. **`free(p: pointer(byte)): void`**：`p == null` 直接返回（no-op）；否则清使用标志、头 `next = g_heap_free`、`g_heap_free = 头地址`（LIFO 入链）。
5. **`heap_self_test()` + `heaptest` 命令**：分配 `64/128/256` 三块（非空/两两不同/16 字节对齐）；经 `pointer(u64)` 写读魔数；`free(a)` 后 `malloc(64)` LIFO 复用同一地址；`realloc(b, 256)` 内容保留；`new KBox`（`#[layout(C)] class KBox { a: u64; b: u64; }`）写读字段后 `delete`；`free(null)` no-op 与 `realloc(null, 32)` 边界。全部通过打印 `Heap self-test: OK`，否则 `Heap self-test: FAIL`。`help` 文案在 `vmmtest` 后追加 ` heaptest`。
6. **`test.py`**：`run_group` 内新增第 6 个独立镜像 `os_heap.img` 与 Boot 6；发送 `heaptest\n`，断言 `Heap self-test: OK`。新增记录 `heap_self_test`（C11 与 L2 各一遍，共 2 条新记录）。

## 测试计划（先于实现填写）

- 新增用例：`tests/x64_os/test.py` 增加 `x64_os/heap_self_test`、`x64_os_l2/heap_self_test`（共 2 条新记录）。
- 红阶段命令与预期失败：**只改 `test.py`**（先落 2 条新用例，不改 `kernel.mtm`），`.\test.ps1 -Category x64_os -NoReport`。预期：`heaptest` 命令当前不存在（落入 `Unknown command`），COM1 无 `Heap self-test: OK`，2 条新用例全部 FAIL；原有 16 条保持 PASS（不因新增用例回退）。

## 验收

- [ ] 红阶段：只改 `test.py` 先落 2 条用例并看到失败（`.\test.ps1 -Category x64_os -NoReport` → 16 PASS / 2 FAIL；`heaptest` 落入 `Unknown command`，无 `Heap self-test: OK`）
- [ ] 绿阶段：`kernel.mtm` 实现后 `.\test.ps1 -Category x64_os -NoReport` 全绿（x64_os **18/18**：C11 9/9 + L2 9/9）
- [ ] 双前端固定点：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块 SHA256 一致
- [ ] 全量门禁：`.\verify.ps1` 全绿（文档门禁 + 构建 + 测试）
