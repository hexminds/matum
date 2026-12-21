---
card_id: TC-0109
title: C1 第五切片——irgen 直出 SSA（聚合类型：数组下标 + 结构体字段 + 结构体值拷贝）
level: L3
status: Done
owner: funnyddq
created: 2026-12-21
related_fr: [FR-22, FR-23]
related_adr: [ADR-0029]
related_task: [C1]
---

# TC-0109 C1 第五切片——`irgen` 直出 SSA（聚合类型：数组下标 + 结构体字段 + 结构体值拷贝）

## 1. 目标

在 TC-0105「控制流与指针标量流」的基础上，把 `--ssa` 双发射从「标量/指针标量 + 控制流」扩展到**聚合类型（数组/结构体）的标量访问与值拷贝**：

1. **数组下标访问**：`a[i]` 读（`IR_LOAD_ARR`）、`a[i] = v` 写（`IR_STORE_ARR`）、`address(a[i])`/`borrow(a[i])`/`borrow_mut(a[i])`（`IR_ELEM_ADDR`）。
2. **结构体字段访问**：`a.b` 读（`IR_ADD_IMM` + `IR_LOAD_IND`，标量字段）、`a.b = v` 写（`IR_ADD_IMM` + `IR_STORE_IND`，标量字段）；嵌套结构体字段（`a.b.c`，`a.b` 为结构体）返回字段地址指针。
3. **结构体值拷贝**：`IR_STRUCT_COPY`（结构体声明初始化、结构体赋值、结构体字段赋值三处）。

**核心边界**：数组/结构体/字符串本身仍**内存驻留**（不进 SSA 值白名单）；本切片只把「从聚合内存读取的标量/指针值」「写入聚合内存的标量值」「聚合基址/元素地址指针」纳入 SSA 值模型，使数组/结构体访问产生的值能参与后续控制流（if/while/短路）的块参数合并。`ssa_scalar_ok` 判定规则不变（聚合类型仍排除）。

**仍不在本切片（各另开卡）**：字符串值（`String` by-value）；`new`/`delete`；defer；内联 asm；原子/易变内建；结构体按值传参/返回（sret）的 SSA 化（`lower_return` 的 `IR_STRUCT_COPY` 不发射 SSA）；数组/结构体的 SSA「聚合值」建模（本切片不把整个数组/结构体建模为 SSA 值）。

## 2. 依据（原文引用）

- ADR-0029（Accepted）决策 2：「`irgen` 直接生成 SSA（而非「先生成线性 IR 再转 SSA」），SSA 构造与类型检查同阶段完成（I-03）。」
- ADR-0029 决策 4：「现有线性 IR 结构在 SSA 落地后退役，迁移期间以受控切片推进（逐前端、逐目标）。」
- 约束 I-03：「类型推断/重载在 irgen 完成；SSA 构造亦在 irgen 完成，发射阶段不做数据流重建。」
- FR-22 需求：「调试输出：`--tokens`、`--ast`、`--ir`，只输出输入文件产生的函数与全局变量」；验收：「三者可同时启用且互不干扰；测试运行器据此生成三份中间表示快照」。
- FR-23 需求：「自举与固定点：`matumc.mtm` 可被 stage0 编译；stage1 与 stage2 汇编 SHA256 一致」。
- 设计章节：`docs/06-low-level-design.md` §2.1、`docs/design/next-gen-architecture.md`。

## 3. 变更级别与理由

L3：继续 ADR-0029 的 SSA 中间端架构性变更。本切片仍仅**新增** SSA 双发射，不改变线性 IR 输出语义；ADR-0029 已 `Accepted`。

## 4. 加载的上下文

- [x] `docs/adr/0029-block-argument-ssa-ir.md`
- [x] `docs/design/next-gen-architecture.md`
- [x] `docs/06-low-level-design.md` §2.1
- [x] `src/ir/ir.h` / `src/ir/ssa.h` / `src/ir/ssa.c`（`ssa_print_program` 打印分支）
- [x] `src/ir/irgen.c`（`ssa_scalar_ok`、`ssa_emit_lea`、`array_place_operand`、`lower_struct_base`、`lower_array_access`、`lower_array_assign`、`lower_unary` 的 `address`/`borrow`/`borrow_mut` 数组元素路径、`lower_field_access`、`lower_field_assign`、`lower_var_decl`/`lower_assign` 的 `IR_STRUCT_COPY` 路径、`lower_return` 的 sret 路径）
- [x] `tests/ir_ssa/`（现有 7 条用例与 `ssa_expect` 断言机制）
- [x] `.ai/task-cards/TC-0105-*.md`（第四切片边界与固定点基线）

## 5. 允许改动的文件（白名单）

- `src/ir/ssa.h` / `src/ir/ssa.c`（`SsaInstr` 复用既有 `lhs`/`rhs`/`args`/`imm` 字段，不改结构；`ssa_print_program` 新增 `load_arr`/`store_arr`/`elem_addr`/`add_imm`/`struct_copy` 渲染分支）
- `src/ir/irgen.c`（`lower_array_access`/`lower_array_assign`/`lower_unary` 数组元素地址路径/`lower_struct_base`/`lower_field_access`/`lower_field_assign`/`lower_var_decl`/`lower_assign` 补 SSA 发射）
- `tests/ir_ssa/`（新增 4 条聚合类型综合用例，`test.ps1` 登记断言）
- 受控文档与记录：`docs/07-traceability.md`、`docs/plan/status.md`、`docs/06-low-level-design.md`

## 6. 明确禁止

- **不引入 phi 指令**（块参数替代 phi）。
- **不改动任何后端**（`src/backend/**`）。
- **不退役/删除现有线性 IR 结构**；`--ir` 输出与线性 IR 语义保持不变。
- **不做优化 pass**（CSE/DCE/别名/逃逸）。
- **不改 L2 自举前端**（`compiler/src/**`）。
- **不把整个数组/结构体/字符串建模为 SSA 值**（保持内存驻留）；`ssa_scalar_ok` 判定规则不变。
- **不做结构体按值传参/返回（sret）的 SSA 化**：`lower_return` 的 sret `IR_STRUCT_COPY` 不发射 SSA。
- **SSA 覆盖不越出本切片边界**（见 §1）：字符串值、`new`/`delete`、defer、asm、原子/易变**本切片不发射 SSA**（线性 IR 照旧）。
- **不修改既有测试的期望值以「放宽」断言**。
- 通用禁止项：不越界改语言语义、不改 x64 ABI、不写内核应用层代码。

## 7. 实现要点

1. `src/ir/ssa.h` / `src/ir/ssa.c` 打印扩展（`ssa_print_program`）：
   - `IR_LOAD_ARR`：`%t = load_arr %arr, %idx`（单结果；lhs=数组基址伪值、rhs=idx）。
   - `IR_STORE_ARR`：`store_arr %arr, %idx, %val`（无结果；三操作数复用 `SsaInstr.args`，同 `IR_CALL` 的 N 实参承载）。
   - `IR_ELEM_ADDR`：`%t = elem_addr %arr, %idx`（单结果 `pointer(elem)`；lhs=数组基址伪值、rhs=idx）。
   - `IR_ADD_IMM`：`%t = add_imm %base, <off>`（单结果 `pointer(field)`；lhs=base、`imm`=字节偏移）。
   - `IR_STRUCT_COPY`：`struct_copy %src, %dst`（无结果；lhs=src 基址、rhs=dst_addr）。
   - 数组/结构体基址以「命名伪值」承载（同 `lea` 的 place，展示名为变量/全局名），保持结构 token（`func @`/`block`/`br`/`jump`/`ret`）稳定。
2. `src/ir/irgen.c` 数组下标：
   - `lower_array_access`：发射线性 `IR_LOAD_ARR` 后，若 `cx->ssa_on` 发射 `load_arr`（result=元素标量、lhs=数组基址伪值（`node->array_access_name`）、rhs=idx），绑定到 `cx->ssa_last`。
   - `lower_array_assign`：发射线性 `IR_STORE_ARR` 后，若 `cx->ssa_on` 发射 `store_arr`（无 result，args=[数组基址伪值, idx, val]）。
   - `lower_unary` 的 `address`/`borrow`/`borrow_mut` 数组元素路径（两处 `IR_ELEM_ADDR`）：发射线性指令后补 `elem_addr`（result=`pointer(elem)`、lhs=数组基址伪值、rhs=idx），绑定到 `cx->ssa_last`。
3. `src/ir/irgen.c` 结构体字段：
   - `lower_struct_base`：SSA 下须为基址产生 SSA 指针值——值类型结构体局部/全局走 `ssa_emit_lea`；指针类型结构体变量/字段/dereference 走已存在的指针标量值（`lower_expr`/`lower_ident` 已绑定到 `cx->ssa_last`）。
   - `lower_field_access`：发射线性 `IR_ADD_IMM` 后补 `add_imm`（result=`pointer(ft)`、lhs=base、`imm`=off），绑定到 `cx->ssa_last`；标量字段的 `IR_LOAD_IND` 后补 `load_ind`（result=字段标量），绑定到 `cx->ssa_last`；结构体字段（`ft == TYPE_STRUCT`）返回 `add_imm` 的指针值（供嵌套字段链继续）。
   - `lower_field_assign`：发射线性 `IR_ADD_IMM` 后补 `add_imm`；标量字段的 `IR_STORE_IND` 后补 `store_ind`（无 result，lhs=addr、rhs=val，镜像 `lower_deref_assign`）。
4. `src/ir/irgen.c` 结构体值拷贝（三处 `IR_STRUCT_COPY`）：
   - `lower_var_decl` / `lower_assign` / `lower_field_assign` 的 `IR_STRUCT_COPY` 路径：若 `cx->ssa_on` 发射 `struct_copy`（无 result，lhs=src 基址指针值、rhs=dst_addr 指针值）；`lower_var_decl`/`lower_assign` 的 `dst_addr` 由 `emit_lea` 生成，需补 `ssa_emit_lea`。
5. 守卫与边界：全部新增逻辑由 `if (cx->ssa_on)` 守卫；`ssa_scalar_ok` 不变（聚合类型仍排除）；`lower_return` 的 sret `IR_STRUCT_COPY` 不发射 SSA。
6. 固定点保证：`g_build_ssa` 默认关闭；`--ssa` 未开启时全部新增逻辑不执行，线性 IR 与后端逐字节不变（stage1/stage2 汇编 SHA256 不变）。

## 8. 测试计划（先于实现填写）

- 新增用例（4 个，`tests/ir_ssa/` + `test.ps1` 登记 `ssa_expect` 断言）：
  1. `test_ssa_array.mtm`：数组下标读写 + 元素地址——`let a: i32 [4]`、`a[0] = 1`、`let x = a[0]`、`let p: pointer(i32) = address(a[1])`、`dereference(p)`；断言 `--ssa` 含 `store_arr`/`load_arr`/`elem_addr`/`lea`/`ret`。
  2. `test_ssa_struct_field.mtm`：结构体标量字段读写 + 嵌套——`struct Inner { value: i32 }`、`struct Point { x: i32; y: i32; inner: Inner }`、`p.x = 1`、`p.inner.value = 3`、`let s = p.x + p.y + p.inner.value`；断言 `--ssa` 含 `add_imm`/`store_ind`/`load_ind`/`lea`/`ret`。
  3. `test_ssa_struct_copy.mtm`：结构体声明初始化拷贝 + 赋值——`let p: Point`（字段赋值后）、`let q: Point = p`、`q.x = q.x + 10`；断言 `--ssa` 含 `struct_copy`/`add_imm`/`store_ind`/`ret`。
  4. `test_ssa_agg_flow.mtm`：聚合访问喂入控制流——数组在 `while` 循环内下标赋值、结构体字段读喂入 `if` 条件；断言 `--ssa` 含 `store_arr`/`load_arr`/`add_imm`/`block`/`br`/`jump`/`ret`，且标量值经块参数合并。
- 红阶段命令与预期失败：`.\test.ps1 -Category ir_ssa -NoReport`——当前 `--ssa` 对数组下标/结构体字段/结构体拷贝不发射 SSA，断言新 token（`load_arr`/`store_arr`/`elem_addr`/`add_imm`/`struct_copy`）失败。

## 9. 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category ir_ssa -NoReport`：新 4 用例失败）
- [x] 绿阶段：实现后 `.\test.ps1 -Category ir_ssa -NoReport` 全绿；`.\test.ps1 -NoReport` 全量 **451/451**（原 447 + `ir_ssa` 新增 4）
- [x] `.\verify.ps1` **VERIFY OK**（文档门禁 0/0/0 + 全量 451/451）
- [x] `bootstrap` 固定点一致：`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（切片零影响）
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 10. 需要同步的文档

- [x] `docs/07-traceability.md`（FR-22 观察器：`--ssa` 覆盖更新）
- [x] `docs/plan/status.md`（C1 切片进度、新测试数字 451）
- [x] `docs/06-low-level-design.md`（§2.1 标注「切片 5：聚合类型（数组下标/结构体字段/结构体值拷贝）」）

## 11. 实际改动 / 偏离项（完成后填写）

### 实际改动

- **实现（`ssa.h`/`ssa.c` 打印扩展）**：`ssa_print_program` 新增 `load_arr`/`store_arr`/`elem_addr`/`add_imm`/`struct_copy` 渲染分支（对应 `IR_LOAD_ARR`/`IR_STORE_ARR`/`IR_ELEM_ADDR`/`IR_ADD_IMM`/`IR_STRUCT_COPY`），复用既有 `SsaInstr` 的 `lhs`/`rhs`/`args`/`imm` 字段承载操作数，不改结构。
- **实现（`irgen.c`）**：`lower_array_access`（`IR_LOAD_ARR`→`load_arr`）、`lower_array_assign`（`IR_STORE_ARR`→`store_arr`）、`lower_unary` 的 `address`/`borrow`/`borrow_mut` 数组元素路径（`IR_ELEM_ADDR`→`elem_addr`）、`lower_struct_base`（为聚合基址产生 SSA 指针值）、`lower_field_access`（`IR_ADD_IMM`→`add_imm` + 标量 `IR_LOAD_IND`→`load_ind`，嵌套结构体字段返回 `add_imm` 指针值）、`lower_field_assign`（`add_imm` + `IR_STORE_IND`→`store_ind`）、`lower_var_decl`/`lower_assign`/`lower_field_assign` 的 `IR_STRUCT_COPY`→`struct_copy`。全部由 `if (cx->ssa_on)` 守卫；`ssa_scalar_ok` 判定不变（聚合类型仍排除）；`lower_return` 的 sret `IR_STRUCT_COPY` 不发射 SSA。
- **测试**：`tests/ir_ssa/` 新增 `test_ssa_array`/`test_ssa_struct_field`/`test_ssa_struct_copy`/`test_ssa_agg_flow` 4 条综合用例，`test.ps1` 登记 `ssa_expect` 断言。
- **绿阶段**：`.\test.ps1 -Category ir_ssa -NoReport` **11/11**；`.\test.ps1 -NoReport` 全量 **451/451**；`.\verify.ps1` **VERIFY OK**（文档门禁 0/0/0 + 全量 451/451）。
- **固定点**：`--ssa` 未开启时 `stage1.asm` == `stage2.asm`（SHA256 `14553AE1…8DD047`，与 TC-0108 一致），L2 自举 12 模块固定点一致，切片零影响。
- **禁止项自查**：未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端、未把聚合/字符串建模为 SSA 值、`ssa_scalar_ok` 不变、sret 路径不发射 SSA、SSA 覆盖未越出本切片边界。

### 偏离项

- 无功能性偏离。受控文档按规则各升一轮：`06-low-level-design.md` 0.31→0.32、`07-traceability.md` 0.47→0.48、`status.md` 0.123→0.124。
- 备注（非本切片引入）：`.\verify.ps1 -Bootstrap` 的 L2 全量复验在 git 依赖获取套件偶发 `git commit failed (exit=1)`。根因为预先存在的测试夹具非幂等——`verify.ps1`/`build.ps1`/`test.ps1` 经 `&` 调用同进程运行（`$PID` 不变），第二次全量测试（L2 复验）复用同一 `git-<PID>` 工作目录，夹具已提交致「nothing to commit」。git 套件单独运行 8/8 全绿、`.\verify.ps1`（文档门禁 + 全量）VERIFY OK，均与本切片无关。
