---
card_id: TC-0248
title: NP-11 / ADR-0029 S4a：补齐 ssa_lower_to_ir() 程序/函数/调用/标签元数据与 --ssa-lower 观察器
level: L3
status: Done
created: 2026-12-30T02:05:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0248 — NP-11 / ADR-0029 S4a：补齐 ssa_lower_to_ir() 程序/函数/调用/标签元数据与 --ssa-lower 观察器

## 1. 目标与背景

承接 `TC-0247`（NP-11 S3c `--ssa-stats`），在把 `x64_ir.c` 的实际代码生成切换至「优化后 SSA → Lowering → 目标后端」之前，先补齐 `ssa_lower_to_ir()` 与 `x64_ir.c` 之间的元数据缺口：
1. `IrProgram` 级：`globals`、`strings`、`floats`、`externs`、`need_src_buf`/`need_out_buf`/`need_src_name`；
2. `IrFunc` 级：重载/导出/节区/调用约定/sret/`from_input`/`params[k].is_array`；
3. `IrInstr` 级：
   - `IR_LABEL`/`IR_JMP`/`IR_JZ` 分配确定性整数 `in->label`（匹配 `x64_ir.c` 的 `matum_L%d`），同时保留 `in->text`；
   - `IR_CALL` 填写 `in->sym_name` 并从 `meta` 同步符号属性、`sym_export_name`、`call_abi`；
   - `IR_INTRINSIC` 将 `si->text` 映射回 `IRI_*` 编号；
   - `IR_ATOMIC_CMPXCHG` 将 `args[0..2]` 同步至 `a`/`b`/`c`；`IR_STORE_ARR` 将 `args[0..2]` 同步至 `c`/`a`/`b`。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ssa.h` / `src/ir/ssa.c`：
     - 新增 `IrProgram *ssa_lower_to_ir_with_meta(const SsaProgram *p, const IrProgram *meta);`；保留 `ssa_lower_to_ir(p)` 为委托 `ssa_lower_to_ir_with_meta(p, NULL)` 的兼容包装。
     - 深拷贝 `meta` 的 `globals`/`strings`/`floats`/`externs` 及运行时缓冲标志；按函数名拷贝 `IrFunc` 元数据；修复标签整数编号、调用符号信息、内建编号与三元操作数布局。
   - `src/codegen.h` / `src/codegen.c`：
     - 新增 `codegen_set_ssa_lower_dump(int enabled)`；
     - `codegen_dump_ssa(const BackendAbi *abi, const IrProgram *meta)` 改用 `ssa_lower_to_ir_with_meta(ssa, meta)`，并在 `--ssa-lower` 时输出 `=== IR (SSA LOWERED) ===` 摘要与降级后 IR 元数据。
   - `src/main.c`：新增 `--ssa-lower` 调试开关。
   - `tests/ir_ssa/test_ssa_lower.mtm` + `tests/ir_ssa/test.py`：新增 S4a 回归用例，断言元数据计数、函数属性、整数标签编号与调用符号。
   - `.ai/task-cards/TC-0248-*.md`、`.ai/sessions/SESSION-20261230-08.md`、`.ai/STATUS.md`。

2. **技术取向**
   - **严格 `I-02` 分层**：`src/ir/` 保持零目标方言/寄存器名；元数据仅复制 `IrProgram`/`IrFunc`/`IrInstr` 已有的平台无关契约字段。
   - **最小侵入、零破坏**：不改变默认编译路径、不改 `x64_ir.c`、不改 `compiler/src/`；`ssa_lower_to_ir(p)` 签名保持兼容。
   - **内存安全**：对齐 `ir_free_program()` 的释放所有权（`export_name`/`section`/`globals.*`/`strings.*`/`floats.*` 深拷贝，`in->sym_name`/`in->sym_export_name`/`f->sret_name` 借用 `meta` 或 `ssa->names` 稳定指针）。

3. **兼容性与影响面**
   - 仅新增 API `ssa_lower_to_ir_with_meta()` 与调试开关 `--ssa-lower`；其余观察器输出与默认编译行为完全不变。

4. **被否决方案及理由**
   - **否决**：直接修改 `SsaProgram` 结构体存储全部 `IrGlobal`/`IrLit`/`externs`。
     - **理由**：会让平台无关 SSA 结构背负与优化无关的后端/字面量表；在 lowering 边界以 `const IrProgram *meta` 传入更正交、改动面更小。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release && python tools/test.py -c ir_ssa` → `21/21 PASS`；
   - `--ssa-lower` 输出包含 `=== IR (SSA LOWERED) ===`、真实 `globals`/`strings`/`floats`/`externs` 计数、确定性 `L%d` 标签与 `call @sym`；
   - `python tools/gen_ai_index.py && python tools/verify.py --gates-only` → `VERIFY OK（gates-only）`。

## 3. 验收标准

- [x] `ssa_lower_to_ir_with_meta()` 完整复制 `IrProgram`/`IrFunc` 元数据并修复 `IR_LABEL`/`IR_JMP`/`IR_JZ` 整数 `label`；
- [x] `IR_CALL` / `IR_INTRINSIC` / `IR_ATOMIC_CMPXCHG` / `IR_STORE_ARR` 字段与 `x64_ir.c` 契约对齐；
- [x] `--ssa-lower` 调试开关可用且 `tests/ir_ssa` 全绿；
- [x] `compiler/src/` 与默认代码生成路径零改动。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案。
- 2026-12-30：实现 `ssa_lower_to_ir_with_meta()`、`--ssa-lower` 观察器及 `tests/ir_ssa/test_ssa_lower.mtm`。
  - `python tools/build.py -c release`：通过（`1s`，修改文件零警告）。
  - `python tools/test.py -c ir_ssa`：**21/21 PASS（`5.6s`）**。
  - `.\build\release\matumc.exe --ssa-lower tests\ir_ssa\test_ssa_lower.mtm` 实测：`meta globals=7 strings=4 floats=5 externs=52 funcs=98`、`@branch_and_call` 产出确定性 `L0/L3/L1/L2` 与 `call @helper args=2`。
