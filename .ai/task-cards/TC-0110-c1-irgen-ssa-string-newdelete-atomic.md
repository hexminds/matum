---
card_id: TC-0110
title: C1 第六切片——irgen 直出 SSA（String by-value + new/delete + 原子/易变内建）
level: L3
status: Done
owner: funnyddq
created: 2026-12-21
related_fr: [FR-22, FR-23]
related_adr: [ADR-0029]
related_task: [C1]
---

# TC-0110 C1 第六切片——`irgen` 直出 SSA（String by-value + `new`/`delete` + 原子/易变内建）

## 1. 目标

在 TC-0109「聚合类型标量访问与值拷贝」的基础上，把 `--ssa` 双发射补全 C1 最后一组标量发射缺口：

1. **String by-value**：字符串字面量（`AST_STRING` → `String` 常量，`ssa_value_new(TYPE_STRING, ...)`）+ 字符串内建 `__str_len`/`__str_slice`（`IR_INTRINSIC`，`ssa_block_add_instr_args` 承载 N 实参）。`ssa_scalar_ok` 白名单扩展至包含 `TYPE_STRING`。
2. **`new`/`delete`**：`new T`（`IR_NEW` → `new`，`imm`=结构体总大小 `sz`，结果 `pointer(T)` 入 SSA 值模型）、`delete p`（`IR_DELETE` → `delete`，无结果，lhs=指针值）。
3. **原子/易变内建**：`volatile_read`/`volatile_write`（`IR_LOAD_IND`/`IR_STORE_IND` + `IRF_VOLATILE` → `load_ind.volatile`/`store_ind.volatile`）、`atomic_load`/`atomic_store`（`IR_LOAD_IND`/`IR_STORE_IND` + `IRF_ATOMIC` → `load_ind.atomic`/`store_ind.atomic`）、`atomic_fetch_add`（`IR_ATOMIC_FETCH_ADD` → `atomic_fetch_add`）、`atomic_exchange`（`IR_ATOMIC_EXCHANGE` → `atomic_exchange`）、`atomic_compare_exchange`（`IR_ATOMIC_CMPXCHG` → `atomic_compare_exchange`，结果 `bool`）、`memory_barrier`（`IR_FENCE` → `fence`）。

**核心边界**：字符串/类实例本身仍**内存驻留**（不进 SSA 值白名单）；本切片只把「字符串字面量产生的 `String` 常量值」「字符串内建返回的 `String`/`int` 标量值」「`new` 返回的 `pointer(T)` 指针值」「原子/易变 load 读出的标量值」纳入 SSA 值模型，使它们能参与后续控制流（if/while/短路）的块参数合并。`ssa_scalar_ok` 判定规则仅新增 `TYPE_STRING` 一项（聚合类型仍排除）。

**仍不在本切片（各另开卡）**：普通函数的 `String` 实参 by-value 传参（`build_call_args` 的 `String` 普通实参不在本切片 SSA 范围）；defer；内联 asm；结构体按值传参/返回（sret）的 SSA 化。

## 2. 依据（原文引用）

- ADR-0029（Accepted）决策 2：「`irgen` 直接生成 SSA（而非「先生成线性 IR 再转 SSA」），SSA 构造与类型检查同阶段完成（I-03）。」
- ADR-0029 决策 4：「现有线性 IR 结构在 SSA 落地后退役，迁移期间以受控切片推进（逐前端、逐目标）。」
- 约束 I-03：「类型推断/重载在 irgen 完成；SSA 构造亦在 irgen 完成，发射阶段不做数据流重建。」
- FR-22 需求：「调试输出：`--tokens`、`--ast`、`--ir`，只输出输入文件产生的函数与全局变量」；验收：「三者可同时启用且互不干扰；测试运行器据此生成三份中间表示快照」。
- FR-23 需求：「自举与固定点：`matumc.mtm` 可被 stage0 编译；stage1 与 stage2 汇编 SHA256 一致」。
- FR-30（原子/易变/屏障内建源自 ADR-0024/ADR-0025，本切片仅补其 SSA 观察，不改语义）。
- 设计章节：`docs/06-low-level-design.md` §2.1。

## 3. 变更级别与理由

L3：继续 ADR-0029 的 SSA 中间端架构性变更。本切片仍仅**新增** SSA 双发射，不改变线性 IR 输出语义；ADR-0029 已 `Accepted`。

## 4. 加载的上下文

- [x] `docs/adr/0029-block-argument-ssa-ir.md`
- [x] `docs/06-low-level-design.md` §2.1
- [x] `src/ir/ir.h` / `src/ir/ssa.h` / `src/ir/ssa.c`（`ssa_print_program` 打印分支）
- [x] `src/ir/irgen.c`（`ssa_scalar_ok`、`lower_expr` 的 `AST_STRING` 分支、`lower_intrinsic`、`lower_new`、`lower_stmt` 的 `AST_DELETE` 分支、`lower_volatile_read`/`lower_volatile_write`、`lower_atomic_load`/`lower_atomic_store`/`lower_atomic_fetch_add`/`lower_atomic_exchange`/`lower_atomic_cmpxchg`/`lower_memory_barrier`）
- [x] `tests/ir_ssa/`（现有 11 条用例与 `ssa_expect` 断言机制）
- [x] `.ai/task-cards/TC-0109-*.md`（第五切片边界与固定点基线）

## 5. 允许改动的文件（白名单）

- `src/ir/ssa.c`（`ssa_print_program` 新增 `IR_INTRINSIC`/`IR_DELETE`/`IR_ATOMIC_CMPXCHG` 渲染分支 + `IRF_VOLATILE`/`IRF_ATOMIC` 后缀标记；不改 `SsaInstr` 结构）
- `src/ir/irgen.c`（`ssa_scalar_ok` 扩展 `TYPE_STRING`、`intrinsic_ssa_name` 辅助 + `lower_intrinsic` 双发射、`AST_STRING` 字面量双发射、`lower_new`/`AST_DELETE` 双发射、六个原子/易变/屏障内建双发射）
- `tests/ir_ssa/`（新增 3 条综合用例，`test.ps1` 登记断言）
- 受控文档与记录：`docs/07-traceability.md`、`docs/plan/status.md`、`docs/06-low-level-design.md`

## 6. 明确禁止

- **不引入 phi 指令**（块参数替代 phi）。
- **不改动任何后端**（`src/backend/**`）。
- **不退役/删除现有线性 IR 结构**；`--ir` 输出与线性 IR 语义保持不变。
- **不做优化 pass**（CSE/DCE/别名/逃逸）。
- **不改 L2 自举前端**（`compiler/src/**`）。
- **不把整个字符串/类实例建模为 SSA 值**（保持内存驻留）；`ssa_scalar_ok` 仅新增 `TYPE_STRING` 一项，聚合类型仍排除。
- **不做普通函数 `String` 实参 by-value 传参的 SSA 化**：`build_call_args` 的 `String` 普通实参不发射 SSA。
- **不改原子/易变/屏障内建的语义、宽度、诊断或后端发射**（ADR-0024/ADR-0025 已收口，本切片只补 SSA 观察）。
- **不修改既有测试的期望值以「放宽」断言**。
- 通用禁止项：不越界改语言语义、不改 x64 ABI、不写内核应用层代码。

## 7. 实现要点

1. `src/ir/irgen.c` 白名单扩展：`ssa_scalar_ok` 新增 `TYPE_STRING`（与整型/布尔/枚举/浮点 f32/f64/指针/函数指针并列）。
2. String 字面量与内建：
   - `lower_expr` 的 `AST_STRING` 分支：`cx->ssa_on && ssa_scalar_ok(TYPE_STRING)` 时 `ssa_value_new(g_ssa_prog, TYPE_STRING, node->value)`（以字面量文本为展示名），绑定到 `cx->ssa_last`。
   - 新增 `intrinsic_ssa_name(id)`（`IRI_STR_LEN → "str_len"`、`IRI_STR_SLICE → "str_slice"`）；`lower_intrinsic` 发射 `IR_INTRINSIC` 后，若 `ssa_ok && node->arg_count <= 8 && ssa_scalar_ok(rt)` 则 `ssa_block_add_instr_args(..., IR_INTRINSIC, intrinsic_ssa_name(id), rt, res, 1, ssa_args, node->arg_count)`，绑定 `cx->ssa_last`；否则 `cx->ssa_last = ssa_invalid()`。
3. `new`/`delete`：
   - `lower_new` 发射 `IR_NEW` 后 `ssa_block_add_instr(..., IR_NEW, "new", pointer(TYPE_STRUCT), res, 1, ..., sz /* imm */, 0)`，`sz = struct_registry_total_size(cls)`，绑定 `cx->ssa_last`。
   - `lower_stmt` 的 `AST_DELETE` 分支发射 `IR_DELETE` 后，`ssa_block_add_instr(..., IR_DELETE, "delete", pt, ssa_invalid(), 0, ssa_ptr, ...)`（无结果，lhs=指针值）。
4. 原子/易变/屏障内建（均 `if (cx->ssa_on && ...)` 守卫，复用既有 `ssa_scalar_ok`/`ssa_value_valid` 判定）：
   - `volatile_read`/`atomic_load`：`IR_LOAD_IND`（`in->flags |= IRF_VOLATILE`/`IRF_ATOMIC`）后补 `load_ind`（result=pointee 标量、`flags=in->flags`），绑定 `cx->ssa_last`。
   - `volatile_write`/`atomic_store`：`IR_STORE_IND`（flags 同上）后补 `store_ind`（无结果，lhs=ptr、rhs=val、`flags=in->flags`）。
   - `atomic_fetch_add`：`IR_ATOMIC_FETCH_ADD` 后补 `atomic_fetch_add`（result=旧值，lhs=ptr、rhs=delta）。
   - `atomic_exchange`：`IR_ATOMIC_EXCHANGE` 后补 `atomic_exchange`（result=旧值，lhs=ptr、rhs=val）。
   - `atomic_cmpxchg`：`IR_ATOMIC_CMPXCHG` 后补 `atomic_compare_exchange`（result=`bool`，`ssa_block_add_instr_args` 承载 [ptr, expected, desired] 三操作数）。
   - `memory_barrier`：`IR_FENCE` 后补 `fence`（无结果）。
5. `src/ir/ssa.c` 打印扩展（`ssa_print_program`）：
   - `IR_INTRINSIC`：函数调用式渲染（`str_len %a`、`str_slice %a, %b, %c`）。
   - `IR_DELETE`：`delete %p`。
   - `IR_ATOMIC_CMPXCHG`：`atomic_compare_exchange %p, %expected, %desired`。
   - `IRF_VOLATILE`/`IRF_ATOMIC` 标志位：`load_ind`/`store_ind` 指令追加 `.volatile`/`.atomic` 后缀。
6. 固定点保证：`g_build_ssa` 默认关闭；`--ssa` 未开启时全部新增逻辑不执行，线性 IR 与后端逐字节不变（stage1/stage2 汇编 SHA256 不变）。

## 8. 测试计划（先于实现填写）

- 新增用例（3 个，`tests/ir_ssa/` + `test.ps1` 登记 `ssa_expect` 断言）：
  1. `test_ssa_string.mtm`：`let a: String = "hello"`、`let n: int = __str_len(a)`、`let c: String = __str_slice(a, 1, 3)`；断言 `--ssa` 含 `@main`/`hello`/`str_len`/`str_slice`/`ret`。
  2. `test_ssa_new_delete.mtm`：`class Point { x: int; y: int }`、`let p: pointer(Point) = new Point`、`p.x = 3`、`p.y = 4`、`let s = p.x + p.y`、`delete p`；断言 `--ssa` 含 `@main`/`new`/`delete`/`load_ind`/`store_ind`/`ret`。
  3. `test_ssa_atomic_volatile.mtm`：`atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`volatile_write`/`volatile_read`/`memory_barrier` 全量覆盖；断言 `--ssa` 含 `@main`/`load_ind.atomic`/`store_ind.atomic`/`load_ind.volatile`/`store_ind.volatile`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`fence`/`ret`。
- 红阶段命令与预期失败：`.\test.ps1 -Category ir_ssa -NoReport`——当前 `--ssa` 对 String 字面量/内建、`new`/`delete`、原子/易变内建不发射 SSA，断言新 token 失败。

## 9. 验收

- [x] 红阶段：先写用例并看到失败
- [x] 绿阶段：`.\test.ps1 -Category ir_ssa -NoReport` 全绿；`.\test.ps1 -NoReport` 全量 **454/454**（原 451 + `ir_ssa` 新增 3）
- [x] `.\verify.ps1` **VERIFY OK**
- [x] `bootstrap` 固定点一致：`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（切片零影响）
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 10. 需要同步的文档

- [x] `docs/07-traceability.md`（FR-22 观察器：`--ssa` 覆盖更新）
- [x] `docs/plan/status.md`（C1 切片进度、新测试数字 454）
- [x] `docs/06-low-level-design.md`（§2.1 标注「切片 6：String by-value + new/delete + 原子/易变内建」）

## 11. 实际改动 / 偏离项（完成后填写）

### 实际改动

- **实现（ssa.c 打印扩展）**：ssa_print_program 新增 IR_INTRINSIC（函数调用式渲染 str_len/str_slice）、IR_DELETE（delete %p）、IR_ATOMIC_CMPXCHG（tomic_compare_exchange %p, %expected, %desired）渲染分支，以及 IRF_VOLATILE/IRF_ATOMIC 标志位后缀（load_ind.volatile/store_ind.volatile/load_ind.atomic/store_ind.atomic）；不改 SsaInstr 结构。
- **实现（irgen.c）**：ssa_scalar_ok 白名单扩展 TYPE_STRING；新增 intrinsic_ssa_name 辅助 + lower_intrinsic 的 str_len/str_slice 双发射；lower_expr 的 AST_STRING 字面量双发射（ssa_value_new(TYPE_STRING, ...)）；lower_new（IR_NEW→
ew，imm=结构体总大小）与 lower_stmt AST_DELETE（IR_DELETE→delete）；六个原子/易变/屏障内建双发射（olatile_read/tomic_load→load_ind + flags、olatile_write/tomic_store→store_ind + flags、tomic_fetch_add/tomic_exchange/tomic_cmpxchg/memory_barrier）。全部由 if (cx->ssa_on) 守卫；字符串/类实例本身仍内存驻留，普通函数 String 实参 by-value 传参、结构体 sret 仍不发射 SSA。
- **测试**：	ests/ir_ssa/ 新增 	est_ssa_string/	est_ssa_new_delete/	est_ssa_atomic_volatile 3 条综合用例，	est.ps1 登记 ssa_expect 断言。
- **绿阶段**：.\test.ps1 -Category ir_ssa -NoReport **14/14**；.\test.ps1 -NoReport 全量 **454/454**；.\verify.ps1 **VERIFY OK**（文档门禁 0/0/0 + 全量 454/454）。
- **固定点**：--ssa 未开启时 stage1.asm == stage2.asm（SHA256 14553AE1…8DD047，与 TC-0109 一致），切片零影响。
- **禁止项自查**：未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端、未把字符串/类实例建模为 SSA 值、ssa_scalar_ok 仅新增 TYPE_STRING、普通函数 String 实参/sret 不发射 SSA、未改原子/易变内建语义、SSA 覆盖未越出本切片边界。

### 偏离项

- 无功能性偏离。受控文档按规则各升一轮： 6-low-level-design.md 0.32→0.33、 7-traceability.md 0.48→0.49、status.md 0.124→0.125。