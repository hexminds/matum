---
card: TC-0007
title: 用 MSYS2 的 GNU as 校验 GAS 后端的生成物
level: L1
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-15T16:14:00+08:00
related_requirements: [FR-20, NFR-03]
related_adr: [ADR-0007]
related_risks: [RISK-02]
---

# TC-0007 用 GNU as 校验 GAS 后端的生成物

## 背景

`plan/status.md` §5 里 GAS 那一行一直写「**本机不可能取证**」：全部套件在 Windows + MASM 上跑，`backend_gas.c` 只参与编译；`wsl.exe` 在安全策略的 Program Blacklist，本机也没有 `gcc`/`as`。GAP-01 因此一直挂着。

2026-11-15 用户装上 MSYS2（`<MSYS2>\usr\bin\as.exe`，binutils 2.47）。这不能解决「Linux 运行时」，但能解决另一半：**生成物到底能不能被真实的 GNU 汇编器接受**。这一半此前完全空白——`backend_gas.c` 从没被任何工具检验过。

## 目标

1. 用 linux 平台源码编出一个只用来 `-S` 的临时编译器（`platform_codegen_target()` 在 Windows 上固定返回 MASM，正常构建永不产出 `.s`）。
2. 把它的产物逐个交给 GNU `as`，记录汇编失败数。
3. 明确划出这条检验**做不到**什么，写进文档，避免下一个会话把它当成「GAS 已验证可用」。

## 范围（白名单）

- 文档：`plan/status.md` §5/§7、`plan/risks.md` RISK-02、`07-traceability.md`（FR-20 / NFR-03 / GAP-01）、`09-operations.md` §4.1
- `.ai/`：本卡、索引、会话记录
- 临时脚本：`tests/_test_tmp/gascheck/run.ps1`（gitignored，**不入库**）

不允许改动：`src/` 下任何文件、`CMakeLists.txt`、任何套件与用例。**本卡不新增构建目标，也不加 CLI 开关**——为一次性取证改生产构建不值得。

## 验收标准

| # | 判据 | 检查方式 | 结果 |
| --- | --- | --- | --- |
| G1 | 能编出产出 `.s` 的临时编译器 | `cl` 编 linux 平台源码 → `tests/_test_tmp/gascheck/matumc_gas.exe` 存在且 `-S` 正常 | **通过**（excl. `src\string\string_design`，它不在 CMake 源码表里） |
| G2 | 全部可编译用例的产物被 `as` 接受 | 149 个 `.mtm` 逐个 `-S` → `as` | **通过**：113 个产出 `.s` 且 **0 个汇编失败** |
| G3 | 未产出 `.s` 的用例有可核对的原因 | 对 36 个失败逐个核对套件声明 | **通过**：31 个 `compile_error` + 2 个辅助模块（`cycle_a/b`）+ 1 个缺 `-L` 的 `libpath` 用例 + 2 个无套件引用的遗留文件 |
| G4 | 链接/运行的缺口有实证，不靠推断 | 直接 `ld` 链接一个 `.o`，看报错 | **通过**：`undefined reference to malloc/free/realloc/memcpy/memmove/memset/memcmp`（libc 符号，SysV 传参）；MSYS2 `ld` 只支持 `i386pep/i386pe` |
| G5 | 文档状态与证据一致 | 四条文档门禁 + 抽查 §5 表述 | **通过**（0/0/0/0） |

## 计划

1. 探测 MSYS2 位置与 `as` 版本、`ld` 支持的 emulation。
2. 写临时脚本：cl 编 linux 平台版 → 逐用例 `-S` → `as` → 统计。
3. 对未产出 `.s` 的 36 个做分类核对（读各套件 `test.ps1` 的 `Type`）。
4. 用 `ld` 试链接，把「缺什么」写成实际报错而不是猜测。
5. 更新四处文档 + 本卡。

## 实际结果

| 项 | 值 |
| --- | --- |
| 汇编器 | GNU as (binutils) 2.47.20260726，configured for `x86_64-pc-cygwin` |
| 扫描用例 | 149 个 `.mtm`（`tests/**`，排除 `_test_tmp`） |
| 产出 `.s` 并汇编通过 | **113** |
| 汇编失败 | **0** |
| 未产出 `.s` | 36（分类见 G3） |
| 发射器用到的伪指令 | `.byte .long .quad .zero .section .text .data .bss .globl .intel_syntax` |

## 偏离项与边界

偏离 1（不入库）：按计划只做临时脚本。代价是这条检查不能一键复跑——`09-operations.md` §4.1 记了完整命令，但**没有** `tools/` 入口。若要长期化，需要另开卡新增 `tools/gascheck.ps1`。

偏离 2（cygwin 目标 ≠ ELF 目标）：`as` 是 PE/COFF 目标的 binutils，ELF 专有的重定位、`.cfi_*`、`@PLT` 形式没被覆盖。当前发射器只用双方言通用伪指令，风险低但**不等于零**；文档必须写清这是「语法级」证据。

边界（不构成证据的部分）：**链接与运行仍然零证据**。产物按 SysV 调 Linux libc，MSYS2 没有 ELF 仿真、Windows CRT 没有 `write`/`read`，`wsl.exe` 仍被黑名单拒绝。GAP-01 只能部分降级，不能关闭。

## 收口

- 状态：`Done`（2026-11-15T16:26:00+08:00）
- 验证：G1–G5 全过；`as` 0 失败；`ld` 报 libc 未定义符号（证明缺的是 libc/crt 而不是汇编）
- 未提交：文档改动随 TC-0004/0005/0006 一起留在工作区（RISK-10）
