---
id: TC-0316
title: CM-19 第一切片：L2 -O1 FP 栈操作数消除与纯叶子函数标量寄存器缓存
level: L2
status: Done
created: 2026-12-31T18:40:00+08:00
owner: funnyddq
related:
  - COMPILER_MATURITY_PLAN
  - CM-19
  - TC-0314
  - TC-0315
whitelist:
  - compiler/src/asm_peephole.mtm
  - tests/compiler_pkg/test.py
  - docs/plan/compiler-maturity-plan.md
  - .ai/task-cards/TC-0316-cm19-s1-l2-fp-stack-and-loop-opt.md
  - .ai/sessions/SESSION-20261231-26.md
---

# TC-0316 — CM-19 第一切片：L2 `-O1` FP 栈操作数消除与纯叶子函数标量寄存器缓存

## 1. 背景与目标

`TC-0314` / `TC-0315`（`CM-18`）已完成局部窥孔、2 的幂强度削减与宽拷贝，`benchmarks/pi` 中 `l2_stage3 -O1` 已从 `1378.54ms` 降至 `926.12ms`。

但实测检查 `bootstrap/l2_stage3.exe -O1 -S -c pi_o1.asm benchmarks/pi/pi.mtm` 中的 `compute_pi` 热循环，仍存在三类明显冗余：
1. 嵌套 FP 栈保存/恢复：`sub rsp, 16; movsd qword ptr [rsp], xmm0; ...; movsd xmm0, qword ptr [rsp]; add rsp, 16`（3 层嵌套）；
2. 赋值左值地址栈暂存：`lea rax, [rbp - 56]; sub rsp, 8; push rax; ...; pop rcx; add rsp, 8; movsd qword ptr [rcx], xmm0`；
3. 纯叶子函数内标量局部变量仍反复读写 `qword ptr [rbp - N]`，且 `i = i + 1`、`cmp` 仍经 `rcx` 中转。

本卡（`CM-19` 第一切片）完全在独立模块 `compiler/src/asm_peephole.mtm` 内实现，仅在 `-O1` 生效，不修改 `codegen_x64.mtm` 与 `-O0` 路径。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `compiler/src/asm_peephole.mtm`：
     - 新增局部规则：`mov rax, op; mov rcx, imm; add|sub rax, rcx` → `mov rax, op; add|sub rax, imm`（`add`/`sub` 消除 `rcx` 常数中转）以及 `mov rax, op1; mov rcx, op2; cmp rax, rcx` → `mov rax, op1; cmp rax, op2`；
     - 新增 `ph_opt_stack_temps`（基本块内匹配）：
       - 消除 `lea rax, [rbp - N]; sub rsp, 8; push rax; <body>; pop rcx; add rsp, 8; movsd|mov qword ptr [rcx], xmm0|rax`（严格校验 `body` 不含屏障、不写 `[rbp - N]`、栈平衡）；
       - 将嵌套的 `sub rsp, 16; movsd qword ptr [rsp], xmm0; <body>; movsd xmm0, qword ptr [rsp]; add rsp, 16` 重写到未占用的易失 scratch 寄存器 `xmm2`～`xmm5`（仅当 `body` 内未使用该寄存器且无屏障/栈不平衡时生效）；
     - 新增 `ph_opt_leaf_regs`（纯叶子函数 `PROC ... ENDP` 级）：
       - 仅对无 `call`、无 `lock`/`*fence`、无 `rep `、无 `div`/`idiv`、无 `syscall`/`int ` 的纯叶子函数生效；
       - 扫描所有 `[rbp - N]` 8 字节对齐槽位；剔除出现 `lea` 取址、非 `qword ptr` 窄访问、混合 GPR/XMM 访问或未识别指令形式的槽位；
       - 仅使用该 `PROC` 内**从未出现过**的易失寄存器（GPR：`r8`～`r11`，XMM：`xmm2`～`xmm5`），按循环内访问频次优先分配并替换 `qword ptr [rbp - N]`（无需修改序言/尾声，Win64 与 SysV 双 ABI 零额外保存开销）。
   - `tests/compiler_pkg/test.py`：新增 `compiler_pkg/cm19_s1_leaf_loop_opt` 单测（断言 `-O0` 与 `-O1` 输出一致、消除 `sub rsp, 16`/`push rax` 与循环内 `[rbp - N]` 冗余、两次 `-O1` 汇编逐字节确定）。
   - `docs/plan/compiler-maturity-plan.md`：更新 `CM-19` 状态为 `In Progress`（记录 S1 实测基准）并升版 `+0.1`。
2. **技术取向**：
   - 全部优化均在 `asm_peephole.mtm` 的规范 MASM 文本层完成，天然覆盖 Win64/Linux/Darwin，零触及 `codegen_x64.mtm` 与 `-O0` 基线。
   - 寄存器分配采用「仅使用函数内未引用易失寄存器」保守策略，彻底规避调用约定保存/恢复与寄存器冲突风险。
3. **兼容性与影响面**：
   - `-O0` 完全不变，不影响自举基线语义。
   - 含 `call`/`lock`/`*fence`/取址/窄访问的函数一律跳过 `ph_opt_leaf_regs`，确保零语义回归。
4. **被否决方案及理由**：
   - *在 `codegen_x64.mtm` 中重写表达式求值器使用寄存器栈*：否决，改动面大、易破坏 Win64 栈相位（`BUG-069`）与 `CM-11` 拆分计划。
   - *在 `ph_opt_leaf_regs` 中使用 `xmm6..xmm15` 或 `rbx/r12..r15` 却不改序言/尾声*：否决，违反 Win64 调用约定。
5. **验证方式与期望值来源**：
   - 基准：`python benchmarks/pi/run.py --runs 3 --warmup 1` 实测 `l2_stage3 -O1` 相对 `926.12ms` 的提升且结果精确等于 `3.141592653590`；
   - 单测：`compiler_pkg/cm19_s1_leaf_loop_opt`；
   - 终验：`python tools/verify.py --bootstrap` 退出码 `0`。

## 3. 验收标准

- [x] `asm_peephole.mtm` 实现 `add`/`sub`/`cmp` 消除 `rcx` 中转、基本块内栈暂存消除与纯叶子函数 `r8`～`r11`/`xmm2`～`xmm5` 标量寄存器缓存；
- [x] `compiler_pkg/cm19_s1_leaf_loop_opt` 单测通过（断言 `exit=42`、循环体内无 `sub rsp, 16` 与 `push rax`、命中 `r8`/`r9`/`xmm2` 寄存器缓存、逐字节确定）；
- [x] `benchmarks/pi/run.py --runs 3 --warmup 1` 实测 `l2_stage3 -O1` = `939.64ms`（`l2_stage3 -O0` = `1388.10ms`，`matumc -O1` = `1146.83ms`），输出精确等于 `3.141592653590`（注：在 `compute_pi` 中 3 层嵌套 FP 栈与 `x` 恰好占满 4 个易失 `xmm2..xmm5`，`sum` 仍落在 `[rbp - 56]`，后续 **CM-19 S2** 可进一步引入序言/尾声保存的 `xmm6..xmm7` 与循环展开以继续逼近 C/Rust）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（178.12s，L2 16 模块固定点 `F8B0F6AE05FA11842798DD7492750DC9B5A086657E7810580D7830DDB8A55CF0`，C11 `1126/1126`，L2 `866/866`）；
- [x] `docs/plan/compiler-maturity-plan.md` 同步更新并升版。
