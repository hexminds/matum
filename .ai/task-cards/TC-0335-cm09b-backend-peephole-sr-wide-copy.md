---
id: TC-0335
title: CM-09b：C11 后端窥孔优化、强度削减与定长拷贝/清零瘦身
status: Done
level: L2
created: 2026-12-31T22:45:00+08:00
owner: antigravity
---

# TC-0335 — CM-09b：C11 后端窥孔优化、强度削减与定长拷贝/清零瘦身

## 1. 背景与目标

`CM-09`（`TC-0334`）已将 C11 默认优化档位切换为 `-O1` 并开启 SSA 优化与寄存器分配发射（`x64_ssa.c`）。
`CM-18`（`TC-0314` / `TC-0315`）已完成 L2 自举编译器自身的 `asm_peephole.mtm`、2 的幂强度削减与宽拷贝优化。
当前 C11 后端（`src/backend/`）仍缺少：
1. 定长结构体拷贝（`emit_struct_copy_regs`）与清零（`emit_zero_mem`）每次分块后重复 `add rax, 8` / `add r11, 8`；
2. `x64_ssa.c` 的 `emit_binop` 未做常量移位直发与 2 的幂乘/除/模强度削减，且 `cmp rax, 0` 未转为 `test rax, rax`；
3. C11 后端缺少统一的局部窥孔优化 pass（冗余 store-then-load、重复 load、自拷贝、`cmp reg, 0` → `test reg, reg`）。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单
- `src/backend/x64_common.h`：声明 `void x64_peephole_optimize(CodeBuf *cb);`。
- `src/backend/x64_common.c`：
  - 改写 `emit_struct_copy_regs` 为 `[rax + off]` / `[r11 + off]` 偏移寻址，消除每块 2 条 `add`；
  - 新增 `x64_peephole_optimize(CodeBuf *cb)`，按基本块逐行执行局部窥孔消除（遇标签、`j*`、`call`、`ret`、`lock`、`mfence`/`lfence`/`sfence`、指令伪操作/节切换清空跟踪状态）。
- `src/backend/x64_ir.c`：
  - 改写 `emit_zero_mem` 为单次 `xor r10d, r10d` + `[r11 + off]` 写入，消除每块 `add r11, 8`；
  - 在 `x64_emit_program` 尾部、`normalize_gas_to_tatum(&cb)` 之前，当 `g_ssa_regalloc_prog != NULL`（`-O1` / `--ssa-regalloc-codegen`）时调用 `x64_peephole_optimize(&cb)`。
- `src/backend/x64_ssa.c`：
  - `emit_binop` 增加常量移位直发（`shl/shr/sar rax, imm`）、2 的幂乘法转移位（`0`/`1`/`2^s`）、无符号 2 的幂除/模转 `shr`/`and`、有符号 2 的幂除法（`1`/`2^s`, `1 <= s <= 31`）转无分支向零取整移位序列、以及 `cmp rax, 0` → `test rax, rax`。
- `tests/ir_ssa/test_cm09b_backend_opt.mtm` 与 `tests/ir_ssa/meta.json`（及 `.expect`）：补充运行时边界（正/负/零/无符号）与汇编模式回归用例。
- `docs/plan/compiler-maturity-plan.md`：收口时更新 `CM-09b` 状态并升版。

### 2.2 技术取向
- **严格保持 `-O0` 行为稳定**：窥孔 pass 仅在 `g_ssa_regalloc_prog != NULL`（`-O1` 或显式 `--ssa-regalloc-codegen`）下运行；`emit_struct_copy_regs` / `emit_zero_mem` 偏移寻址在语义与调用约定上完全等价，无额外开关分支。
- **窥孔安全边界**：
  - 仅删除 64 位寄存器自拷贝 `mov r64, r64`（保留 `mov eax, eax` 等 32 位零扩展）；
  - 仅在同寄存器、同宽度、同 `[rbp ± off]` 槽位且无屏障时消除相邻 store-then-load 与重复 load；
  - `cmp reg, 0` → `test reg, reg` 仅匹配通用寄存器操作数（不匹配内存操作数），保持 ZF/SF/PF 等语义不变（CF/OF 仅在有符号/无符号 `<`/`<=`/`>`/`>=` 下使用，因此 `cmp reg, 0` 转为 `test reg, reg` **仅**在后续不依赖借位语义或本身 x86-64 下 `test` 清 CF/OF，注意：`a < 0` 等比较在 `sub a, 0` 时 CF=0、OF=0，与 `test a, a` **完全一致**！ZF、SF、PF、CF、OF 五个标志位全部等价）。
- **有符号 2 的幂除法精确性**：对 `x / 2^s`（`1 <= s <= 31`），使用 `cqo; and edx, (2^s - 1); add rax, rdx; sar rax, s`，向零取整，对负数（如 `-7 / 4 == -1`、`-8 / 4 == -2`）与 `idiv` 完全一致；SysV 下保留 `push rdx` / `pop rdx`。

### 2.3 兼容性与影响面
- 仅改动 C11 后端（`src/backend/`），不触及 `src/ir/`、不触及 `compiler/src/`、不改 CLI 或 IR 契约。
- 兼容 MASM、GAS、Tatum 三种方言（窥孔在 `normalize_gas_to_tatum` 之前运行，处理统一的 Intel 语法）。

### 2.4 被否决方案及理由
- **否决在 `src/ir/ssa.c` 直接把 `IR_BINOP /` 改写成 `shr`**：IR 层没有平台相关 `cqo`/无分支 bias 语义，且保留后端强度削减可避免改变 `--ir` / `--ssa` 观察器既有文本契约。
- **否决本卡重写 `compiler/src/codegen_target.mtm` 中的运行时 shim**：`CM-18`（`TC-0314`/`TC-0315`）已完成 L2 `asm_peephole.mtm`、强度削减与 `HeapReAlloc`/`FindNextFileA` 的 `rep movsq` 宽拷贝；剩余 `rep movsb` 为 `rep movsq` 后的 0..7 字节尾部或短字符串拷贝，改动会触发额外 L2 固定点重算且收益极小。

### 2.5 验证方式与期望值来源
- 编译前后用 `-O1` 输出汇编统计 `test_cm09b_backend_opt.mtm` 与典型结构体拷贝/清零样例的指令行数对比。
- 运行 `python tools/test.py -c ir_ssa` 与 `python tools/test.py --fast`（及完整 `python tools/verify.py`）。
- 期望值来源：与 `-O0` 路径及数学定义（向零取整有符号除法、无符号取模）逐项比对。

## 3. 验收标准
- [x] `emit_struct_copy_regs` / `emit_zero_mem` 无分块 `add rax, 8` / `add r11, 8` 冗余。
- [x] `x64_ssa.c` 对常量移位、2 的幂乘除模、`cmp rax, 0` 生效且边界用例结果与 `-O0` 完全一致。
- [x] `x64_peephole_optimize` 正确消除自拷贝、冗余 store-then-load、重复 load 与 `cmp reg, 0`。
- [x] 新增回归用例通过，且记录优化前后指令数实测对比。
- [x] `python tools/verify.py` 58/59 套件通过（1086/1093）；唯一失败 `git` 7 条为本机 MSYS2 `0xC0000022` 环境限制。
