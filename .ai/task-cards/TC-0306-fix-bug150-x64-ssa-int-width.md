---
title: 修复 BUG-150：x64_ssa.c 窄整数参数/返回值/运算结果宽度归一化
task_id: TC-0306
status: Done
level: L2
created: 2026-12-31T11:37:00+08:00
whitelist:
  - src/backend/x64_ssa.c
  - tests/ir_ssa/test.py
  - .ai/bug-log.md
  - .ai/task-cards/TC-0306-fix-bug150-x64-ssa-int-width.md
---

# TC-0306 — 修复 `BUG-150`：`x64_ssa.c` 窄整数宽度归一化

## 1. 背景与目标

用 `-O1 --manifest compiler/matum.toml` 编译出的 `stage1_o1.exe` 在编译 `HelloWorld.mtm`（及 `basics`/`arrays`/`functions` 等套件）时报：
`memory.mtm:584: error: non-exhaustive match: missing variant 'Result__Tb4287c64::'`

经 12 模块混链二分锁定唯一元凶模块 `codegen_x64`，再经 438 个 `PROC` 二分锁定唯一元凶函数 `matum_fn_codegen_x64__mono_imp_remap_node(idx: i32, pool_base: i32): i32`：
- `-O1` 汇编直接 `mov r8, rcx; mov rax, r8; cmp rax, 0; setl al`；
- 在 Win64 ABI 下 `i32` 参数 `-1` 高 32 位可能为 0（`0x00000000FFFFFFFF`），64 位比较将其误判为正数，返回 `pool_base + (-1)` 而非 `-1`。

## 2. 五要素设计方案

- **改动点与文件**：
  - `src/backend/x64_ssa.c`：新增 `is_narrow_int_type()` 与 `emit_normalize_int_rax()`，在 `emit_params()`（入口参数搬运后）、`emit_call()`（返回值写回前）、`emit_binop()`（算术/移位/除模结果写回前）及 `emit_unop()`（`-`/`~` 写回前）按 `VarType` 做符号/零扩展归一化。
  - `tests/ir_ssa/test.py`：新增 `ir_ssa/test_opt_o1_i32_param_sign` 回归用例（同时断言 `-O1` 汇编对 `i32` 参数归一化且运行结果正确）。
- **技术取向**：维持 `x64_ssa.c` 既有的「寄存器内所有整数保持 64 位规范值」不变量，在窄整数进入/产生点统一归一化，而非把每条指令拆成 8/16/32/64 四套发射分支。
- **兼容性与影响面**：仅影响 `-O1` / `--ssa-regalloc-codegen` 路径；对 `i64`/`u64`/指针/浮点无额外指令；窄整数 `i32`/`u32`/`i16`/`u16`/`i8`/`u8`/`bool` 的行为与 `-O0` 及 Win64/SysV ABI 完全对齐。
- **被否决方案及理由**：
  - 仅在 `cmp` 处改用 `cmp eax, ...`：无法解决 `emit_call` 脏返回值、算术溢出后 `shr`/`sar`/`idiv` 或 `return` 时的宽化错误。
  - 要求调用方总是做 64 位扩展：违反 Win64/SysV ABI（调用方不负责扩展高 32 位），也无法与 `-O0`/C/手写汇编互操作。
- **验证方式与期望值来源**：
  - `python tools/verify.py --category ir_ssa`（含新增 `test_opt_o1_i32_param_sign`）；
  - 重新编译 `stage1_o1.exe` 并运行 `basics,arrays,functions` 三个套件（验证从 20/52 恢复至全绿）；
  - `python tools/verify.py` 退出码 `0`。

## 3. 验收标准

1. `ir_ssa/test_opt_o1_i32_param_sign` 通过；
2. `stage1_o1.exe` 跑通 `basics,arrays,functions`（不再出现 `Result__Tb4287c64::` 误报）；
3. `python tools/verify.py` 退出码 `0`。
