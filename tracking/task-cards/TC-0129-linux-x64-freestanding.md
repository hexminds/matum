---
card_id: TC-0129
title: Linux C11 前端生成 x64-freestanding ELF64 目标
level: L3
status: Done
owner: funnyddq
created: 2026-12-23
related_fr: [FR-20, FR-30]
related_adr: [ADR-0040]
related_task: [T-06]
---

# TC-0129 Linux C11 前端生成 x64-freestanding ELF64 目标

## 目标

在 Linux 主机上使用 C11 前端编译 x64 程序。Linux 后端统一发射 Tatum 原生 `#` 宏方言，不使用 NASM `%` 前端；普通 Linux 用户态目标保留既有运行语义，`--target=x64-freestanding` 则由平台层调用 Tatum 生成无 Linux syscall/runtime 胶水的 SysV AMD64 ELF64 relocatable object。Windows MASM/COFF64、L1/L2 自举前端、macOS/Mach-O 均不在本卡范围。

## 依据（原文引用）

- FR-20 原约束：「**GAS/Linux 不支持**（2026-11-17 使用者决定）」。本卡按 ADR-0040 解除该范围限制；最终验收范围见本卡与 `03-requirements.md` FR-20。
- NFR-03：「跨平台」
- 设计章节：`01-charter.md` §3.2/§4；`06-low-level-design.md` §7；`docs/adr/0040-linux-x64-freestanding.md`
- ADR：ADR-0040（已 Accepted；SysV AMD64 当前语言类型范围已实现并定向验证）

## 变更级别与理由

L3：解除 Linux/GAS 不交付的范围边界，并明确目标 ABI 与产物格式；同时将 P-01/NFR-01 的确定性范围限定为同一目标平台。I-05 自举固定点不变。

## 加载的上下文

- [x] `AGENTS.md`
- [x] `docs/01-charter.md`
- [x] `docs/03-requirements.md`
- [x] `docs/06-low-level-design.md`
- [x] `docs/adr/0022-x64-freestanding-target.md`
- [x] `/home/neo/src/hexminds/tatum/docs/design-frontends.md`

## DoR 检查表

- 任务卡：TC-0129；级别：L3；关联：FR-20 / NFR-01 / NFR-03 / ADR-0040 / T-06
- 确认人：用户（本会话明确批准 ADR-0040；后续确认覆盖 extern struct 按值参数互操作）；日期：2026-12-23；结论：实现 SysV AMD64 当前语言类型 ABI；extern struct 返回仍受现有 IR 前端限制
- [x] 1 任务卡 Confirmed，白名单与禁止项已填
- [x] 2 FR-20 当前验收/限制原文已引用
- [x] 3 变更级别 L3，ADR 必需
- [x] 4 ADR-0040 已 Accepted
- [x] 5 加载上下文不超过 6 份
- [x] 6 红用例与命令已列出
- [x] 7 固定点受影响面已评估；实施后运行 `./bootstrap.sh --mode l1`
- [x] 8 Linux CMake 构建可成功；文档门禁可运行但基线有 2 个既存断链；本机 Tatum 原生 `#macro`/ELF64 冒烟通过
- [x] 9 用户已明确批准本 ADR 与任务范围

## 允许改动的文件（白名单）

- `src/backend/backend_gas.c`
- `src/backend/x64_ir.c`
- `src/platform/linux/platform_linux.c`
- `src/platform/linux/linux_asm.c`
- `src/platform/linux/linux_asm.h`
- `src/main.c`
- `tests/freestanding/test_linux.py`（新增）
- `tests/freestanding/meta.json`
- `docs/00-index.md`
- `docs/01-charter.md`
- `docs/03-requirements.md`
- `docs/04-tech-selection.md`
- `docs/05-high-level-design.md`
- `docs/06-low-level-design.md`
- `docs/07-traceability.md`
- `docs/09-operations.md`
- `docs/adr/README.md`
- `docs/adr/0040-linux-x64-freestanding.md`
- `docs/plan/roadmap.md`
- `docs/plan/risks.md`
- `docs/plan/status.md`
- `.ai/task-cards/README.md`
- `.ai/task-cards/TC-0129-linux-x64-freestanding.md`

## 明确禁止

- 不修改 `compiler/src/`、`matumc.mtm`、`matumc_linux.mtm`、`bootstrap/` 自举前端或其语义。
- 不修改 `src/ir/`、I-05 固定点契约、Windows MASM/COFF64 行为或 8086-rom。
- 不改普通 Linux 用户态程序的运行语义；只将其 Linux 汇编文本/汇编器前端迁移为 Tatum 原生方言。
- 不实现 macOS/Mach-O，不把 Linux C11 后端变化扩展到 L2 自举前端。
- 不修改任务白名单外文件，不修复本次基线中已存在的无关文档链接错误。

## 实现要点

- Linux C11 x64 后端（普通与 freestanding）发射 Tatum 原生语法与 hygienic `#macro`；Windows MASM 与 L1/L2 自举输出保持不变。
- Linux 普通目标与 freestanding 目标均经平台层调用 `tatum --syntax=tatum`；freestanding 对象使用 `-f elf64`，不调用 `--syntax=nasm`。
- `-S` 不调用外部工具；freestanding 不发射 syscall、libc、`matum_start` 或宿主运行时 glue。
- 使用 SysV AMD64 ABI；不发射 syscall、libc、`matum_start` 或宿主运行时 glue。
- 显式诊断 Tatum 缺失或汇编失败，不静默回退到其他对象格式。
- 按 ADR-0040 将确定性定义为同一目标平台内逐字节相同；I-05 固定点不变。

## 测试计划（先于实现填写）

- 新增用例：`linux_no_host_glue`（freestanding 汇编无宿主符号且入口导出）；`linux_elf64_object`（Tatum 生成 ELF64 x86-64 relocatable object）；`linux_missing_tatum`（缺失工具时报显式错误）；`linux_deterministic_assembly`（同目标重复编译汇编逐字节一致）；`linux_native_tatum_assembly` 与 `linux_ordinary_target_behavior`（普通 Linux 路径使用原生语法且运行输出不变）；`linux_sysv_abi_interop`（GCC C 驱动覆盖标量、SSE、聚合值、String、栈回退、extern struct 参数及 class self 指针）。
- 红阶段命令：`PATH="<Tatum bin>:$PATH" MATUM_COMPILER=build/matumc python tests/freestanding/test_linux.py`；实现前 freestanding 对象组装因 Linux 平台入口明确未实现而失败。
- 绿阶段命令：同上；另运行 `./bootstrap.sh --mode l1` 验证 Linux 自举固定点（若 Tatum 可用）。

## 验收

- [x] ADR-0040 已获批准并转为 `Accepted`，本卡已人工确认
- [x] 红阶段：先写用例并看到预期失败（freestanding 入口未实现、native 方言检查失败）
- [x] 绿阶段：Linux freestanding 与普通目标回归用例通过；SysV C ABI 互操作通过
- [x] `cmake --build build` 成功（存在 `gp32`/`gp64` 未定义静态声明警告）
- [x] `./bootstrap.sh --mode l1` 固定点通过（stage1/stage2 SHA256 一致）
- [ ] `python tools/check_docs.py` 0 error（实跑仍有 2 条已知基线断链：ADR-0028 与 status.md；未扩展范围修复）
- [x] `python3 tools/doc_version.py --check` 通过；`python3 tools/gen_docs_site.py --check` 通过
- [ ] `verify.ps1` 未能运行：当前环境无 `pwsh`；且文档门禁仍报告上述 2 条基线断链
- [x] 受控文档已按流程升版；追踪矩阵和风险登记同步
- [x] 提示音：attention（文档门禁仍有 2 条已知基线断链）

## 需要同步的文档

- [x] `01-charter.md`：Linux 支持范围与 P-01 同目标限定
- [x] `03-requirements.md`：FR-13/20/30、NFR-01/03 验收范围
- [x] `04-tech-selection.md`、`05-high-level-design.md`、`06-low-level-design.md`
- [x] `07-traceability.md`、`09-operations.md`、`plan/roadmap.md`、`plan/risks.md`、`plan/status.md`
- [x] ADR 索引与本卡登记

## 实际改动 / 偏离项（完成后填写）

实施完成：Linux C11 普通目标与 freestanding ELF64 均使用 Tatum 原生语法；freestanding 使用 SysV AMD64。后端对当前语言类型实现 INTEGER/SSE 聚合分类、寄存器原子分配与整体栈回退、直接聚合返回与 memory/sret。`tests/freestanding/test_linux.py` 的 GCC C 互操作覆盖含 extern struct 参数及方法 self 指针；审查确认 `irgen` 原已支持 extern struct 参数，无需改 `src/ir/`。extern struct 按值返回仍被 IR 前端拒绝，作为已知限制记录，未纳入用户确认的参数互操作范围。Windows MASM、自举前端与 macOS 均未扩展。
