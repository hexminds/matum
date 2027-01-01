---
id: TC-0338
title: CM-12 S1：L2 codegen_target 方言发射助手与直出 Tatum/NASM 指令（暂不翻转 ABI）
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T23:12:00+08:00
adr: ADR-0072
whitelist:
  - compiler/matum.toml
  - compiler/src/codegen_target.mtm
  - compiler/src/codegen_data.mtm
  - compiler/src/codegen_runtime.mtm
  - compiler/src/codegen_x64.mtm
  - compiler/src/asm_peephole.mtm
  - docs/plan/compiler-maturity-plan.md
  - .ai/task-cards/TC-0338-cm12-s1-dialect-emitter-hooks.md
  - .ai/sessions/SESSION-20261231-49.md
---

# TC-0338 — CM-12 S1：L2 `codegen_target` 方言发射助手与直出 Tatum/NASM 指令

## 1. 五要素设计方案

1. **改动点与文件**：
   - `compiler/src/codegen_target.mtm`：
     - 新增目标感知方言发射助手：`emit_section_data`、`emit_section_text`、`emit_extern_prefix`、`emit_extern_suffix`、`emit_extern_lit`、`emit_public_prefix`、`emit_public_lit`、`emit_proc_open_lit`、`emit_proc_open_suffix`、`emit_proc_close_lit`、`emit_proc_close_sym`、`emit_end`；
     - 新增 `public unsafe function is_posix_shim_sym(buf, off, len, linux_x64, darwin_x64): i32`，并将 `is_linux_shim_sym` / `is_darwin_shim_sym` 暴露为模块内共用判定。
   - `compiler/src/codegen_data.mtm`：引入 `compiler::codegen_target`，将 3 处 `"    .data\n"` 替换为 `codegen_target::emit_section_data(ab, is_posix)`。
   - `compiler/src/codegen_runtime.mtm`：引入 `compiler::codegen_target`，计算 `is_posix`（`linux_x64 != 0 || darwin_x64 != 0`），将 28 个运行时助手的 `PROC` / `ENDP` 替换为 `emit_proc_open_lit` / `emit_proc_close_lit`。
   - `compiler/src/codegen_x64.mtm`：
     - 引入 `is_posix = (g_linux_x64 != 0 || g_darwin_x64 != 0)`；
     - `emit_func` 中 `PROC` / `ENDP`（含 `#[naked]` 与普通函数）改走方言发射助手；
     - 模块头部的 `EXTERN` / `PUBLIC` / `.code` / `END`（以及自定义函数节切换回默认代码节）全部改走方言发射助手；
     - `is_lib == 0` 的宿主 Win32 runtime `EXTERN` 以及 `cg.ext_count` 外部符号在 POSIX 目标下通过 `is_posix_shim_sym` 直接跳过发射（不再依赖 `convert_masm_to_linux` 事后字符串过滤）。
   - `compiler/src/asm_peephole.mtm`：`ph_is_barrier` 补认 `"extern "`、`"global "`、`"section "` 指令前缀。
2. **技术取向**：严格按 `ADR-0072` Part 2 S1 执行——仅将指令级方言从后处理改写前移到显式发射助手，**不翻转 `g_default_abi`**（仍为 Win64），使语法改动与 ABI 改动完全隔离。`convert_masm_to_linux` / `convert_masm_to_darwin` 暂留用于 `lea [rel ...]`、`DB`/`DQ`/`DUP`、`ptr` 剥离与宿主垫片发射（S3 再删除）。
3. **兼容性与影响面**：
   - Windows / `8086-rom`（`is_posix == 0`）生成汇编与改动前**逐字节一致**（`I-05`）；
   - Linux / Darwin（`is_posix != 0`）直接产出 `section .data`、`section .text`、`extern`、`global`、`name:`；`emit_line_strip_ptr` 对不含 `" ptr "` 的行原样透传；`convert_masm_to_darwin` 见到 `section ` 会自动重置 `in_nobits = 0`。
4. **被否决方案及理由**：
   - *方案 A（否决）*：在 S1 同时把 `g_default_abi` 切为 SysV。违背 `ADR-0072` 分离语法与 ABI 的原则，出问题难以二分定位。
   - *方案 B（否决）*：在 S1 立刻删除 `convert_masm_to_linux`。当前 `lea [rel ...]`、`DB`/`DQ` 与 `emit_linux_win64_shims` 仍在其内，属于 S2/S3 范围。
5. **验证方式与期望值来源**：
   - 运行 `python tools/verify.py --bootstrap`（覆盖文档/协作门禁、C11 全量、L2 12 模块自举固定点与 L2 全量复验）；
   - 额外使用新编 `l2_stage1.exe` 对最小 `.mtm` 样例执行 `--target=linux-x64 --asm`（与 `--target=win64 --asm`）检查产物：Linux 输出含 `section .data` / `section .text` / `global ` / `main:` 且不含 `EXTERN ` / `PUBLIC ` / ` PROC` / ` ENDP` / `.code` / `END`；Win64 输出仍保持标准 MASM 指令。
   - 未运行时验证项：Linux 宿主 ELF64 链接运行（当前为 Windows 宿主，留待 S2/Linux 宿主复验）；POSIX `-O1` 函数级窥孔仍待 S3 后支持无 `PROC`/`ENDP` 函数边界。

## 2. 验收标准

- [x] `compiler/src/codegen_target.mtm` 提供目标感知方言发射助手与 `is_posix_shim_sym`。
- [x] `codegen_data.mtm`、`codegen_runtime.mtm`、`codegen_x64.mtm` 中 `EXTERN` / `PUBLIC` / `PROC` / `ENDP` / `.data` / `.code` / `END` 全部通过上述助手发射。
- [x] `l2_stage2.exe -S <out> --target=linux-x64` 与 `--target=darwin-x64` 产物中不含 `EXTERN ` / `PUBLIC ` / ` PROC` / ` ENDP` / `.data` / `.code` / `END`，且正确跳过 Win32 shim 符号（`linux-x64` 1184 行、`darwin-x64` 2189 行，`bad MASM directives: []`）；默认 Win64（740 行）保持完整 MASM 指令。
- [x] `python tools/verify.py --bootstrap` 中 L2 28 模块自举固定点通过（`l2_stage2.exe == l2_stage3.exe`，SHA256 `5ED37BC11A5A5EFDD6206CB0F516C3EB48723429E9F60A18528FFC3AC90D5FA0`），`compiler_pkg` 41/41 通过；C11 测试 59/60 套件通过（`1129/1136 passed | 7 failed`，唯一失败为既有 MSYS2 `git` 环境限制）。
