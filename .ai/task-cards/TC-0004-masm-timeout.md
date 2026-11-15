---
card: TC-0004
title: 消除编译与测试链路的无超时挂起（BUG-009）
level: L2
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-15T14:58:00+08:00
related_requirements: [NFR-04, FR-27]
related_adr: [ADR-0006, ADR-0009]
related_risks: [RISK-15, RISK-08]
---

# TC-0004 消除编译与测试链路的无超时挂起

## 背景

2026-11-15T14:36 用 Release 产物跑 `.\test.ps1`，在 `datatypes/test_integer_cast` 处僵死 16 分钟：`matumc` CPU 仅 0.02 秒，子进程 `cmd` 卡在 `build.bat` 的 `call vcvars64.bat`，中间目录只有 `build.bat` 没有 `obj`。同套件前 4 个用例 PASS，说明是间歇性。

两个缺陷叠加：

1. **冗余的外部批处理往返**：`write_batch()` 每编译一个文件都重新 `call vcvars64.bat`。但 matumc 自己就是通过 `VCINSTALLDIR` 找到这个脚本的——说明进程已经在配好的环境里，`ml64`/`link` 早就在 `PATH` 上。这次调用纯属多余，而它正是本环境唯一的挂起点。
2. **全链路无超时**：`test_runner.ps1` 用 `Start-Process -Wait` 与 `& $Compiler` 死等；`win_masm.c` 用 `system()` 死等。任一处挂住，整套测试就此僵死——不 PASS 也不 FAIL。

## 目标

1. `PATH` 上已有 `ml64.exe`、`link.exe` 且 `LIB` 非空时，**不再** `call vcvars64.bat`。
2. 外部命令调用一律带超时；超时视为失败并打印明确原因，不再无限等待。
3. 不改变任何编译产物与既有 129 个用例的期望结果。

## 范围（白名单）

允许改动：

- `src/platform/windows/win_masm.c`
- `tests/scripts/test_runner.ps1`
- `tests/bootstrap/test.ps1`（执行中扩充，见偏离项 2）

不允许改动：`matumc.mtm`、`src/ir/`、`src/codegen.c`、`src/backend/x64_*`、`CMakeLists.txt`、既有用例文件。

## 验收标准

| # | 判据 | 检查方式 | 结果 |
| --- | --- | --- | --- |
| A1 | 环境中已有 `ml64`/`link` 时，生成的 `build.bat` 不含 `call "...vcvars64.bat"` | `--verbose` 输出 `asm: ml64/link found in PATH, skipping vcvars64.bat` | **通过** |
| A2 | 超时能触发且报错明确 | `MATUM_MASM_TIMEOUT_MS=1` 编译任一 `.mtm` → 打印 `timed out`，退出码非 0，**不挂住** | **通过**（46 ms 内结束，`ml64/link exceeded 1 ms and was terminated`） |
| A3 | 无回归：既有用例全通过 | `.\test.ps1` | **通过**（Release 产物 129/129） |
| A4 | 测试运行器不再无限等待 | `run` 与 `run_input` 都带 `WaitForExit(ms)` + `Kill()`，超时标 `[TIMEOUT after Ns]` | **通过**（2026-11-15T15:34 由 TC-0005 补现场取证：死循环用例 `limits/test_runaway` 在 2 秒被杀并判 PASS） |
| A5 | 文档门禁仍全绿 | 四项门禁 | **通过** |

补充判据（计划外、更硬的证据）：

| 判据 | 结果 |
| --- | --- |
| 改动不触及代码生成 | 固定点 SHA256 与改动前**完全一致**（`7300B963…ADA944`，两次均为 1 422 142 字节） |

## DoR 自查

- [x] 缺陷已复现并取证（`.ai/bug-log.md` BUG-009）
- [x] 根因可定位（`write_batch` 的 vcvars 调用 + 两处无超时等待）
- [x] 影响面明确（仅两个文件）
- [x] 判据可自动判定（A1/A2/A5 均为命令级断言）

## 计划

1. `win_masm.c` 新增 `tool_on_path()`（遍历 `PATH`，不搜当前目录）与 `run_with_timeout()`（`CreateProcess` + `WaitForSingleObject`）。
2. `write_batch()` 的 `vcvars` 参数允许为空；为空时跳过 `call`。
3. `masm_assemble_link()` 先探测 `ml64.exe`/`link.exe`/`LIB`，齐备则跳过 `find_vcvars()`。
4. `find_vcvars()` 内的 `system()` 也换成超时版（vswhere 探测，20 s）。
5. `test_runner.ps1` 的编译与运行加超时，超时判 `FAIL` + `TIMEOUT`。
6. 验证 A1–A5，同步 `bug-log` / `risks` / `09-operations` / `plan/status`。

## 需要同步的文档

- [x] `.ai/bug-log.md` BUG-009 → `Fixed`；BUG-004 → `Degraded`
- [x] `documents/plan/risks.md` RISK-15 → `已缓解`（高→中）；RISK-10 补 TC-0004 这批改动
- [x] `documents/plan/status.md` §1/§2/§3/§5/§6/§7 全面更新（Release 产物 129/129）
- [x] `documents/09-operations.md` §4 坑表：超时两条、清理不中断、119 vs 129 口径
- [x] `documents/07-traceability.md` FR-23 补「stage1.exe 前置条件」（0.1 → 0.2）

## 实际改动 / 偏离项

偏离 1（判据措辞）：A1 计划写 `asm: using tools from PATH (skip vcvars)`，实际输出为 `asm: ml64/link found in PATH, skipping vcvars64.bat`——把工具名写进日志更利于排查，判据按实际输出修正。

偏离 2（扩充白名单）：原定只改 `test_runner.ps1`，执行中发现 `tests/bootstrap/test.ps1` 的 6 处 `Remove-Item` 同样会在删除配额耗尽时抛异常并**中断整个全量测试**（实测断在 `stage1_int_wrap_s1.asm`）。清理动作与 A4 的目标是同一件事，因此纳入本卡，未新开卡。

偏离 3（编译侧超时归属）：A4 原本要求「编译与运行都带超时」。实现上编译侧的超时由编译器内部保证（`win_masm.c` 的 `run_with_timeout`，A2 已验证），运行器侧的 `& $Compiler` 因此也有界，未再为其单独包一层超时。运行器只负责给**被测程序**加超时。

偏离 4（新发现，已修）：`system()` 换成 `CreateProcess` 后编译直接失败（退出码 -1）。原因是 `call` 是 cmd 内置命令，`CreateProcess` 不会像 `system()` 那样自动套 `cmd /c`。两处命令行都改为 `cmd.exe /c call "..."`。这条是验证抓出来的，不是推理出来的。

## 收口

- 状态：`Done`（2026-11-15T15:15:00+08:00）
- 验证：Release 产物全量 **129/129 / 0 失败 / 15 套件**；固定点两次 SHA256 一致；四项文档门禁全绿
- 未提交：本卡改动与 T-05 一起留在工作区（RISK-10）
