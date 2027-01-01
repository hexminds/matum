---
id: TC-0340
title: CM-12 S1c：L2 符号地址 lea 方言发射助手（直出 Tatum/NASM [rel sym]）
level: L2
status: Done
created: 2026-12-31T23:35:00+08:00
owner: funnyddq
---

# TC-0340 — CM-12 S1c：L2 符号地址 `lea` 方言发射助手（直出 Tatum/NASM `[rel sym]`）

## 1. 背景与目标

延续 [ADR-0072](../../docs/adr/0072-l2-driver-boundary-and-sysv-path.md) Part 2 S1（继 `TC-0338` 指令级方言助手、`TC-0339` 数据段方言助手之后），在**不翻转 `g_default_abi`** 的前提下，将 L2 后端全部非方括号形式的符号地址加载 `    lea <reg>, <sym>` 前移为目标感知的方言发射助手，使 `--target=linux-x64` 与 `--target=darwin-x64` 直接输出 Tatum/NASM `[rel <sym>]` 语法，减少对 `convert_masm_to_linux` / `convert_masm_to_darwin` 文本重写的依赖。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `compiler/src/codegen_target.mtm`：新增 2 个符号地址 `lea` 发射助手：
     - `emit_lea_sym_prefix(ab: pointer(asm_buf::AsmBuf), reg: String, is_posix: i32): void`
     - `emit_lea_sym_suffix(ab: pointer(asm_buf::AsmBuf), is_posix: i32): void`
   - `compiler/src/codegen_runtime.mtm`：替换 `lea rcx, matum_nl_str`（1 处）。
   - `compiler/src/codegen_x64.mtm`：新增局部辅助 `is_posix_target(): i32`，替换全部 15 处非方括号符号地址 `lea <reg>, <sym>` 发射点（`matum_oob_str`、`extern let`/全局/跨模块数据符号、`matum_str_*`、函数取址 `emit_fn_addr_typed`、`matum_flt_*`、128 位全局变量及赋值）。
   - `docs/plan/compiler-maturity-plan.md`：升版并登记 `CM-12` S1c `TC-0340`。
   - `.ai/task-cards/TC-0340-cm12-s1c-lea-dialect-emitters.md`、`.ai/sessions/SESSION-*.md`（记录与索引）。
2. **技术取向**：
   - `is_posix != 0`（`linux-x64` / `darwin-x64`）直出 `    lea <reg>, [rel <sym>]\n`；
   - `is_posix == 0`（`win64` / `8086-rom`）保持逐字节一致的 `    lea <reg>, <sym>\n`；
   - 保持 `g_default_abi = Win64` 不变，仅做语法发射前移；
   - `convert_masm_to_linux` / `convert_masm_to_darwin` 暂留原有 `[rel ...]` 转换分支作 S1 过渡兼容，待 S2/S3 整体清理。
3. **兼容性与影响面**：
   - Win64 输出逐字节不变（自举固定点可验证）；
   - `linux-x64` / `darwin-x64` 在 `convert_masm_to_*` 之前的中间缓冲即已是 `[rel <sym>]`，由于转换分支仅处理首字符非 `[` 的操作数，不会产生双重 `[rel [rel ...]]`；
   - 不影响 C11 前端、IR、CLI 与公开契约。
4. **被否决方案及理由**：
   - **同时翻转 `g_default_abi` 为 SysV**：当前为 Windows 宿主，无法端到端运行验证 Linux ELF64 + SysV ABI，违反 `ADR-0072` S1/S2 隔离原则。
   - **逐条写 `if (g_linux_x64 != 0 || g_darwin_x64 != 0)` 在 `codegen_x64.mtm` 中内联**：分散方言逻辑且违反 `I-02`（方言隔离在 `codegen_target.mtm`）。
5. **验证方式与期望值来源**：
   - `python tools/verify.py --bootstrap`：门禁全过、L2 28 模块固定点 `l2_stage2.exe == l2_stage3.exe` 一致、C11 与 L2 测试无新增回归；
   - 定向核验 `l2_stage2.exe <src> -S <out>` 在 `--target=linux-x64`、`--target=darwin-x64` 与默认 `win64` 下的输出：POSIX 目标无裸 `lea <reg>, <sym>` 且无双重 `[rel [rel`，Win64 保持裸 `lea <reg>, <sym>`。

## 3. 验收标准

- [x] `compiler/src/codegen_runtime.mtm` 与 `compiler/src/codegen_x64.mtm` 中全部 16 处非方括号符号地址 `lea` 已切换为 `codegen_target::emit_lea_sym_prefix` / `emit_lea_sym_suffix`；
- [x] `--target=linux-x64` 与 `--target=darwin-x64` `-S` 输出中所有符号地址 `lea` 为 `[rel <sym>]` 且无 `[rel [rel`；
- [x] 默认 `win64` `-S` 输出保持 MASM 语法不变；
- [x] `python tools/verify.py --bootstrap` 通过（记录实际输出与既有环境限制）。

## 4. 验证记录

- `python tools/verify.py --bootstrap`：
  - 门禁：`check_docs`、`doc_version`、`gen_ai_index`、`check_context_budget`、`docs_site_selftest`、`docs_site` 全通过；
  - `build (release)` 通过；
  - L2 28 模块自举固定点通过：`l2_stage2.exe == l2_stage3.exe`（SHA256 `16ABEAABAD028B56D2C5A8F17E1CD9E5363783651DD51F11A6D079CA116DB6E9`，总耗时 `47.63s`）；
  - 测试：`59/60` 套件通过（`1128/1135 passed | 7 failed`，含 `compiler_pkg 41/41`；唯一失败为既有 MSYS2 `git` 环境限制）。
- `l2_stage2.exe <src> -S <out>` 定向核验（覆盖 `matum_nl_str`、`helper` 函数指针、`matum_flt_0`、`matum_str_0`、`g_arr`、`g_big`）：
  - `linux-x64`（1243 行）：`rel=12`, `bare=0`, `doubleRel=0`；
  - `darwin-x64`（2247 行）：`rel=40`, `bare=0`, `doubleRel=0`；
  - `win64`（799 行）：`rel=0`, `bare=7`, `doubleRel=0`。
