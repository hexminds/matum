---
card_id: TC-0276
title: ADR-0064 M4d-1：SSA noalias 元数据（IRF_NOALIAS + [noalias] 打印）与屏障保护验证
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T12:41:00+08:00
related_adr: [ADR-0064]
related_task: [T-25]
---

# TC-0276 ADR-0064 M4d-1：SSA `noalias` 元数据与屏障保护验证

## 目标

按 [ADR-0064](../../docs/adr/0064-ssa-noalias-and-bounds-check-elim.md)（`Accepted`，2026-12-30，L3）切片 `M4d-1` 落地：
1. 在 `src/ir/ir.h` 指令标志枚举末尾追加平台无关标志 `IRF_NOALIAS = 1024`。
2. 在 `src/ir/ssa.h` 中为 `SsaValue` 与 `SsaBlockArg` 新增 `int is_noalias;`，由前端 `src/ir/irgen.c` 对 `mut ref(T)` 形参（经 M3 ADR-0060 XOR 独占校验）一次性置位 `is_noalias = 1`，并在其解引用/写入发出的 `IR_LOAD_IND`/`IR_STORE_IND` SSA 指令上同步携带 `IRF_NOALIAS`；裸指针 `pointer(T)` / `pointer(immut T)`、全局可变地址与 `volatile`/`atomic` 指针**一律保持 0**。
3. 在 `src/ir/ssa.c` 的 `ssa_print_program` 中对 `is_noalias == 1` 的函数/块参数打印 `[noalias]`（对带 `IRF_NOALIAS` 的 `load_ind`/`store_ind` 打印 `.noalias` 后缀），保证可观测。
4. 明确核查并锁定 `ssa_optimize_program`（`ssa_dce_func` / 常量折叠 / 块清理）对 `IR_FENCE`（全部五档内存序，含 `Acquire`/`Release`/`AcqRel` 编译器屏障）、`IRF_VOLATILE`、`IRF_ATOMIC` 的不可消除保护。

## 依据（原文引用）

- ADR-0064（`Accepted`，2026-12-30，L3）决策 1：
  - 「在 `src/ir/ir.h` 的指令标志枚举末尾追加 `IRF_NOALIAS = 1024`（不改变既有标志位值）。」
  - 「`mut ref(T)` 形参（经 M3 ADR-0060 校验独占）置 `is_noalias = 1`；`pointer(T)` / `pointer(immut T)` 裸指针、全局可变变量地址、`volatile`/`atomic` 指针一律保持 `is_noalias = 0`。」
  - 「`ssa_optimize_program` 必须将 `IR_FENCE`（全部五档内存序，含 `Acquire`/`Release`/`AcqRel` 编译器屏障）、`IRF_VOLATILE`、`IRF_ATOMIC` 与 `IR_BOUNDS_CHECK` 视为有副作用/不可消除锚点，严禁删除或跨越它们重排内存访问。」
- 不变量：I-01（单向管线）、I-02（`src/ir/` 无方言）、I-03（`noalias` 资格判定只在前端完成一次）、I-05（不破坏 L2 13 模块固定点）、I-06（正/反/屏障用例）、I-10（L3 已有 Accepted ADR-0064 授权）。

## 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ir.h`：在指令标志枚举末尾追加 `IRF_NOALIAS = 1024`。
   - `src/ir/ssa.h`：为 `SsaValue` 与 `SsaBlockArg` 增加 `int is_noalias;`；声明 `ssa_block_add_param_ex` 或辅助置位函数（默认 `is_noalias = 0`，不破坏既有调用点）。
   - `src/ir/ssa.c`：`ssa_print_program` 对 `is_noalias == 1` 的块/函数参数输出 `[noalias]`，对含 `IRF_NOALIAS` 的 `IR_LOAD_IND` / `IR_STORE_IND` 输出 `.noalias` 后缀；核查并确认 `ssa_dce_func` / `ssa_fold_constants_func` 保留 `IR_FENCE`、`IRF_VOLATILE`、`IRF_ATOMIC`（无 `atomic_order` 缺失导致误删）。
   - `src/ir/irgen.c`：在 `lower_function`（L8621 附近）构造形参 `SsaValue` 时判定 `type_is_mut_ref(pt)` → 置 `is_noalias = 1`；在 SSA 发射 `IR_LOAD_IND` / `IR_STORE_IND` 时按源操作数 `is_noalias` 且不含 `IRF_VOLATILE`/`IRF_ATOMIC` 透传 `IRF_NOALIAS`。
   - `tests/ir_ssa/`：新增 `test_ssa_noalias.mtm`（含 `mut ref(i32)` 正例 + `pointer(i32)` 反例 + `memory_barrier(Ordering::Release)` / `volatile` / `atomic` 屏障保护用例），登记进 `tests/ir_ssa/test.py`。

2. **技术取向**
   - 复用现有 `SsaValue` 元数据模型（与 `is_array`/`is_param`/`is_string` 同构），最小增量改动，零新数据结构分配。
   - 不改动 `src/backend/x64_ir.c` 与 `compiler/src/*.mtm`，L2 固定点零影响。

3. **兼容性与影响面**
   - 既有未开启 `is_noalias` 的函数、`--ssa` 与 `--ssa-opt` 输出逐字节不变。
   - 既有 `IRF_*` 标志位值不变，`IRF_NOALIAS = 1024` 仅追加在末尾。
   - `ssa_lower_to_ir_with_meta` 可选透传 `IRF_NOALIAS`（不影响现有后端发射）。

4. **至少一条被否决方案及理由**
   - 否决方案：`NA-B`（完整 LLVM 风格 TBAA + AliasSet 矩阵）——双前端维护成本过高，超出 M4d-1 最小闭环范围。
   - 否决方案：对 `pointer(T)` 也默认标 `noalias`——`unsafe` 裸指针可能指向同一地址（如 `copy_raw(p, p)`），会导致误优化。

5. **验证方式与期望值来源**
   - T1：`python tools/verify.py --category ir_ssa`（验证新用例与全部既有 20+ SSA 套件用例）；
   - T3 收口：`python tools/verify.py`（C11 全量并发 + 文档/格式门禁；因未改 `compiler/src/*.mtm`，L2 固定点不受影响，可按需补跑或明确说明）。
   - 期望值来源：ADR-0064 决策 1 文本契约（`[noalias]`、`.noalias`、`fence`/`volatile`/`atomic` 在 `--ssa-opt` 后仍完整保留）。

## 明确禁止

- 不得在本卡提前引入 `IR_BOUNDS_CHECK` 或修改 `emit_bounds_panic`（归 `M4d-2` / `TC-0277`）；
- 不得对 `pointer(T)` / `pointer(immut T)` / 全局变量 / `volatile` / `atomic` 置位 `is_noalias` 或 `IRF_NOALIAS`；
- 不得削弱或删改既有 `tests/ir_ssa/` 断言。
