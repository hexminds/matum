---
task_id: TC-0336
title: CM-10 S1：C11 -g/--debug-info、IR 行号传播、%line 标记与 tatum -g 透传
level: L2
status: Done
created: 2026-12-31T22:50:00+08:00
owner: funnyddq
adr: ADR-0071
---

# TC-0336 CM-10 S1：C11 `-g` / `--debug-info`、IR 行号传播与 `%line` 标记

## 1. 背景与目标

`ADR-0071` 已获批准（`Accepted`）。本卡落地 **CM-10 S1**：在不手写任何 DWARF/CodeView 二进制字节（遵守 `I-04`）、且默认（无 `-g`）汇编输出逐字节不变（遵守 `I-05`）的前提下，打通 C11 Frontend 的最小调试行号链路：
- CLI 新增 `-g` / `--debug-info` 开关（默认关闭）；
- 在 `IrFunc` / `ir_emit` 与 `lower_stmt` 中自动传播源码行号到 `IrInstr.line`；
- 启用 `-g` 时在 `x64_ir.c` 发射 `tatum` 源标记 `%line <line> "<file>"`（去重连续同行），并在 `x64_peephole_optimize` 中将 `%` 行视作屏障保护；
- 经 `platform_set_debug_info(int)` 在 Windows / Linux / macOS 平台层将 `-g` 透传给 `tatum`。

## 2. 五要素设计方案

1. **改动点与白名单文件**：
   - `src/ir/ir.h`：`IrFunc` 新增 `int cur_line;`
   - `src/ir/ir.c`：`ir_emit` 默认写入 `in->line = f->cur_line;`
   - `src/ir/irgen.c`：`lower_stmt` 进入时保存/更新/恢复 `cx->fn->cur_line`
   - `src/codegen.h`、`src/codegen.c`：新增 `codegen_set_debug_info(int)` 并转接 `x64_emit_set_debug_info`
   - `src/backend/x64_ir.h`、`src/backend/x64_ir.c`：新增 `x64_emit_set_debug_info(int)`、`EmitCtx.last_debug_line`、在 `emit_instr` 发射 `%line <line> "<file>"`（路径 `\` 归一化为 `/`，跳过 `IR_LOCAL_DECL` / `IR_LABEL`）
   - `src/backend/x64_common.c`：`ph_is_barrier` 对 `t[0] == '%'` 返回 `1`
   - `src/platform/platform.h`、`src/platform/windows/win_masm.c`、`src/platform/linux/platform_linux.c`、`src/platform/linux/linux_asm.c`、`src/platform/macos/platform_macos.c`、`src/platform/macos/macos_asm.c`：新增 `platform_set_debug_info(int)` 并在调用 `tatum` 时追加 `-g`
   - `src/main.c`：解析 `-g` / `--debug-info`，调用 `codegen_set_debug_info` 与 `platform_set_debug_info`，更新 `print_usage`
   - `tests/ir_ssa/test.py`：新增 `-g` 回归用例（校验 `-g -O0 -S` 产出 `%line` 标记、默认无 `-g` 不含 `%line`、`-g -O0` 端到端构建运行）
   - `docs/adr/0071-minimal-dwarf-debug-line.md`、`docs/adr/README.md`、`docs/plan/compiler-maturity-plan.md`

2. **技术取向**：复用 `tatum` 既有 `lang_srcmark_parse`（`%line <line> "<file>"`）与 `dwarf.c`/`codeview.c`（`-g`），仅在 `matum` 侧补齐行号传播与开关透传。
3. **兼容性与影响面**：默认 `debug_info = 0`，非 `-g` 路径输出与行为 100% 不变；不修改 `compiler/src/`（L2 自举保持不变）。
4. **被否决方案及理由**：
   - *否决方案*：在 `matum` 内直接手写 `.section .debug_line` 字节。*理由*：重复实现 `tatum/src/dwarf.c`，违背 `I-04` 分工边界且增加三平台维护成本。
   - *否决方案*：默认发射 `%line` 标记。*理由*：破坏 `I-05` 既有汇编输出逐字节确定性基线。
5. **验证方式与期望值来源**：
   - 新增用例：`matumc -O0 -g -S` 断言输出含 `%line <n> "` 且同行去重；无 `-g` 时不含 `%line`；`matumc -O0 -g` 编译运行输出正确（期望值来自源码逻辑）。
   - 收口：`python tools/format.py <changed src/*.{c,h}>` + `python tools/verify.py` 退出码 `0`。
   - 注：Linux GDB 断点/栈帧实测与 `-O1 -g`（`SsaInstr.line` 传播）留待 `CM-10` S2。
