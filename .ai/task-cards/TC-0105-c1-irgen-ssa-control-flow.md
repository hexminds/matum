---
card_id: TC-0105
title: C1 第四切片——irgen 直出 SSA（控制流与指针标量流：指针 + 调用 + 循环 + 逻辑短路）
level: L3
status: Done
owner: funnyddq
created: 2026-12-20
related_fr: [FR-22, FR-23]
related_adr: [ADR-0029]
related_task: [C1]
---

# TC-0105 C1 第四切片——`irgen` 直出 SSA（控制流与指针标量流）

## 1. 目标

在 TC-0104「标量完备化（浮点 + 一元 + cast）」的基础上，把 `--ssa` 双发射从「标量直行 + if/else + return」扩展到**四项控制流与指针标量流**：

1. **指针标量流**：`pointer(T)` 与 `function(...)`（函数指针）类型纳入 SSA 值白名单；`null` 字面量、`address()`（`IR_LEA`）、`dereference()`（`IR_LOAD_IND` / 赋值侧 `IR_STORE_IND`，标量元素）、指针算术 `p + i`（`IR_PTR_ADD`）、指针比较 `==`/`!=`（`IR_BINOP` + `IRF_WIDE`）、指针↔整型 cast。
2. **函数调用**：直接/间接调用（`IR_CALL`）——标量返回值（整型/布尔/枚举/浮点/指针/函数指针）与 void 返回均发射 SSA；`SsaInstr` 扩展实参列表承载 N 个实参。
3. **循环**：`while`（语言当前仅有 `while` 循环关键字，无 `for`）——header/body/exit 三块结构，循环携带变量经 header 块参数合并（entry + 回边）；`break`/`continue` 发射到 exit/header 的块参数 jump。
4. **逻辑短路**：`&&`/`||` 分支式降级，结果值（0/1）经 join 块参数合并，短路语义与线性 IR 的 `JZ` 一致（右侧块仅在必要时进入）。

线性 IR 与后端仍完全不动、不退役，固定点零影响；SSA 仅在 `--ssa` 开启时构建。

**仍不在本切片（各另开卡）**：结构体值 / 数组值 / 字符串值（by-value 聚合类型）；结构体字段访问（`a.b` 读/写）；数组下标（`a[i]` 聚合索引语义，`lower_array_access` 的 `IR_LOAD_ARR`）；`new`/`delete`；defer；内联 asm；原子/易变内建。

## 2. 依据（原文引用）

- ADR-0029（Accepted）决策 2：「`irgen` 直接生成 SSA（而非「先生成线性 IR 再转 SSA」），SSA 构造与类型检查同阶段完成（I-03）。」
- ADR-0029 决策 4：「现有线性 IR 结构在 SSA 落地后退役，迁移期间以受控切片推进（逐前端、逐目标）。」
- 约束 I-03：「类型推断/重载在 irgen 完成；SSA 构造亦在 irgen 完成，发射阶段不做数据流重建。」
- FR-22 需求：「调试输出：`--tokens`、`--ast`、`--ir`，只输出输入文件产生的函数与全局变量」；验收：「三者可同时启用且互不干扰；测试运行器据此生成三份中间表示快照」。
- FR-23 需求：「自举与固定点：`matumc.mtm` 可被 stage0 编译；stage1 与 stage2 汇编 SHA256 一致」。
- 设计章节：`docs/06-low-level-design.md` §2.1、`docs/design/next-gen-architecture.md`。

## 3. 变更级别与理由

L3：继续 ADR-0029 的 SSA 中间端架构性变更。本切片仍仅**新增** SSA 双发射（含 `SsaInstr` 扩展实参列表 `args`/`arg_count` 与打印对 `call`/单操作数 load/lea 的渲染），不改变线性 IR 输出语义；ADR-0029 已 `Accepted`。

## 4. 加载的上下文

- [x] `docs/adr/0029-block-argument-ssa-ir.md`
- [x] `docs/design/next-gen-architecture.md`
- [x] `docs/06-low-level-design.md` §2.1
- [x] `src/ir/ir.h` / `src/ir/ssa.h` / `src/ir/ssa.c`
- [x] `src/ir/irgen.c`（`ssa_scalar_ok`、`ssa_bind_local`、`ssa_snapshot_env`/`ssa_merge_envs`/`ssa_enter_block`/`ssa_args_for_keys`、`lower_unary` 的 `address`/`dereference` 路径、`lower_binary` 指针比较/指针算术路径、`lower_deref_assign`、`lower_cast`、`lower_call`/`lower_call_expr`、`lower_while`、`lower_logical`、`lower_stmt` 的 `AST_CONTINUE`/`AST_BREAK`、`lower_return`）
- [x] `tests/ir_ssa/`
- [x] `.ai/task-cards/TC-0103-*.md`、`.ai/task-cards/TC-0104-*.md`（受控子集边界与固定点基线）

## 5. 允许改动的文件（白名单）

- `src/ir/ssa.h` / `src/ir/ssa.c`（`SsaInstr` 增 `SsaValue *args; int arg_count;`；新增 `ssa_block_add_call` 构造器；打印扩展：`call`、单操作数 `load_ind`/`lea`、`store_ind`、`ptr_add` 渲染）
- `src/ir/irgen.c`（`ssa_scalar_ok` 扩展指针/函数指针；`AST_NULL` 常量发射；`lower_unary` 的 `address`/`dereference` 补 SSA；`lower_binary` 指针比较/指针算术补 SSA；`lower_deref_assign` 补 SSA；`lower_cast` 指针↔整型补 SSA；`lower_call`/`lower_call_expr` 补 SSA；`lower_while` 补 SSA 三块结构；`lower_logical` 补 SSA 分支短路；`lower_stmt` 的 `AST_CONTINUE`/`AST_BREAK` 补 SSA jump；`GenCtx` 增循环 SSA 上下文字段）
- `tests/ir_ssa/`（新增指针/调用/循环/短路用例，`test.ps1` 登记断言）
- 受控文档与记录：`docs/07-traceability.md`、`docs/plan/status.md`、`docs/06-low-level-design.md`

## 6. 明确禁止

- **不引入 phi 指令**（块参数替代 phi）。
- **不改动任何后端**（`src/backend/**`）。
- **不退役/删除现有线性 IR 结构**；`--ir` 输出与线性 IR 语义保持不变。
- **不做优化 pass**（CSE/DCE/别名/逃逸）。
- **不改 L2 自举前端**（`compiler/src/**`）。
- **SSA 覆盖不越出本切片边界**（见 §1）：结构体/数组/字符串值、字段访问、数组下标、`new`/`delete`、defer、asm、原子/易变**本切片不发射 SSA**（线性 IR 照旧）。
- **不修改既有测试的期望值以「放宽」断言**；`SsaInstr` 结构扩展与 `ssa_block_add_instr` 调用点变化属计划内，须在 §11 偏离项显式说明。
- 通用禁止项：不越界改语言语义、不改 x64 ABI、不写内核应用层代码。

## 7. 实现要点

1. `src/ir/ssa.h` / `src/ir/ssa.c`：
   - `SsaInstr` 增 `SsaValue *args; int arg_count;`（用于 `IR_CALL` 承载 N 实参；`lhs`/`rhs` 保留给 ≤2 操作数指令）。
   - 新增 `ssa_block_add_call(SsaBlock *blk, const char *callee, VarType ret_type, SsaValue result, int has_result, const SsaValue *args, int arg_count)`，回填 `op=IR_CALL`、`text=callee`、`args`/`arg_count`。
   - `ssa_free_program` 补 `free(blk->instrs[i].args)`（逐指令释放 args 数组）。
   - 打印扩展：`IR_CALL` 渲染 `%t = call @name(%a0, %a1, …)`（无返回 `call @name(…)`）；单操作数非 unop/cast 指令（`IR_LOAD_IND`、`IR_LEA`）渲染 `%t = load_ind %addr` / `%t = lea %place`（当前打印只对 `IR_UNOP`/`IR_CAST` 输出 lhs，须补单操作数分支）；`IR_PTR_ADD` 渲染 `%t = ptr_add %ptr, %idx`；`IR_STORE_IND`（无返回、双操作数）沿既有 `has_rhs` 分支渲染 `store_ind %addr, %value`。结构 token（`func @`/`block`/`br`/`jump`/`ret`）保持稳定。
2. `src/ir/irgen.c` 指针标量流：
   - `ssa_scalar_ok` 判定扩展为 `type_is_integer(t) || t == TYPE_BOOL || t == TYPE_ENUM || is_float_type(t) || type_is_pointer(t) || type_is_fn(t)`（结构体/数组/字符串仍排除）。
   - `lower_expr` 的 `AST_NULL`：发射常量 `SsaValue`（`type`=目标指针类型；以 `imm=0` 常量表达，绑定到 `cx->ssa_last`）。
   - `lower_unary` 的 `address` 路径：`lower_expr` 取基址后发 `IR_LEA`，`text="lea"`、result `type=pointer(T)`。
   - `lower_unary` 的 `dereference` 路径：`lower_expr` 取指针后发 `IR_LOAD_IND`，`text="load_ind"`、result `type=pointee`（标量元素）。
   - `lower_deref_assign`：发 `IR_STORE_IND`（无 result），lhs=地址、rhs=值。
   - `lower_binary` 指针比较路径（`==`/`!=`）：发 `IR_BINOP`，`text=op`、`type=TYPE_I32`（对齐线性 IR 的 `TYPE_BOOL` 约定）、`flags=IRF_WIDE`。
   - `lower_binary` 指针算术路径（`p + i`）：发 `IR_PTR_ADD`，result `type=pointer(T)`，lhs=ptr、rhs=idx、`imm=scale`。
   - `lower_cast` 指针↔整型转换路径：发 `IR_CAST`，`text="cast"`、result `type=target`、`flags=IRC_CAST`。
3. `src/ir/irgen.c` 函数调用：
   - `lower_call` / `lower_call_expr`（直接/间接）：构建线性 `IR_CALL` 时若 `cx->ssa_on`，收集各实参的 `SsaValue`（在 `lower_expr` 降级实参时捕获 `cx->ssa_last`）到数组，发射 `ssa_block_add_call(...)`。
   - 标量返回：result=新 `SsaValue`（`type`=返回类型），绑定到 `cx->ssa_last`；void 返回：`has_result=0`。
   - 结构体返回（sret）本切片不发射 SSA（聚合类型越界）。
4. `src/ir/irgen.c` 循环：
   - `lower_while` SSA 路径：三块结构——header 块参数=循环携带键集（entry 快照 ∪ 回边快照，复用 `ssa_merge_envs`/`ssa_args_for_keys`）；header 内求 `cond` + `emit_tobool`，`ssa_term_branch(cond, body(...), exit(...))`；body 块 `ssa_enter_block` 进入、降级 body、末尾 `ssa_term_jump(header, 回边实参)`；exit 块 `ssa_enter_block` 进入、继续降级后续语句。
   - `GenCtx` 增循环 SSA 上下文（与既有 `while_labels`/`while_depth` 并行）：`while_ssa_header`/`while_ssa_exit`/`while_ssa_keys`，供 `AST_CONTINUE`（jump 到 header）与 `AST_BREAK`（jump 到 exit）发射块参数 jump（以当前 `cx->ssa_env` 快照对齐键集）。
   - 语言当前仅有 `while` 循环（无 `for`），无需额外处理其它循环形态。
5. `src/ir/irgen.c` 逻辑短路：
   - `lower_logical` SSA 路径：分支式降级，形如 if/else 但结果值（`TYPE_I32` 0/1）经 join 块参数合并——左操作数求值 + `emit_tobool`，`ssa_term_branch(lt, 短路边, 右侧边)`；短路边置结果常量（`&&`→0、`||`→1）并入 join；右侧边求右操作数 + `emit_tobool` 后按结果并入 join（`&&`/`||` 的右真假分支）；join 块以块参数承载结果值与其余活跃值。
   - 短路语义与线性 IR 的 `IR_JZ` 一致（右侧块仅在必要时进入），`--ir` 输出不变。
6. 固定点保证：`g_build_ssa` 默认关闭；`--ssa` 未开启时全部新增逻辑由 `if (cx->ssa_on)` 守卫，线性 IR 与后端逐字节不变（stage1/stage2 汇编 SHA256 不变）。

## 8. 测试计划（先于实现填写）

- 新增用例（4 个，`tests/ir_ssa/` + `test.ps1` 登记 `ssa_expect` 断言）：
  1. `test_ssa_ptr.mtm`：指针值模型——`let p: pointer(i32) = address(x)`、`let v = dereference(p)`、`p = p + 1`、`p == null`、`cast(pointer(i32), n)`；断言 `--ssa` 含 `@main`、`lea`/`load_ind`/`ptr_add`/`br`/`ret`。
  2. `test_ssa_call.mtm`：直接调用 `add(a, b)` + 间接调用（函数指针变量）；断言 `--ssa` 含 `call`、`@main`、`ret`。
  3. `test_ssa_loop.mtm`：`while` 累加循环（loop-carried 变量）+ `break`/`continue`；断言 `--ssa` 含 `block`/`br`/`jump`（回边）/`ret`，且 header 块参数承载循环携带值。
  4. `test_ssa_shortcircuit.mtm`：`&&`/`||` 短路表达式；断言 `--ssa` 含 `br`/`jump`/`ret`，结果值经 join 块参数合并。
- 红阶段命令与预期失败：`.\test.ps1 -Category ir_ssa -NoReport`——当前 `--ssa` 对指针/调用/循环/短路不发射 SSA，断言新 token（`lea`/`call`/循环回边 `jump`）失败。

## 9. 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category ir_ssa -NoReport`：新 4 用例失败）
- [x] 绿阶段：实现后 `.\test.ps1 -Category ir_ssa -NoReport` 全绿；`.\test.ps1 -NoReport` 全量 **414/414**（原 410 + `ir_ssa` 新增 4）
- [x] `.\verify.ps1` **VERIFY OK**（文档门禁 0/0/0 + 全量 414/414）
- [x] `bootstrap` 固定点一致：`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（切片零影响）
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 10. 需要同步的文档

- [x] `docs/07-traceability.md`（FR-22 观察器：`--ssa` 覆盖更新）
- [x] `docs/plan/status.md`（C1 切片进度、新测试数字 414）
- [x] `docs/06-low-level-design.md`（§2.1 标注「切片 4：控制流与指针标量流（指针/调用/循环/短路）」）

## 11. 实际改动 / 偏离项（完成后填写）

### 实际改动
- **实现**：`src/ir/ssa.h`/`ssa.c` 的 `SsaInstr` 增 `SsaValue *args; int arg_count;` 字段，新增 `ssa_block_add_call` 构造器并在 `ssa_free_program` 逐指令释放 `args`；打印扩展 `call`/单操作数 `load_ind`/`lea`/`store_ind`/`ptr_add` 渲染。`src/ir/irgen.c` 的 `ssa_scalar_ok` 扩展指针/函数指针类型，补 `AST_NULL` 常量发射、`lower_unary` 的 `address`（`IR_LEA`）/`dereference`（`IR_LOAD_IND`）路径、`lower_binary` 指针比较/指针算术（`IR_PTR_ADD`）路径、`lower_deref_assign`（`IR_STORE_IND`）、`lower_cast` 指针↔整型、`lower_call`/`lower_call_expr`（`IR_CALL` 承载 N 实参）、`lower_while`（header/body/exit 三块结构 + 回边块参数 jump）、`lower_logical`（`&&`/`||` 分支式短路 + join 块参数合并结果值）、`lower_stmt` 的 `AST_CONTINUE`/`AST_BREAK` SSA jump；`GenCtx` 增循环 SSA 上下文字段（`while_ssa_header`/`while_ssa_exit`/`while_ssa_keys`）。
- **测试**：`tests/ir_ssa/` 新增 `test_ssa_ptr`/`test_ssa_call`/`test_ssa_loop`/`test_ssa_shortcircuit` 4 条，`test.ps1` 登记 `ssa_expect` 断言。
- **绿阶段**：`.\test.ps1 -Category ir_ssa -NoReport` **7/7**；`.\test.ps1 -NoReport` 全量 **414/414**；`.\verify.ps1` **VERIFY OK**（文档门禁 0/0/0 + 全量 414/414）。
- **固定点**：`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（`14553AE1…8DD047`），切片零影响。
- **禁止项自查**：未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端、SSA 覆盖未越出本切片边界（结构体/数组/字符串值、字段访问、数组下标、`new`/`delete`、defer、asm、原子/易变仍不发射 SSA）。

### 偏离项
- `SsaInstr` 结构扩展（增 `args`/`arg_count`）与 `ssa_block_add_instr` 调用点变化属计划内（§6 已明示），未修改既有测试期望值以放宽断言；无其他偏离。
