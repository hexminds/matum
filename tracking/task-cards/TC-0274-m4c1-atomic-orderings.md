---
card_id: TC-0274
title: ADR-0063 M4c-1：五档原子内存序（必填显式 Ordering::* 伪命名空间 + IR_ORD_* + x64 TSO 映射）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T11:06:00+08:00
adr: ADR-0063
---

# TC-0274 ADR-0063 M4c-1：五档原子内存序

## 1. 五要素设计方案

1. **改动点与文件**：
   - IR 定义与打印：`src/ir/ir.h`、`src/ir/ir.c`
   - C11 前端降级：`src/ir/irgen.c`（必要时检查 `src/module.c` 对 `Ordering::*` `AST_ENUM_VARIANT` 的透传）
   - C11 x64 后端：`src/backend/x64_ir.c`
   - L2 自举前端：`compiler/src/codegen_x64.mtm`
   - 测试：`tests/os_primitives/`（新增五档内存序正/负例、`--ir` 与 `-S` 断言，登记 `tests/os_primitives/test.py`）
   - 受控文档（收口时同步）：`docs/adr/0063-atomic-orderings-and-slice-bounds-check.md`（填入任务卡号）、必要时 `docs/06-low-level-design.md`
2. **技术取向**：
   - **零 parser 改动识别 `Ordering::*`**：
     - 实测核实：C11 `src/parser.c`（`is_static_qualifier` L200–212）已将 `Ordering::<Name>` 解析为 `AST_ENUM_VARIANT`；L2 `compiler/src/parser.mtm`（L1131–1154）已将 `Ordering::<Name>` 解析为 `AST_FIELD`（`flags == 1`）。双前端只需在原子内建降级处静态识别路径并校验合法性，不改词法/语法分析器。
   - **平台无关 IR 表达（`src/ir/ir.h`）**：
     - 新增枚举 `IR_ORD_SEQ_CST = 0`（零初始化默认兼容 ADR-0025）、`IR_ORD_RELAXED = 1`、`IR_ORD_ACQUIRE = 2`、`IR_ORD_RELEASE = 3`、`IR_ORD_ACQ_REL = 4`；
     - 在 `IrInstr` 新增 `int atomic_order; int atomic_fail_order;`（均默认 `0 = IR_ORD_SEQ_CST`）；
     - `src/ir/ir.c` 转储：`SeqCst` 保持既有输出（`load_ind.atomic` / `store_ind.atomic` / `fence`）不变，仅非 `SeqCst` 追加 `.relaxed` / `.acquire` / `.release` / `.acq_rel`；`IR_ATOMIC_CMPXCHG` 仅当 `atomic_fail_order` 不同于派生默认时追加 `, fail=<ord>`。
   - **必填显式内存序与静态合法性校验（双前端逐字一致，不再保留省略尾参）**：
     - `atomic_load(p, order)`（2 参）：允许 `Relaxed` / `Acquire` / `SeqCst`；
     - `atomic_store(p, v, order)`（3 参）：允许 `Relaxed` / `Release` / `SeqCst`；
     - `atomic_fetch_add(p, delta, order)` / `atomic_exchange(p, v, order)`（3 参）：允许全部五档；
     - `atomic_compare_exchange(p, expected, desired, success, failure)`（5 参）：`failure` 仅允许 `Relaxed`/`Acquire`/`SeqCst` 且不得强于 `success`；
     - `memory_barrier(order)`（1 参）：允许 `Acquire`/`Release`/`AcqRel`/`SeqCst`（禁 `Relaxed`）。
     - 迁移既有测试文件：`tests/os_primitives/`、`tests/ir_ssa/test_ssa_atomic_volatile.mtm`、`tests/ir_ssa/test_ssa_constfold_dce.mtm`、`tests/stack_phase/stack_phase.mtm`、`tests/unsafe/err_atomic_not_unsafe.mtm`（`src/lib/` 与 `compiler/src/` 实际调用点均为 0）。
   - **x64-64 TSO 发射映射（`src/backend/x64_ir.c` 与 `compiler/src/codegen_x64.mtm` 同步）**：
     - `IR_LOAD_IND` + `IRF_ATOMIC`：五档合法序均发 `mov`；
     - `IR_STORE_IND` + `IRF_ATOMIC`：`Relaxed` / `Release` 发普通 `mov`（零 `lock`），`SeqCst` 保持 `lock xchg`；
     - `IR_ATOMIC_FETCH_ADD` / `IR_ATOMIC_EXCHANGE` / `IR_ATOMIC_CMPXCHG`：保持 `lock xadd` / `lock xchg` / `lock cmpxchg`；
     - `IR_FENCE`：`Acquire` / `Release` / `AcqRel` 作为编译器屏障保留在 IR 中，x64 发射 0 字节指令（仅注释或不发射），`SeqCst` 保持 `mfence`。
3. **兼容性与影响面**：
   - **100% 向后兼容 ADR-0025**：省略尾参默认 `Ordering::SeqCst`，既有 `tests/os_primitives/` 全部正/负例与 `--ir` / `-S` 输出零变化；
   - 不触及 `8086-rom`（仍走既有 `not supported` 路径）与 `M4c-2` 边界检查；
   - `Ordering::*` 仅在原子内建参数位置识别，不占用顶层变量/类型名空间。
4. **至少一条被否决方案及理由**：
   - **新增 `core::Ordering` 真实枚举 + 强制必填参数**：否决，破坏 ADR-0025 全部存量调用点且增加双前端常量折叠复杂度；
   - **拆成 `atomic_load_relaxed` 等独立函数族**：否决，CAS 双序组合爆炸。
5. **验证方式与期望值来源**：
   - `tests/os_primitives/` 新增：
     - `atomic_orderings.mtm`（正例）：覆盖 5 档序在 6 个内建上的运行语义与默认 `SeqCst` 兼容；
     - `--ir` / `-S` 检查（在 `tests/os_primitives/test.py`）：断言 `atomic_store(..., Ordering::Release)` 含普通 `mov` 且不含 `lock xchg`、`atomic_store(..., Ordering::SeqCst)` 含 `lock xchg`、`memory_barrier(Ordering::Acquire)` 不发射 `mfence`、`memory_barrier(Ordering::SeqCst)` 发射 `mfence`；
     - 5 条 `compile_error` 负例（双前端逐字断言 ADR-0063 决策 3 诊断文案）：非法/非常量序、`atomic_load` 用 `Release`、`atomic_store` 用 `Acquire`、`cmpxchg` 非法 `failure_order`、`memory_barrier(Ordering::Relaxed)`；
   - 迭代快测：`python tools/test.py -c os_primitives`；
   - 终验收口：`python tools/verify.py --bootstrap`（C11 全量 + L2 13 模块固定点 + L2 全量 0 Failed）。

## 2. 验收标准

- [x] `src/ir/ir.h` 定义 `IR_ORD_SEQ_CST/RELAXED/ACQUIRE/RELEASE/ACQ_REL` 及 `IrInstr` 字段，无平台方言（I-02）；
- [x] C11 与 L2 双前端同步支持必填显式 `Ordering::*` 参数与逐字一致的 5 类诊断文案；
- [x] x64-64 TSO 下 `store(Release/Relaxed)` 发射普通 `mov`、`fence(Acquire/Release/AcqRel)` 不发射 `mfence`、`SeqCst` 保持兼容；
- [x] `tests/os_primitives/` 新增正/负例与 `--ir`/`-S` 断言双前端全绿（C11+L2 `64/64`，L2 单独 `31/31`）；
- [x] `python tools/verify.py --bootstrap` 退出码 0（C11 `1039/1039`、L2 `804/804`、13 模块固定点 SHA256 `5326624F84D2F5B61614353A9446345E3C0C583F028150CFCD0803ED0042FBE8`）。
