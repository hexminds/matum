---
id: TC-0259
title: NP-11 / ADR-0029 S4h：修复 SSA AST_ASM 漏标 incomplete 与 incomplete 叶子函数被误内联缺陷
status: Done
level: L2
owner: funnyddq
created: 2026-12-30T05:00:00+08:00
related: [ADR-0029, NP-11, TC-0258]
---

# TC-0259 — NP-11 / ADR-0029 S4h：修复 SSA `AST_ASM` 漏标 `incomplete` 与 `incomplete` 叶子函数被误内联缺陷

## 1. 背景与目标

继 `TC-0258` 完成 `allocator` / `layout` / `must_use` / `panic` / `io` / `unsafe` / `abi` 7 个套件 `--ssa-codegen` 差分后，将探针扩展至剩余 17 个语言/运行期套件（`build/debug/matumc.exe`）：
- **12 个套件全绿**：`defer`、`modules`、`multimod`、`os_primitives`、`hosted_smoke`、`stack_phase`、`sys_exec`、`class`、`memory`、`refs`、`generics`、`strings`。
- **`cfg`**：44/46，仅 `cfg/noncfg_baseline_hw` 与 `cfg/noncfg_baseline_multi` 因比对非 `--ssa-codegen` 汇编 SHA-256 而预期不同。
- **2 处真实 `--ssa-codegen` 根因缺陷**：
  1. `asm`（11/13 失败）与 `freestanding/atalanta_reject_asm`（1/28 失败）：`src/ir/irgen.c` 的 `AST_ASM` 未置 `cx->ssa_func->incomplete = 1`，导致 SSA 降级直接吞掉内联汇编块。
  2. `std_sys`（`std_sys/sys_time` 与 `std_sys/sys_timeout`）：`src/ir/ssa.c` 的 `ssa_is_inlinable_leaf()` 未检查 `callee->incomplete`，将包裹 Win32 `extern Sleep` 的 `incomplete` 单块函数 `__sys_sleep_ms` 误当作「纯 `return 0` 叶子函数」内联进 `sys__sleep_ms`，彻底删除了 `call __sys_sleep_ms`。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `src/ir/irgen.c`：`AST_ASM` 分支补 `if (cx->ssa_on && cx->ssa_func) cx->ssa_func->incomplete = 1;`。
   - `src/ir/ssa.c`：
     - `ssa_is_inlinable_leaf()` 补 `if (callee->incomplete) return 0;`。
     - `ssa_optimize_program()` 补 `if (f->incomplete) continue;`。
   - `tests/ir_ssa/test.py`：新增 `asm/test_inline_asm` 与 `std_sys/sys_time` 的 `--ssa-codegen` 端到端回归断言。
2. **技术取向**：严格复用现有 `SsaFunc.incomplete` 守卫语义，不扩充 SSA 指令集。
3. **兼容性与影响面**：仅影响 `--ssa-codegen` / `--ssa-opt` 路径；默认 TAC 后端与 L2 自举前端零变化。
4. **被否决方案及理由**：否决「在 SSA 中新增 `IR_ASM` 伪指令透传」——内联汇编含隐式寄存器/内存副作用、标签重定位与 `naked` 函数约束，沿用 `incomplete = 1` 回退机制与 `lower_panic` / `extern "<abi>"` 口径一致且风险最小。
5. **验证方式与期望值来源**：
   - 重建 `build/debug/matumc.exe` 后复跑 `asm`（期望 13/13）、`freestanding`（期望 28/28）、`std_sys`（期望 17/17）的 `--ssa-codegen` 差分。
   - 收口执行 `python tools/format.py src/ir/irgen.c src/ir/ssa.c` 与 `python tools/verify.py`。

## 3. 验收标准

- [x] `asm` 注入 `--ssa-codegen`：**13/13 PASS**
- [x] `freestanding` 注入 `--ssa-codegen`：**28/28 PASS**
- [x] `std_sys` 注入 `--ssa-codegen`：**17/17 PASS**
- [x] `tests/ir_ssa/test.py` 新增回归通过，全量 `python tools/verify.py` 退出码 `0`（49/49 套件，**935/935 PASS**，`ir_ssa` **40/40**）
