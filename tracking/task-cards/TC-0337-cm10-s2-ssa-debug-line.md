---
id: TC-0337
title: CM-10 S2：-O1 -g 的 SsaInstr.line 传播与 x64_ssa %line 输出
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T22:58:00+08:00
adr: ADR-0071
whitelist:
  - src/ir/ssa.h
  - src/ir/ssa.c
  - src/ir/irgen.c
  - src/backend/x64_common.h
  - src/backend/x64_common.c
  - src/backend/x64_ir.c
  - src/backend/x64_ssa.h
  - src/backend/x64_ssa.c
  - tests/ir_ssa/test.py
  - docs/plan/compiler-maturity-plan.md
  - .ai/task-cards/TC-0337-cm10-s2-ssa-debug-line.md
  - .ai/sessions/SESSION-20261231-48.md
---

# TC-0337 — CM-10 S2：`-O1 -g` 的 `SsaInstr.line` 传播与 `x64_ssa` `%line` 输出

## 1. 五要素设计方案

1. **改动点与文件**：
   - `src/ir/ssa.h`、`src/ir/ssa.c`：新增 `ssa_set_cur_line(int line)` 与静态变量 `g_ssa_cur_line`；在 `ssa_block_add_instr` / `ssa_block_add_call` / `ssa_block_add_instr_args` 中写入 `ins->line = g_ssa_cur_line`；在 `ssa_inline_single_block_callees` 中为内联指令与 `extra_ret` 的 `IR_MOVE` 保留调用点行号 `ins->line`（避免单文件表下误指被内联函数行号）。
   - `src/ir/irgen.c`：在 `lower_stmt` 进入与退出处同步调用 `ssa_set_cur_line(cx->fn ? cx->fn->cur_line : 0)`。
   - `src/backend/x64_common.h`、`src/backend/x64_common.c`：抽离共享辅助 `x64_emit_debug_line(CodeBuf *cb, const char *path, int line, int *io_last_line)`（路径 `\` 归一化为 `/`，连续同行去重，输出 `%line <line> "<norm>"`）。
   - `src/backend/x64_ir.c`：`emit_debug_line_marker` 复用 `x64_emit_debug_line`；向 `x64_ssa_try_emit_func` 传入 Tatum 方言下是否开启调试行号标记与 `g_emit_path`。
   - `src/backend/x64_ssa.h`、`src/backend/x64_ssa.c`：`SsaEmitCtx` 新增 `debug_info` / `debug_path` / `last_debug_line`，在发射每条 `SsaInstr` 前按需调用 `x64_emit_debug_line`。
   - `tests/ir_ssa/test.py`：新增 `test_cm10_s2_o1_debug_info`（校验 `-O1 -g` 输出 `%line` 且路径 `/` 归一化、默认 `-O1` 不含 `%line`、freestanding `.obj` 汇编通过、hosted `-O1 -g` 运行返回 `42`）。
2. **技术取向**：复用 `g_ssa_cur_line` 与共享 `x64_emit_debug_line`，与 `TC-0336` 中 `IrFunc.cur_line` 保持一致。
3. **兼容性与影响面**：默认关闭 `-g` 时输出逐字节一致（`I-05`）；不改动 `compiler/src/`（无需 `--bootstrap`）；`x64_common.c` 的 `ph_is_barrier` 已将 `%` 行视为窥孔屏障。
4. **被否决方案及理由**：
   - *方案 A（否决）*：修改 `ssa_block_add_*` 签名增加 `int line` 并改写 70+ 调用点。改动面过大且与 `IrFunc.cur_line` 既有模式不一致。
   - *方案 B（否决）*：在 `x64_ssa.c` 复制一份 `%line` 格式化函数。重复代码，不如抽离到 `x64_common.c`。
5. **验证方式与期望值来源**：
   - 运行 `python tools/format.py` 与 `python tools/verify.py`；
   - 期望：`ir_ssa/test_cm10_s2_o1_debug_info` 与现有测试全绿（`git` MSYS2 `0xC0000022` 为既有本机环境限制，原样报告）；
   - 未运行时验证项：Linux GDB 断点/栈帧实测（当前为 Windows 宿主，留待 Linux 宿主复验）。

## 2. 验收标准

- [x] `-O1 -g` 对含多行语句的 `.mtm` 输出 `%line` 标记且路径使用 `/` 归一化。
- [x] 默认 `-O1`（不传 `-g`）输出不包含 `%line`。
- [x] `-O1 -g` 下 freestanding `.obj` 与 hosted `.exe` 均可正常编译、汇编并运行返回 `42`。
- [x] `python tools/verify.py` 除既有 MSYS2 `git` 环境限制外全绿（58/59 套件，`1088/1095 passed | 7 failed`，`ir_ssa` 74/74）。
