---
title: ADR-0021 Windows x64 剥离 CRT 静态库依赖并接入 Tatum 工具链
adr_id: ADR-0021
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-15
source_of_truth: false
---

# ADR-0021 Windows x64 剥离 CRT 静态库依赖并接入 Tatum 工具链

## 状态

Accepted（2026-12-15，用户批准后进入分阶段实施：阶段 1 剥离 CRT 依赖，阶段 2 接入 `tatum` + `tatum-link`）。

## 背景

`tatum`（截至 `619f140` / TC-367）已支持 `--syntax=masm -f win64` 将 `matum/bootstrap/stage1.asm` 直接汇编为 COFF64 目标文件，并提供 `tatum-link` 链接器。
但 `matum` 当前在 Windows x64 侧仍依赖 MSVC 静态 CRT（`libcmt.lib`、`libvcruntime.lib`、`oldnames.lib`）：
- 入口依赖 `libcmt` 的 `mainCRTStartup`（只导出 `PUBLIC main`）；
- 命令行参数依赖 `__argc` / `__argv`；
- I/O 原语与自举运行时依赖 `_write`、`_read`、`_setmode`、`printf`、`putchar`、`getchar`。

`tatum-link` 不解析 MSVC 静态 CRT 内部初始化段与大量 CRT 符号，因此自举产物必须先摆脱对 `libcmt.lib` 的依赖，改为仅依赖 `kernel32.dll`。

## 约束

- 遵守 I-04：目标代码仍经外部汇编器与链接器生成（不自研 PE 写出）。
- 遵守 I-05：自举 `stage1.asm` 与 `stage2.asm` 的 SHA256 必须逐字节一致。
- 遵守 I-12：外部工具调用只存在于 `src/platform/**`。
- 阶段 1 改动不得破坏现有 `ml64` + `link` 全量 270 条测试（含依赖 CRT `printf`/`malloc` 的通用测试）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 让 `tatum-link` 兼容完整 `libcmt.lib` | `matum` 零改动 | 工作量巨大，且把 `tatum-link` 绑死在 MSVC 内部 CRT 实现细节 | 否决 |
| B 在 `matum` 剥离自举链与 I/O 原语的 CRT 依赖，改用 `kernel32.dll`；同时保留 `PUBLIC main` 兼容原有 `link` | 自举链零 CRT 依赖，可被 `tatum-link -l kernel32` 链接；现有 270 条测试（含浮点/堆）在 `ml64`+`link` 下无损通过 | 自举固定点 SHA256 会随运行时汇编更新而变化一次 | **采纳** |

## 决策

1. **双入口兼容**：`backend_masm.c` 与 `matumc.mtm` 同时导出 `PUBLIC main` 与 `PUBLIC matum_start`（`matum_start` 调用 `main` 后调 `ExitProcess(eax)`）。默认 `link` 走 `mainCRTStartup`，无 CRT 链接（`/nodefaultlib /entry:matum_start` 或 `tatum-link -e matum_start`）走 `matum_start`。
2. **命令行与 I/O 迁至 `kernel32.dll`**：
   - `read_file_arg` 改用 `GetCommandLineA` 解析第一个参数，移除 `__argc`/`__argv`；
   - `masm_os_write`/`masm_os_read` 与 `matumc.mtm` 运行时例程（`print_str`/`print_chars`/`print_int`/`println`/`print`）改用 `GetStdHandle` + `WriteFile`/`ReadFile`（及自带十进制整数格式化），移除 `_write`/`_read`/`_setmode`/`printf`/`putchar`/`getchar`。
3. **分阶段接入**：
   - **阶段 1（TC-0038 / TC-0039）**：完成上述 CRT 剥离，先用 `ml64` + `link /nodefaultlib /entry:matum_start kernel32.lib` 验证自举固定点与全量测试；
   - **阶段 2（TC-0040）**：在 `src/platform/windows/` 与 `bootstrap.ps1` 接入 `tatum` + `tatum-link`。

## 后果

- **正面**：自举链彻底摆脱 MSVC CRT 静态库；`stage1.asm` 仅导入 `kernel32.dll`（`CreateFileA`/`ReadFile`/`WriteFile`/`CloseHandle`/`GetStdHandle`/`GetCommandLineA`/`ExitProcess`）。
- **负面**：修改 `matumc.mtm` 会使固定点 SHA256 更新为新值（仍满足 `stage1.asm == stage2.asm`）。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-04 外部汇编链接 | 是 | 仍经外部汇编器与链接器，仅新增无 CRT 链接路径 |
| I-05 输出确定性 | 是 | 固定点值更新，仍要求 `stage1 == stage2` |
| I-12 平台隔离 | 是 | 工具链调用仍在 `src/platform/**` |

## 关联

- 前置：ADR-0004、ADR-0006
- 任务卡：TC-0038、TC-0039、TC-0040
