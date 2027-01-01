---
id: TC-0317
title: CM-19 第二切片：L2 -O1 纯叶子函数 callee-saved XMM 寄存器池扩展（xmm6..xmm13）与冗余 movsd 折叠
level: L2
status: Done
created: 2026-12-31T18:55:00+08:00
owner: funnyddq
related:
  - COMPILER_MATURITY_PLAN
  - CM-19
  - TC-0316
whitelist:
  - compiler/src/asm_peephole.mtm
  - tests/compiler_pkg/test.py
  - docs/plan/compiler-maturity-plan.md
  - .ai/task-cards/TC-0317-cm19-s2-callee-saved-xmm-leaf-regs.md
  - .ai/sessions/SESSION-20261231-27.md
---

# TC-0317 — CM-19 第二切片：L2 `-O1` 纯叶子函数 callee-saved XMM 寄存器池扩展（`xmm6..xmm13`）与冗余 `movsd` 折叠

## 1. 背景与目标

`TC-0316`（`CM-19 S1`）已完成基本块栈暂存消除、嵌套 FP 栈暂存消除与纯叶子函数易失寄存器缓存（`r8..r11`、`xmm2..xmm5`）。

但在 `benchmarks/pi/pi.mtm` 的 `compute_pi` 热循环中，`ph_opt_fp_temps` 占用了 `xmm2..xmm4`，`x` 占用了 `xmm5`，导致高频累加器 `sum`（`[rbp - 56]`）以及循环不变量 `one`/`half`/`four`/`step` 全部留在栈内存，且循环体内出现 `movsd xmm0, [rbp - N]; movsd xmmK, xmm0; movsd xmm0, ...` 冗余中转。

本卡（`CM-19 S2`）继续完全在独立模块 `compiler/src/asm_peephole.mtm` 内实现，仅在 `-O1` 生效，不修改 `codegen_x64.mtm` 与 `-O0` 路径。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `compiler/src/asm_peephole.mtm`：
     - 扩展 `ph_xmm_name_by_idx` 支持 `xmm2..xmm13`（共 12 个：`idx 0..3` 为易失 `xmm2..xmm5`，`idx 4..11` 为 Win64 非易失 `xmm6..xmm13`）；
     - 在 `ph_opt_leaf_regs` 中为标准序言/尾声（`push rbp; mov rbp, rsp; sub rsp, <frame>` 且 `16 <= frame <= 2048`、`frame % 16 == 0`；函数体内无其它 `rsp` 引用且每个 `ret` 均由 `mov rsp, rbp; pop rbp` 前导；所有 `[rbp - N]` 满足 `N <= frame`）的纯叶子函数启用 `xmm6..xmm13` 分配，并仅对实际分配到的非易失寄存器生成 `movdqu [rsp + k*16], xmmN` / `movdqu xmmN, [rsp + k*16]` 保存与恢复（复用 `codegen_x64.mtm` 既有 MASM/Tatum 兼容写法）；
     - 在 `ph_run_pass` 中新增 `Rule 14`：当 `movsd xmm0, <src>; movsd xmmK, xmm0` 的下一条立即覆盖 `xmm0`（`movsd xmm0, ...` 且不引用 `xmm0` 为源）时，折叠为 `movsd xmmK, <src>`。
   - `tests/compiler_pkg/test.py`：新增 `compiler_pkg/cm19_s2_callee_saved_xmm` 单测（覆盖 5+ 个活跃 FP 局部变量的纯叶子循环，断言 `exit=42`、命中 `xmm6` 且存在成对 `movdqu` 保存/恢复、循环体内无 `[rbp - N]` 读写、两次 `-O1` 输出逐字节确定）。
   - `docs/plan/compiler-maturity-plan.md`：更新 `CM-19` 状态并升版 `+0.1`。
2. **技术取向**：
   - 与 `codegen_x64.mtm` 既有 `movdqu [rsp + off], xmmN` / `movdqu xmmN, [rsp + off]` 完全一致，无需新增汇编助记符，同时兼容 Win64 MASM 与 Linux/Darwin Tatum。
   - 严格通过扩大 `sub rsp, <frame + n_save * 16>` 预留保存区并校验 `max_slot_off <= frame`，杜绝栈槽重叠与 Win64 16 字节对齐破损。
3. **兼容性与影响面**：
   - 仅影响 `-O1`；`-O0` 与非叶子函数零变化。
   - 只要函数存在 `rsp` 引用、非标准序言/尾声或 `frame > 2048`，一律回退到 S1 仅用易失 `xmm2..xmm5`。
4. **被否决方案及理由**：
   - *不保存恢复直接使用 `xmm6..xmm13`*：否决，违反 Win64 调用约定。
   - *修改 `codegen_x64.mtm` 的帧布局或表达式求值器*：否决，改动面大、易破坏 `BUG-069` 栈相位约束与 `CM-11` 拆分计划。
5. **验证方式与期望值来源**：
   - 单测：`compiler_pkg/cm19_s2_callee_saved_xmm`；
   - 基准：`python benchmarks/pi/run.py --runs 3 --warmup 1` 实测 `l2_stage3 -O1` 输出精确等于 `3.141592653590` 并记录耗时变化；
   - 终验：`python tools/verify.py --bootstrap` 退出码 `0`。

## 3. 验收标准

- [x] `asm_peephole.mtm` 支持纯叶子函数按需保存/恢复 `xmm6..xmm13` 及 `Rule 14` 冗余 `movsd` 折叠；
- [x] `compiler_pkg/cm19_s2_callee_saved_xmm` 通过；
- [x] `benchmarks/pi/run.py --runs 3 --warmup 1` 实测 `l2_stage3 -O1` = `959.98ms`（`l2_stage3 -O0` = `1384.42ms`，`matumc -O1` = `1144.13ms`，`C /O2` = `88.40ms`，`Rust -O3` = `89.77ms`），输出精确等于 `3.141592653590`；且 `compute_pi` 热循环已确认零 `[rbp - N]` 栈槽访问、零 `sub rsp, 16`、零 `push rax`，7 个 FP 局部量全部常驻 `xmm6..xmm12`。实测说明剩余差距来自串行 `divsd`→`addsd` 依赖链（L1 store-forwarding 已被 OoO 隐藏），后续若需追平 C/Rust 须引入循环展开/多累加器或 `CM-16` SIMD；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（166.08s，L2 16 模块固定点 `3F4040AA68E65A5D5028AFA3D4F537739CAD51B616D897CCCF028A237E529BA0`，C11 `1127/1127`，L2 `867/867`）；
- [x] `docs/plan/compiler-maturity-plan.md` 与交接记录同步完成。
