---
card_id: TC-0243
title: NP-11 / ADR-0029 S2：SSA 常量传播/折叠、死代码消除（DCE）与不可达块清理
level: L3
status: Done
created: 2026-12-30T01:36:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0243 — NP-11 / ADR-0029 S2：SSA 常量传播/折叠、死代码消除（DCE）与不可达块清理

## 1. 目标与背景

承接 `TC-0241`（S1 校验器与基础 Lowering）和 `TC-0242`（S1b `SsaValue` 元数据与无损 Lowering），继续推进 `NP-11`（Block-Argument SSA）：

`SsaValue` 已携带完整的 `IrVarKind` / `imm` / `imm_hi` / `lit_index` 元数据。本卡交付 Block-Argument SSA 上的首批平台无关优化遍 `ssa_optimize_program()`：

1. **常量传播与整数常量折叠**（`IR_MOVE` / `IR_BINOP` / `IR_UNOP` / `SSA_TERM_BRANCH` → `SSA_TERM_JUMP`）；
2. **级联死代码消除（DCE）**（严格保护副作用指令与 `IRF_VOLATILE` / `IRF_ATOMIC`）；
3. **不可达基本块清理**（从 `entry` 块做可达性分析，保留相对顺序）。

并新增调试观察器参数 `--ssa-opt` 用于直接观测与回归测试优化后 SSA（保持 `--ssa` 默认行为不变，兼容既有 15 条 `tests/ir_ssa` 用例）。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ssa.h` / `src/ir/ssa.c`：
     - 新增 `int ssa_optimize_program(SsaProgram *p)`（返回改写/消除总数）；
     - 内部固定点迭代（上限 8 轮）执行：常量传播与折叠 → 终结符分支折叠 → 不可达块清理 → 级联 DCE。
   - `src/codegen.h` / `src/codegen.c`：
     - 新增 `void codegen_set_ssa_opt_dump(int enabled)`；
     - 在 `codegen_dump_ssa()` 中支持 `--ssa-opt`：校验 → `ssa_optimize_program()` → 再次校验 → `ssa_lower_to_ir()` 往返校验 → 打印 `=== IR (SSA OPT) ===`。
   - `src/main.c`：新增 `--ssa-opt` 调试开关解析（与 `--ssa` 并列，默认路径零变化）。
   - `tests/scripts/test_runner.py`：`ssa_expect` 支持可选 `SsaFlag`（默认 `--ssa`）与 `ForbidSsa`（断言子串不出现），向后兼容。
   - `tests/ir_ssa/test.py` + `tests/ir_ssa/test_ssa_constfold_dce.mtm`：新增 S2 优化与副作用保护回归用例。
   - `.ai/task-cards/TC-0243-*.md`、`.ai/sessions/`、`.ai/STATUS.md`。

2. **技术取向**
   - **常量折叠规则**：
     - 仅折叠 `IRV_IMM` 且非 `IRF_FLOAT`、非 `IRF_WIDE128` 的整数值；
     - 按 `IRF_WIDE` 与 `IRF_UNSIGNED` 处理 32/64 位截断与比较；
     - **安全保护**：`div`/`mod` 除数为 0 不折叠；移位量 `< 0` 或 `>= width` 不折叠；
     - `SSA_TERM_BRANCH` 若 `cond.kind == IRV_IMM`，折叠为 `SSA_TERM_JUMP`。
     - 折叠结果生成规范十进制展示名并经 `ssa_intern()` 存入 `SsaProgram` 名称池。
   - **DCE 规则**：
     - 精确统计指令源操作数（`lhs`/`rhs`/`args`）与终结符操作数（`cond`/`ret_value`/`jump_args`/`then_args`/`else_args`）的引用计数；
     - **永不消除**：`IR_CALL`/`IR_INTRINSIC`/`IR_STORE`/`IR_STORE_IND`/`IR_STORE_ARR`/`IR_STRUCT_COPY`/`IR_ZERO_MEM`/`IR_ATOMIC_FETCH_ADD`/`IR_ATOMIC_EXCHANGE`/`IR_ATOMIC_CMPXCHG`/`IR_FENCE`/`IR_NEW`/`IR_DELETE`/`IR_ASM`/`IR_LOCAL_DECL` 以及任意带 `IRF_VOLATILE`/`IRF_ATOMIC` 标志的指令；
     - 纯指令且结果无引用时删除，循环至不动点。
   - **不可达块清理**：从 `blocks[0]` 做工作队列 BFS 标记可达块，按原序压缩，确定性释放不可达块内部数组。
   - **合规**：`src/ir/ssa.{h,c}` 零寄存器名、零汇编助记符、零平台 `#ifdef`（`I-02`）；确定性固定点（`NFR-01`）。

3. **兼容性与影响面**
   - 默认编译路径（未传 `--ssa-opt`）零变化、零性能开销；
   - `--ssa` 路径输出逐字节不变，既有 15 条 `tests/ir_ssa` 用例零破坏；
   - 不改 `compiler/src/`（L2 不实现 `--ssa`），固定点不受影响。

4. **被否决方案及理由**
   - **否决**：直接修改 `--ssa` 默认执行 `ssa_optimize_program()`。
     - **理由**：`tests/ir_ssa` 既有 15 条用例中多条（如 `test_ssa_probe`）使用常量条件并断言存在 `br`，直接折叠会破坏 `--ssa` 作为原始双发射观察器的契约。
   - **否决**：对 `IR_BINOP` 的除零或越界移位做「任意值」折叠。
     - **理由**：会引入 UB 或吞掉运行期陷阱，必须保守跳过。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release && python tools/test.py -c ir_ssa` → 全部通过（16/16，含新增 `test_ssa_constfold_dce`）；
   - `python tools/test.py -c ir_ssa` 验证既有 `--ssa` 用例不变，新增 `--ssa-opt` 用例断言折叠结果 `42`、`jump`、不可达/死代码消除、以及 `volatile_read`/`atomic_load`/`call` 未被消除；
   - `python tools/gen_ai_index.py && python tools/verify.py --gates-only`。

## 3. 验收标准

- [x] `ssa_optimize_program()` 实现常量传播/折叠、分支折叠、不可达块清理与级联 DCE；
- [x] `volatile` / `atomic` / `call` 等副作用指令不被 DCE 删除；
- [x] 除零与移位越界不被折叠；
- [x] 优化前后均通过 `ssa_validate_program()` 与 `ssa_lower_to_ir()` 往返校验；
- [x] `--ssa-opt` CLI 观察器可用，且既有 `--ssa` 输出不变；
- [x] `tests/ir_ssa` 16/16 PASS。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案。
- 2026-12-30：实现 `ssa_optimize_program()`（含块参数常量传播与死块参数消除），接入 `--ssa-opt` 观察器，`tests/ir_ssa` 16/16 PASS（`4.1s`）。
