---
card_id: TC-0277
title: ADR-0064 M4d-2：IR_BOUNDS_CHECK + 三规则保守消除 + --ssa-stats 4 项统计
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T13:05:18+08:00
related_adr: [ADR-0064]
related_task: [T-25]
---

# TC-0277 ADR-0064 M4d-2：`IR_BOUNDS_CHECK` + 三规则保守消除 + `--ssa-stats` 4 项统计

## 目标

按 [ADR-0064](../../docs/adr/0064-ssa-noalias-and-bounds-check-elim.md)（`Accepted`，2026-12-30，L3）切片 `M4d-2` 落地：
1. 在 `src/ir/ir.h` 新增平台无关操作码 `IR_BOUNDS_CHECK`（语义：若 `unsigned(lhs) >= unsigned(rhs)`，触发 `"index out of bounds"` panic 并 trap；无返回值）。
2. 在 `src/ir/irgen.c` 的 `emit_runtime_bounds_check` 开启 SSA 双发射（`cx->ssa_on`）时，向 `cx->ssa_cur` 发射 `IR_BOUNDS_CHECK(ssa_idx, ssa_len)`，**解除** `emit_bounds_panic` 因数组/切片运行期边界检查而置位的 `cx->ssa_func->incomplete = 1`。
3. 在 `src/ir/ssa.c` 的 `ssa_optimize_program` 中新增 `ssa_elim_bounds_checks_func(SsaFunc *f)`，实现三规则保守消除：
   - **规则 1（常量证明）**：`lhs` 与 `rhs` 均为 `IRV_IMM` 且 `(unsigned long long)lhs.imm < (unsigned long long)rhs.imm` 时删除；`>=` 时保留（运行期仍 panic）。
   - **规则 2（同块支配去重）**：同一基本块内若先前已有完全相同 `(lhs, rhs)` 的 `IR_BOUNDS_CHECK`（且无修改），删除后续重复检查。
   - **规则 3（规范计数循环证明）**：识别 `i = 0`（非负常量初值）→ 块头 `br (i < N)` → 循环体使用 `i` 作索引且 `len >= N` → 回边仅做严格正步长递增（如 `i = i + 1`）的规范结构，消除该 `IR_BOUNDS_CHECK(i, len)`。
4. 在 `ssa_lower_to_ir_with_meta` 中，剩余的 `IR_BOUNDS_CHECK` 确定性降级为 `IR_CAST(U64)` + `IR_BINOP(>=, IRF_WIDE|IRF_UNSIGNED)` + `IR_JZ ok` + `IRI_PANIC_DEFAULT("index out of bounds")`（或 `#[panic_handler]`）+ `IRI_TRAP` + `IR_LABEL ok`。
5. 在 `--ssa-stats` 输出中新增 4 项确定性统计字段：`noalias_values`、`bounds_checks_before`、`bounds_checks_after`、`bounds_checks_removed`。

## 依据（原文引用）

- ADR-0064（`Accepted`，2026-12-30，L3）决策 2：
  - 「在 `src/ir/ir.h` 新增平台无关操作码 `IR_BOUNDS_CHECK`（语义：若 `unsigned(lhs) >= unsigned(rhs)`，触发 `"index out of bounds"` panic 并 trap；不产生返回值，无 `has_result`）。」
  - 「在 `src/ir/irgen.c` 的 `emit_runtime_bounds_check` 开启 SSA 双发射（`cx->ssa_on`）时，向 `cx->ssa_cur` 发射 `IR_BOUNDS_CHECK(ssa_idx, ssa_len)`，**不再**对数组/切片边界检查置位 `cx->ssa_func->incomplete = 1`。」
  - 「在 `src/ir/ssa.c` 的 `ssa_optimize_program` 中新增 `ssa_elim_bounds_checks_func(SsaFunc *f)`……（规则 1 常量证明、规则 2 同块支配去重、规则 3 规范计数循环证明）。」
  - 「在 `--ssa-stats` 输出中新增可观测统计字段：`noalias_values`、`bounds_checks_before`、`bounds_checks_after`、`bounds_checks_removed`。」
- 保守正确性：**宁可漏消一次边界检查，绝不误消一次可能越界的访问**；对于无法证明 `0 <= idx < len` 的路径，必须保留运行期边界检查。
- 不变量：I-01（单向管线）、I-02（`src/ir/` 无方言）、I-03（前端发事实，SSA 消费事实）、I-05（不影响 L2 13 模块固定点）、I-06（正/反/边界与统计用例）、I-10（L3 已有 Accepted ADR-0064 授权）。

## 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ir.h`：在 `IrOp` 枚举中新增 `IR_BOUNDS_CHECK`（位于 `IR_FENCE` 之后或控制流分组之前，无返回值）。
   - `src/ir/ssa.h` / `src/ir/ssa.c`：
     - `ssa_print_program` 打印 `bounds_check idx, len`；
     - `ssa_instr_has_side_effect` 显式将 `IR_BOUNDS_CHECK` 视为有副作用/不可被 DCE 删除锚点；
     - 新增 `ssa_elim_bounds_checks_func(SsaFunc *f)` 并接入 `ssa_optimize_program` 固定点；
     - `ssa_lower_to_ir_with_meta` 新增 `IR_BOUNDS_CHECK` 展开分支（保持与 `emit_runtime_bounds_check` 相同的无符号 `>=` + `panic` + `trap` 语义，支持 `#[panic_handler]` 与 `g_freestanding` / `IRI_PANIC_DEFAULT`）；
     - 统计 helper（供 `x64_common.c` / `--ssa-stats` 复用）统计每个函数的 `noalias_values` 与 `bounds_checks` 数量。
   - `src/ir/irgen.c`：
     - `emit_runtime_bounds_check` 增加 `if (cx->ssa_on && cx->ssa_cur)` 分支，发射 `IR_BOUNDS_CHECK(ssa_idx, ssa_len)`；
     - `emit_bounds_panic` 增加 `int mark_incomplete` 参数（或区分调用方），使数组/切片边界检查路径不再置 `cx->ssa_func->incomplete = 1`（其它未支持 SSA 的 panic 路径维持现状）。
   - `src/backend/x64_common.h` / `src/backend/x64_common.c`：
     - `X64SsaFuncStat` 增加 `noalias_values`、`bounds_checks` 字段；
     - `x64_ssa_print_stats_diff` 输出 `noalias_values`、`bounds_checks_before`、`bounds_checks_after`、`bounds_checks_removed`（按 ADR-0064 Q3 格式可被回归断言稳定匹配）。
   - `tests/ir_ssa/`（及必要时 `tests/arrays/`）：
     - 新增 `test_ssa_bounds_elim.mtm`，覆盖：规范递增循环（`bounds_checks_removed == 1`、`bounds_checks_after == 0`）、同块重复检查（`before == 2`、`after == 1`）、常量传播后合法/越界索引、未知索引（`after == 1`，运行期越界仍 panic）以及 `mut ref(i32)` 函数 `noalias_values >= 1`；
     - 登记进 `tests/ir_ssa/test.py` 并断言 `--ssa` / `--ssa-opt` / `--ssa-stats` 输出与 `--ssa-codegen` 运行行为。

2. **技术取向**
   - 保持线性 `irgen` 原有展开路径不变，仅在 SSA 双发射中发 `IR_BOUNDS_CHECK`，Lowering 时再展开为已有 TAC 指令——不改动 `src/backend/x64_ir.c` 与 `src/backend/backend_8086.c`。
   - 规范循环消除采用保守的局部模式匹配（不引入完整支配树/标量演化框架），确保确定性与零误消。
   - 不改动 `compiler/src/*.mtm`，L2 13 模块固定点零影响。

3. **兼容性与影响面**
   - 既有未含运行期数组/切片边界检查的函数，其 `--ssa` / `--ssa-opt` / `--ssa-codegen` 行为不变。
   - 既有 `--ssa-stats` 的 `func @...` 与 `TOTAL ...` 行保留；新增 4 个统计字段可按函数及总计输出。
   - 含运行期数组/切片下标访问的函数首次解除 `incomplete = 1` 阻塞，可进入 SSA 优化与 `--ssa-codegen`。

4. **至少一条被否决方案及理由**
   - 否决方案：`BC-B`（不新增 `IR_BOUNDS_CHECK`，在 SSA 中模式匹配 `IR_BINOP >=` + `IR_JZ` + `panic` + `trap` 四指令序列）——模式脆弱，易受内联/常量折叠/块合并破坏。
   - 否决方案：将边界检查消除推迟到后端汇编层——违背 I-01/I-03，无法复用于多后端。

5. **验证方式与期望值来源**
   - T1：`python tools/verify.py --category ir_ssa` 与 `python tools/test.py -c arrays`；
   - T3 收口：`python tools/verify.py`（文档/格式门禁 + 构建 + C11 全量并发；未改 `compiler/src/*.mtm` 则 L2 固定点零影响）。
   - 期望值来源：ADR-0064 决策 2 / Q2 / Q3 契约（`IR_BOUNDS_CHECK` 三规则消除语义、未知索引保留检查并 panic、`--ssa-stats` 4 项统计字段）。

## 明确禁止

- 不得对无法证明 `0 <= idx < len` 的路径消除 `IR_BOUNDS_CHECK`；
- 不得修改 `src/ir/` 之外的架构不变量或让 `src/ir/` 泄漏目标方言；
- 不得改动 `compiler/src/*.mtm` 或削弱既有 `tests/ir_ssa/`、`tests/arrays/` 断言；
- 经用户确认本任务卡与五要素设计方案前，不得写入实现代码。
