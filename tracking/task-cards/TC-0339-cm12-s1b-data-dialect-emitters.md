---
id: TC-0339
title: CM-12 S1b：L2 数据段方言发射助手（直出 Tatum/NASM db/dq/times/resb）
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T23:25:00+08:00
adr: ADR-0072
whitelist:
  - compiler/src/codegen_target.mtm
  - compiler/src/codegen_data.mtm
  - docs/plan/compiler-maturity-plan.md
  - .ai/task-cards/TC-0339-cm12-s1b-data-dialect-emitters.md
  - .ai/sessions/SESSION-20261231-50.md
---

# TC-0339 — CM-12 S1b：L2 数据段方言发射助手（直出 Tatum/NASM `db`/`dq`/`times`/`resb`）

## 1. 五要素设计方案

1. **改动点与文件**：
   - `compiler/src/codegen_target.mtm`：新增 5 个数据段方言发射助手：
     - `emit_db_prefix(ab, is_posix)`（`: db ` vs ` DB `）
     - `emit_dq_prefix(ab, is_posix)`（`: dq ` vs ` DQ `）
     - `emit_dq_cont_prefix(ab, is_posix)`（`    dq ` vs ` DQ `）
     - `emit_dup_zero(ab, count, is_posix)`（`: times N db 0\n` vs ` DB N DUP(0)\n`）
     - `emit_dup_uninit(ab, count, is_posix)`（`:\n    resb N\n` vs ` DB N DUP(?)\n`）
   - `compiler/src/codegen_data.mtm`：将全部硬编码 `" DB "` / `" DQ "` / `" DUP(0)"` / `" DUP(?)"`（共 8 处，覆盖 `matum_nl_str`、`matum_oob_str`、未初始化 `nobits` 全局、数组/大结构体全局、`i128` 双 `dq` 全局、标量全局、字符串字面量、浮点常量）替换为上述助手。
2. **技术取向**：延续 `ADR-0072` Part 2 S1（`TC-0338`）策略——继续将 MASM→NASM/Tatum 指令级方言转换从 `convert_masm_to_linux` / `convert_masm_to_darwin` 后处理前移到显式发射助手，**不翻转 `g_default_abi`**。同时顺手修正 `i128` 全局变量第二行 ` DQ hi`（行首含空格）在 `convert_masm_to_linux` 中原本未被匹配的潜在缺陷。
3. **兼容性与影响面**：
   - Windows / `8086-rom`（`is_posix == 0`）：生成汇编与改动前**逐字节一致**（`I-05`）。
   - Linux / Darwin（`is_posix != 0`）：直接产出 `sym: db ...`、`sym: dq ...`、`    dq ...`、`sym: times N db 0`、`sym:\n    resb N`；`convert_masm_to_linux` / `convert_masm_to_darwin` 暂留原有 `DB`/`DQ` 分支作为过渡兜底（S3 再删）。
4. **被否决方案及理由**：
   - *方案 A（否决）*：在 Windows 宿主直接推进 S2（翻转 `g_default_abi` 为 SysV 并重写 28 个运行时助手与 30 个 Linux syscall shim）。当前环境无 Linux 宿主可运行时验证 ELF64，盲写大量未测 syscall 汇编风险过高。
   - *方案 B（否决）*：同时删除 `convert_masm_to_linux` 中的 `DB`/`DQ` 扫描分支。按 `ADR-0072` 契约，删除旧转换器统一在 S3 收口。
5. **验证方式与期望值来源**：
   - 运行 `python tools/verify.py --bootstrap`（覆盖门禁、C11 构建与全量测试、L2 28 模块自举固定点与 `compiler_pkg`）；
   - 使用新编 `l2_stage2.exe -S <out>` 检查 `--target=linux-x64`、`--target=darwin-x64` 与默认 Win64 产物的数据段指令：POSIX 目标不含 `" DB "` / `" DQ "` / `" DUP(0)"` / `" DUP(?)"` 且包含 `: db ` / `: dq `；Win64 目标保持标准 MASM 指令。
   - 未运行时验证项：Linux 宿主 ELF64 链接运行（当前为 Windows 宿主，待 Linux 宿主复验）。

## 2. 验收标准

- [x] `compiler/src/codegen_target.mtm` 提供 7 个数据段方言发射助手（`emit_db_prefix`、`emit_dq_prefix`、`emit_dq_cont_prefix`、`emit_dup_zero_prefix`、`emit_dup_zero_suffix`、`emit_dup_uninit_prefix`、`emit_dup_uninit_suffix`）。
- [x] `compiler/src/codegen_data.mtm` 中不再硬编码 `" DB "` / `" DQ "` / `" DUP(0)"` / `" DUP(?)"`。
- [x] `l2_stage2.exe -S <out>` 产物核验：`linux-x64`（1212 行，`bad=0`）与 `darwin-x64`（2216 行，`bad=0`）直出 `section .data` / `: db ` / `: dq ` / `    dq ` / `: times N db 0`（并修复 `i128` 续行 ` DQ 0` 原先未被 `convert_masm_to_linux` 转换的潜在缺陷）；默认 Win64（767 行）保持标准 MASM 数据段伪指令。
- [x] `python tools/verify.py --bootstrap` 中门禁全通过、L2 28 模块自举固定点通过（`l2_stage2.exe == l2_stage3.exe`，SHA256 `900C5D4F136576F4E0C41090BF353A86CF96BD4D50A6438AA03DDBCF56FC0484`）、`compiler_pkg` 41/41 通过；C11 测试 59/60 套件通过（`1128/1135 passed | 7 failed`，唯一失败为既有 MSYS2 `git` 环境限制）。
