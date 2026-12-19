---
card_id: TC-0103
title: C1 第二切片——irgen 直出 SSA（双发射，受控子集）
level: L3
status: Confirmed
owner: funnyddq
created: 2026-12-19
related_fr: [FR-22, FR-23]
related_adr: [ADR-0029]
related_task: [C1]
---

# TC-0103 C1 第二切片——`irgen` 直出 SSA（双发射，受控子集）

## 1. 目标

把 `--ssa` 观察器从第一切片的「固定结构化探针」切换到「真实 `irgen` 直出」：对受控语言子集（直行算术 + if/else + return 的控制流）在 `irgen` 降级时**同步双发射**线性 IR 与块参数 SSA（迁移策略 A）。线性 IR 与后端完全不动、不退役，固定点零影响；SSA 仅在 `--ssa` 开启时构建（沿用第一切片的早退零影响保证）。

本切片落地 ADR-0029 决策 2 的**最小可观察路径**：`--ssa` 输出反映真实输入文件的函数名与控制流形态，而非固定探针。后续切片（本卡之外，各另开卡）：后端从 SSA 基本块 lower（决策 3）→ L2 自举前端同步 → 退役线性 IR（决策 4）→ 8086 目标对齐；优化 pass 按决策 5 各另开 ADR。

## 2. 依据（原文引用）

- ADR-0029（Accepted）决策 2：「`irgen` 直接生成 SSA（而非「先生成线性 IR 再转 SSA」），SSA 构造与类型检查同阶段完成（I-03）。」
- ADR-0029 决策 4：「现有线性 IR 结构在 SSA 落地后退役，迁移期间以受控切片推进（逐前端、逐目标）。」
- 约束 I-03：「类型推断/重载在 irgen 完成；SSA 构造亦在 irgen 完成，发射阶段不做数据流重建。」
- FR-22 需求：「调试输出：`--tokens`、`--ast`、`--ir`，只输出输入文件产生的函数与全局变量」；验收：「三者可同时启用且互不干扰；测试运行器据此生成三份中间表示快照」。
- FR-23 需求：「自举与固定点：`matumc.mtm` 可被 stage0 编译；stage1 与 stage2 汇编 SHA256 一致」。
- 设计章节：`documents/06-low-level-design.md` §2.1（第一切片登记的 SSA 数据模型）、`documents/design/next-gen-architecture.md`（Block-Argument SSA 蓝图）。

## 3. 变更级别与理由

L3：继续 ADR-0029 的 SSA 中间端架构性变更（I-02 约束对象）。本切片触及 `irgen` 的核心降级路径（`src/ir/irgen.c`），但仅**新增** SSA 双发射，不改变线性 IR 输出语义；ADR-0029 已 `Accepted`，授权充分。

## 4. 加载的上下文

- [x] `documents/adr/0029-block-argument-ssa-ir.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `documents/plan/os-language-plan.md` §3 C1
- [x] `documents/06-low-level-design.md`
- [x] `src/ir/ir.h`（现行线性 IR 结构）
- [x] `src/ir/ssa.h` / `src/ir/ssa.c`（第一切片数据结构与固定探针）
- [x] `src/ir/irgen.c` / `src/ir/irgen.h`（降级路径：`lower_function`/`lower_stmt`/`lower_if`/`lower_binary`/`lower_unary`/`lower_return`）
- [x] `src/codegen.c`（`codegen_dump_ssa` 现走 `ssa_probe_structured`）
- [x] `tests/ir_ssa/`（第一切片测试套件）
- [x] `documents/process/task-card.md` / `documents/process/ai-workflow.md`
- [x] `.ai/task-cards/TC-0102-*.md`（第一切片格式与边界参考）

## 5. 允许改动的文件（白名单）

- `src/ir/ssa.h` / `src/ir/ssa.c`（新增/暴露 SSA 构造器 API，替换固定探针 `ssa_probe_structured`）
- `src/ir/irgen.h` / `src/ir/irgen.c`（新增 `irgen_set_ssa_dump` / `irgen_get_ssa`；`GenCtx` 增 SSA 状态；受控子集内同步发射 SSA）
- `src/codegen.c`（`codegen_dump_ssa` 改用真实 `irgen_get_ssa()` 输出）
- `tests/ir_ssa/`（新增真实 if/else 用例；必要时更新既有断言以匹配真实 SSA 命名）
- 受控文档与记录：`documents/07-traceability.md`、`documents/plan/status.md`、`documents/06-low-level-design.md`

## 6. 明确禁止

- **不引入 phi 指令**（决策 1，块参数替代 phi）。
- **不改动任何后端**（`src/backend/**`）。
- **不退役/删除现有线性 IR 结构**；`--ir` 输出与线性 IR 语义保持不变。
- **不做优化 pass**（CSE/DCE/别名/逃逸，决策 5，另开 ADR）。
- **不改 L2 自举前端**（`compiler/src/**`）。
- **SSA 覆盖范围不越出受控子集**（见 §7）：while/for、defer、逻辑短路、调用、结构体/数组/指针、原子、cast、浮点、字符串、内联汇编本切片**不发射 SSA**（线性 IR 照旧）。
- **不修改既有测试的期望值以「放宽」断言**；因观察器从固定探针切换为真实输出的命名变化须在 §11 偏离项显式说明。
- 通用禁止项：不越界改语言语义、不改 x64 ABI、不写内核应用层代码（`atalanta` 范畴）。

## 7. 实现要点

1. `src/ir/ssa.h` / `src/ir/ssa.c`：把第一切片内部 `static` 的构造逻辑提炼为对外构造器 API（如 `ssa_program_new`/`ssa_value_new`/`ssa_func_begin`/`ssa_block_begin`/`ssa_instr_add`/`ssa_term_branch`/`ssa_term_jump`/`ssa_term_return`），删除固定探针 `ssa_probe_structured()`（其职责由真实 `irgen` 降级取代）。块参数展示名沿用 `%arg0`/`%arg1`…，临时值名沿用 `%t0`/`%t1`…，函数名用真实逻辑名。
2. `src/ir/irgen.c`：新增全局 `g_build_ssa` 开关与 `irgen_set_ssa_dump`/`irgen_get_ssa`；`GenCtx` 增 SSA 状态字段（当前 `SsaFunc*`、当前块下标、局部名→当前 `SsaValue` 值环境）。当 `g_build_ssa` 为真时，在**受控子集**内同步发射 SSA：
   - `lower_function`：建 `SsaFunc` 与入口块，函数形参→入口块块参数。
   - `lower_var_decl`/`lower_assign`（标量）：算右侧表达式得 `SsaValue`，发 `IR_MOVE`，更新值环境。
   - `lower_ident`（局部/形参整型载入）：返回值环境中当前 `SsaValue`。
   - `lower_binary`/`lower_unary`（`+ - * / % == != < > <= >=` / `- ~ !`）：发 `IR_BINOP`/`IR_UNOP`。
   - `lower_if`：为 then/else/merge 建块；入口块终结符发 `BRANCH(cond, then, else)`，两侧显式传「分支读到的活跃值」实参；then/else 以 `JUMP(merge, 实参)` 收尾，实参为该分支对「分支后仍活跃的被写变量」的最终 `SsaValue`；merge 块以块参数接收这些活跃值。
   - `lower_return`：发 `RETURN`（带值或不带值）。
   - 受控子集之外的 `lower_*`（调用/结构体/数组/指针/原子/while/defer/逻辑短路等）**不发射 SSA**，线性 IR 照旧。
3. `src/codegen.c`：`codegen_dump_ssa()` 改为调用 `irgen_get_ssa()` 取真实 SSA 程序并 `ssa_print_program` 打印；`irgen_set_ssa_dump(g_dump_ssa)` 在 `irgen_build` 前设置。
4. 固定点保证：`g_build_ssa` 默认关闭，`--ssa` 未开启时 `irgen` 不做任何 SSA 工作，线性 IR 与后端逐字节不变（stage1/stage2 汇编 SHA256 不变）。

## 8. 测试计划（先于实现填写）

- 新增用例：`tests/ir_ssa/test_ssa_real_if.mtm`（真实 if/else + 直行算术 + return，含「分支写、merge 后读」的块参数形态），`tests/ir_ssa/test.ps1` 登记断言 `--ssa` 输出含真实函数名 `@main` 与 `block`/`br`/`jump`/`ret` 稳定 token。
- 红阶段命令与预期失败：`.\test.ps1 -Category ir_ssa -NoReport` —— 当前 `--ssa` 输出固定 `func @probe`，断言 `@main` 失败（`ir_ssa/test_ssa_real_if` 预期 0/1 或 `ssa_expect` 报缺 `@main`）。

## 9. 验收

- [ ] 红阶段：先写用例并看到失败（`.\test.ps1 -Category ir_ssa -NoReport`：`ir_ssa/test_ssa_real_if` 失败，`@main` 缺失）
- [ ] 绿阶段：实现后 `.\test.ps1 -Category ir_ssa -NoReport` 全绿；`.\test.ps1 -NoReport` 全量 **409/409**（原 408 + `ir_ssa` 新增 1）
- [ ] `.\verify.ps1` **VERIFY OK**（文档门禁 0/0/0 + 全量 409/409）
- [ ] `bootstrap` 固定点一致：`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（切片零影响）
- [ ] 受控文档已 `--bump` 且本卡只升一轮
- [ ] 提示音：done
- [ ] DoD 任务级清单全部勾选

## 10. 需要同步的文档

- [ ] `documents/07-traceability.md`（FR-22 观察器：`--ssa` 真实直出 / C1 第二片状态）
- [ ] `documents/plan/status.md`（C1 切片进度、新测试数字）
- [ ] `documents/06-low-level-design.md`（§2.1 标注「切片 2：irgen 直出（受控子集）」）

## 11. 实际改动 / 偏离项（完成后填写）

- **红阶段**：新增 `tests/ir_ssa/test_ssa_real_if.mtm`（真实 if/else + 直行算术 + return），`tests/ir_ssa/test.ps1` 登记 `ssa_expect` 断言 `@main`/`block0`/`br`/`jump`/`ret`；实现前 `--ssa` 输出固定 `@probe`，断言 `@main` 失败。
- **实现**：`src/ir/ssa.c`/`ssa.h` 将第一切片内部 `static` 构造逻辑提炼为对外构造器 API，删除固定探针 `ssa_probe_structured()`；`src/ir/irgen.c`/`irgen.h` 新增 `g_build_ssa` 开关与 `irgen_set_ssa_dump`/`irgen_get_ssa`，在受控子集（直行算术 + if/else + return）内同步双发射线性 IR 与块参数 SSA；`src/codegen.c` 的 `codegen_dump_ssa` 改用 `irgen_get_ssa()` 输出真实函数名与控制流形态。
- **绿阶段**：`.\test.ps1 -Category ir_ssa -NoReport` **2/2**；`.\test.ps1 -NoReport` 全量 **409/409**；`.\verify.ps1` **VERIFY OK**（文档门禁 0/0/0 + 全量 409/409）。
- **固定点**：`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（`14553AE1…8DD047`），切片零影响。
- **偏离项**：观察器从固定探针切换为真实 `irgen` 直出，`--ssa` 输出的函数名/块名/临时名与第一切片固定探针不同（`@probe` → `@main` 等），属计划内命名变化，非放宽断言；无其他偏离。
- **禁止项自查**：未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端、SSA 覆盖未越出受控子集。
