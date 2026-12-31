---
id: TC-0315
title: CM-18 第二切片：L2 -O1 2 的幂强度削减与 rep movsb/stosb 宽拷贝
level: L2
status: Done
created: 2026-12-31T18:25:00+08:00
owner: funnyddq
related:
  - COMPILER_MATURITY_PLAN
  - CM-18
  - TC-0314
  - TC-0311
whitelist:
  - compiler/src/asm_peephole.mtm
  - compiler/src/codegen_target.mtm
  - tests/compiler_pkg/test.py
  - docs/plan/compiler-maturity-plan.md
  - .ai/task-cards/TC-0315-cm18-s2-strength-reduction-wide-copy.md
  - .ai/sessions/SESSION-20261231-25.md
---

# TC-0315 — CM-18 第二切片：L2 `-O1` 2 的幂强度削减与宽拷贝

## 1. 背景与目标

`TC-0314`（`CM-18 S1`）已落地 `compiler/src/asm_peephole.mtm`，完成了比较跳转融合、冗余 `[rsp]` / `[rbp]` 搬运消除、自拷贝消除与 `cmp r, 0` / `mov r, 0` 优化，`benchmarks/pi` 中 `l2_stage3 -O1` 由 `1378.54ms` 降至 `926.12ms`。

对照 `docs/plan/compiler-maturity-plan.md` 中 `CM-18` 的剩余验收项，本切片补齐：
1. **2 的幂整数乘、除、取模强度削减**（仅 `-O1` 生效，覆盖 `i32`/`u32`/`i64`/`u64` 与负数向零取整语义）；
2. **宽拷贝优化**：将 `compiler/src/codegen_target.mtm` 中的固定 320 字节 `rep stosb` 改为 `mov ecx, 40; rep stosq`，并将 `HeapReAlloc`（Linux/Darwin 两处）的动态 `rep movsb` 改为 qword 宽拷贝 + 尾字节处理。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `compiler/src/asm_peephole.mtm`：新增 Rule 9（`imul` 0/1/2 的幂转 `xor`/`shl`）、Rule 10（无符号 `div`/`%` 1/2 的幂转 `shr`/`and`，含 `u32` 前导 `mov eax, eax; mov ecx, ecx` 序列）、Rule 11（有符号 `idiv`/`%` 1/2 的幂转无分支向零取整序列）；`optimize_masm` 最多趟数由 `3` 调为 `4` 以确保 `Rule 4` 暴露的 `mov rcx, imm` 与强度削减、零赋值完全收敛。
   - `compiler/src/codegen_target.mtm`：
     - `HeapReAlloc`（Linux `.hra_cp:` 与 Darwin `__mtm_dhr_cp:`）动态 `rep movsb` → `mov rdx, rcx; shr rcx, 3; rep movsq; mov ecx, edx; and ecx, 7; rep movsb`（两处 `rdx` 在跳转出口前已死）。
     - `FindNextFileA`（两处 `mov ecx, 320; rep stosb`）→ `mov ecx, 40; rep stosq`。
   - `tests/compiler_pkg/test.py`：新增 `compiler_pkg/cm18_s2_strength_reduce` 用例（覆盖正数/负数/0/1/2 的幂 `i32`/`u32`/`i64`/`u64` `*`/`/`/`%`、汇编断言消除 `idiv`/`div`/`imul`、逐字节确定性）。
   - `docs/plan/compiler-maturity-plan.md`：更新 `CM-18` 状态并升版 `+0.1`。
2. **技术取向**：
   - 强度削减放在 `asm_peephole.mtm`，保持 `-O0` 代码路径零改动，天然覆盖 Win64/Linux/Darwin。
   - 有符号 `x / 2^k`（`1 <= k <= 62`）使用 `cqo; mov rcx, rdx; shr rcx, 64-k; add rax, rcx; sar rax, k`；有符号 `x % 2^k`（`1 <= k <= 31`）使用 `cqo; mov rcx, rdx; shr rcx, 64-k; add rcx, rax; and rcx, -2^k; sub rax, rcx`。两者均无分支、向零取整且对负奇数与 `INT64_MIN` 精确。
3. **兼容性与影响面**：
   - `-O0` 行为完全不变。
   - `ph_parse_pos_pow2` 严格解析无符号十进制 2 的幂，溢出/非法字符串/非 2 的幂一律回退原指令。
   - `codegen_target.mtm` 的改动仅影响 Linux/Darwin syscall 垫片；Windows 本机无法运行时执行 Linux/Darwin 垫片，剩余风险记入本卡与 `CM-03` 复验。
4. **被否决方案及理由**：
   - *在 `codegen_x64.mtm` 的 `emit_expr` 中直接折叠*：否决，会改动 `-O0` 基线、增大 `codegen_x64.mtm` 冲突面，且无法复用 `Rule 4` 消去栈中转后暴露的 `mov rcx, imm`。
   - *有符号 `idiv 2^k` 直接改 `sar`*：否决，负奇数会向负无穷取整而非向零取整。
   - *批量重写冷路径 `denv` 中的所有 `rep movsb`*：否决，按最小改动面仅优化 `HeapReAlloc`（动态热点拷贝）与 `FindNextFileA`（320B 固定清零）。
5. **验证方式与期望值来源**：
   - 单测 `compiler_pkg/cm18_s2_strength_reduce`：断言退出码、`-O0` 与 `-O1` 输出一致、`-O1` 汇编中无 `idiv`/`div`/`imul` 2 的幂序列且包含移位/掩码、两次 `-O1` 编译逐字节相同。
   - 终验：`python tools/verify.py --bootstrap` 退出码 `0`（含 L2 16 模块固定点与 C11/L2 全量测试）。

## 3. 验收标准

- [x] `compiler/src/asm_peephole.mtm` 完成 2 的幂 `imul`/`div`/`idiv`/`%` 强度削减（含 `u32` 与负数向零取整），并顺带修复 `BUG-153`（Rule 6 保留 32 位零扩展自拷贝 `mov r32, r32`）；
- [x] `compiler/src/codegen_target.mtm` 完成 `HeapReAlloc` 与 `FindNextFileA` 宽拷贝（注：Linux/Darwin 垫片本机仅通过编译与固定点校验，待 `CM-03` Linux 宿主运行时复验）；
- [x] `compiler_pkg/cm18_s2_strength_reduce` 单测通过（含 `test_u32_wrap(4294967295)` 零扩展回归）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（197.81s，L2 16 模块固定点 `932E96B625428F335EA49929FA377DFB2AD056B6AEA472C7E9806195617DAF23`，C11 `1125/1125`，L2 `865/865`）；
- [x] `docs/plan/compiler-maturity-plan.md` 已同步更新并升版。
