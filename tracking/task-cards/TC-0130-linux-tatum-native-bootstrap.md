---
card_id: TC-0130
title: Linux L1/L2 自举默认使用 Tatum 原生语法
level: L2
status: Done
owner: funnyddq
created: 2026-12-23
related_fr: [FR-23]
related_adr: [ADR-0041]
---

# TC-0130 Linux L1/L2 自举默认使用 Tatum 原生语法

## 目标

Linux 自举使用 GCC 构建 C11 stage0，并在 L1/L2 阶段默认通过 Tatum 原生语法生成 ELF64 目标；保留现有 NASM 兼容发射路径并允许显式选择。Windows MSVC/Tatum 自举保持不变，TC-0129 不在本卡范围。

## 基线

- 命令：`./bootstrap.sh --mode all`
- 实测：当前 Linux GCC 构建成功；NASM 兼容 Tatum 路径下 L1 与 L2 固定点均通过。

## 允许改动的文件

- `bootstrap.sh`
- `matumc_linux.mtm`
- `compiler/src/main.mtm`
- `compiler/src/codegen_x64.mtm`
- `tests/bootstrap_linux/test.py`（新增）
- `docs/00-index.md`
- `docs/03-requirements.md`
- `docs/05-high-level-design.md`
- `docs/06-low-level-design.md`
- `docs/07-traceability.md`
- `docs/09-operations.md`
- `docs/adr/README.md`
- `docs/adr/0041-linux-tatum-native-bootstrap.md`（新增）
- `docs/plan/status.md`
- `.ai/task-cards/README.md`
- `.ai/task-cards/TC-0130-linux-tatum-native-bootstrap.md`

## 明确禁止

- 不修改 Windows 的 `bootstrap.ps1`、Windows Tatum/MASM 路径或 MSVC 路径。
- 不修改 TC-0129 或其文件范围，包括 Linux C11 x64 ABI 与 freestanding 后端。
- 不删除 Linux 现有 NASM 兼容发射实现。

## 验收

- GCC 构建并运行 `./bootstrap.sh --mode all` 时，L1 与 L2 均默认使用 `tatum --syntax=tatum`，固定点检查通过。
- 显式选择 NASM 兼容模式时，既有 L1/L2 发射与 `tatum --syntax=nasm` 路径仍可完成固定点。
- Linux native 输出不含 NASM `%` 预处理语法或 `default rel`，Tatum 原生汇编器能生成 ELF64 并由 `tatum-link` 链接。
- `bootstrap.ps1`、Windows MSVC/Tatum 行为与 TC-0129 文件均未改动。
- 文档门禁、版本锁及 `git diff --check` 通过。

## 实际改动 / 偏离项

- Linux 默认 native 语法与 NASM 兼容发射均保留；L1/L2 固定点由 `tests/bootstrap_linux/test.py` 端到端复验。
- 最新集成测试退出码为 0；native 与 NASM 兼容路径都通过。文档版本锁与 `git diff --check` 通过。
- `check_docs.py` 仍报告 ADR-0028 与 `plan/status.md` 中两条原有断链；未扩大范围修复。Linux 全量运行套件与 macOS 验证未执行。
- Windows 自举文件、TC-0129 的实现文件均未修改。

- `2026-12-24`：TC-0130 收口为 Done——`check_docs.py` 0 error/0 warning（此前登记的两条既有断链已消失），`doc_version.py --check` 0 error，`gen_docs_site.py --check` 0 error（已重新生成站点消除过期 HTML），`git diff --check` 通过。Linux 全量语言套件与 macOS 验证仍未执行（本卡验收范围外，保留偏离记录）。
