---
card_id: TC-0104
title: C1 第三切片——irgen 直出 SSA（标量完备化：浮点 + 一元运算 + 类型转换）
level: L3
status: Done
owner: funnyddq
created: 2026-12-19
related_fr: [FR-22, FR-23]
related_adr: [ADR-0029]
related_task: [C1]
---

# TC-0104 C1 第三切片——`irgen` 直出 SSA（标量完备化）

## 1. 目标

在 TC-0103「受控子集（直行整型算术 + if/else + return）」的基础上，把 `--ssa` 双发射的**标量值模型**从「整型/布尔/枚举」扩展到**浮点（f32/f64）+ 一元运算（`- ~ !`）+ 类型转换（cast）**，并补齐受控子集内既有类型的缺口（枚举常量引用、整型一元运算）。线性 IR 与后端仍完全不动、不退役，固定点零影响；SSA 仅在 `--ssa` 开启时构建。

本切片延续 ADR-0029 决策 2 的标量路径。**指针/函数标量流、`null`、address/dereference/字段/数组（内存操作）、调用、循环、逻辑短路、defer、结构体/数组/字符串值、原子/易变**仍不在本切片（各另开卡）。这是「扩 SSA 覆盖到全语言」多切片推进中的第一片。

## 2. 依据（原文引用）

- ADR-0029（Accepted）决策 2：「`irgen` 直接生成 SSA（而非「先生成线性 IR 再转 SSA」），SSA 构造与类型检查同阶段完成（I-03）。」
- ADR-0029 决策 4：「现有线性 IR 结构在 SSA 落地后退役，迁移期间以受控切片推进（逐前端、逐目标）。」
- 约束 I-03：「类型推断/重载在 irgen 完成；SSA 构造亦在 irgen 完成，发射阶段不做数据流重建。」
- FR-22 需求：「调试输出：`--tokens`、`--ast`、`--ir`，只输出输入文件产生的函数与全局变量」；验收：「三者可同时启用且互不干扰；测试运行器据此生成三份中间表示快照」。
- FR-23 需求：「自举与固定点：`matumc.mtm` 可被 stage0 编译；stage1 与 stage2 汇编 SHA256 一致」。
- 设计章节：`documents/06-low-level-design.md` §2.1、`documents/design/next-gen-architecture.md`。

## 3. 变更级别与理由

L3：继续 ADR-0029 的 SSA 中间端架构性变更。本切片仍仅**新增** SSA 双发射（含 `SsaInstr` 结构扩展 `flags`/`imm` 元数据），不改变线性 IR 输出语义；ADR-0029 已 `Accepted`。

## 4. 加载的上下文

- [x] `documents/adr/0029-block-argument-ssa-ir.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `documents/06-low-level-design.md` §2.1
- [x] `src/ir/ir.h` / `src/ir/ssa.h` / `src/ir/ssa.c`
- [x] `src/ir/irgen.c` / `src/ir/irgen.h`（`ssa_type_ok`、`lower_binary` 浮点路径、`lower_unary`、`lower_cast`、`emit_conv`、`lower_ident`、`lower_var_decl`/`lower_assign`、`lower_function` 开关）
- [x] `tests/ir_ssa/`
- [x] `.ai/task-cards/TC-0103-*.md`（受控子集边界与固定点基线）

## 5. 允许改动的文件（白名单）

- `src/ir/ssa.h` / `src/ir/ssa.c`（`SsaInstr` 增 `flags` 字段；`ssa_block_add_instr` 增 `imm`/`flags` 形参；打印对浮点/一元/转换做可区分渲染）
- `src/ir/irgen.c`（`ssa_type_ok`→`ssa_scalar_ok`；`AST_FLOAT`/`AST_ENUM_VARIANT` 常量发射；`lower_binary` 浮点路径、`lower_unary`、`lower_cast` 补 SSA 发射；既有 `ssa_block_add_instr` 调用点补 `imm`/`flags` 实参）
- `tests/ir_ssa/`（新增浮点 + cast + 一元综合用例，`test.ps1` 登记断言）
- 受控文档与记录：`documents/07-traceability.md`、`documents/plan/status.md`、`documents/06-low-level-design.md`

## 6. 明确禁止

- **不引入 phi 指令**（块参数替代 phi）。
- **不改动任何后端**（`src/backend/**`）。
- **不退役/删除现有线性 IR 结构**；`--ir` 输出与线性 IR 语义保持不变。
- **不做优化 pass**（CSE/DCE/别名/逃逸）。
- **不改 L2 自举前端**（`compiler/src/**`）。
- **SSA 覆盖不越出本切片边界**（见 §7）：指针/函数标量流、`null`、address/dereference/字段/数组、调用、循环、逻辑短路、defer、结构体/数组/字符串值、原子/易变**本切片不发射 SSA**（线性 IR 照旧）。
- **不修改既有测试的期望值以「放宽」断言**；`SsaInstr`/`ssa_block_add_instr` 的签名变化属计划内，须在 §11 偏离项显式说明。
- 通用禁止项：不越界改语言语义、不改 x64 ABI、不写内核应用层代码。

## 7. 实现要点

1. `src/ir/ssa.h`/`src/ir/ssa.c`：
   - `SsaInstr` 增 `int flags;`（镜像线性 IR 的 `IRF_*`/`IRC_*` 元数据：浮点 `IRF_FLOAT|IRF_F64`、宽整型 `IRF_WIDE`、无符号比较 `IRF_UNSIGNED`、转换模式 `IRC_*`）。
   - `ssa_block_add_instr` 追加 `long long imm, int flags` 形参，`ssa.c` 内回填 `ins->imm`/`ins->flags`。
   - 打印：浮点指令以 `f<op>` 形式渲染（如 `fadd`），一元用运算符本身（`neg`/`not`/`bitnot` 或 `-`/`!`/`~`），cast 用 `cast`；结构 token（`block`/`br`/`jump`/`ret`/`func @`）保持稳定。
2. `src/ir/irgen.c`：
   - `ssa_type_ok` 改名 `ssa_scalar_ok`，判定改为 `type_is_integer(t) || t == TYPE_BOOL || t == TYPE_ENUM || is_float_type(t)`（指针/函数/结构体/数组/字符串仍排除）。
   - `lower_expr`：`AST_FLOAT` 字面量发射常量 `SsaValue`（`type=ft`）；`AST_ENUM_VARIANT` 发射枚举常量 `SsaValue`（补齐既有枚举缺口）。
   - `lower_binary` 浮点路径：`emit_conv` 之后发 `IR_BINOP`，`type=common`（比较取 `TYPE_I32` 以对齐线性 IR），`flags=IRF_FLOAT|(IRF_F64?)`。
   - `lower_unary`（非 address/dereference 的 `- ~ !`）：`lower_expr` 后发 `IR_UNOP`，`text=op`、`type=rt`、`flags` 按浮点/宽整型设置。
   - `lower_cast`（数值转换路径）：`lower_expr` 后发 `IR_CAST`，`text="cast"`、`type=target`、`flags=IRC_CAST`；函数指针 cast 路径（`IR_LEA`）本切片不发射 SSA。
   - 既有 2 处 `ssa_block_add_instr` 调用点（`ssa_bind_local`、`lower_binary` 整型路径）补 `imm=0, flags=0` 实参。
3. 固定点保证：`g_build_ssa` 默认关闭，`--ssa` 未开启时 `irgen` 不做任何 SSA 工作，线性 IR 与后端逐字节不变（stage1/stage2 汇编 SHA256 不变）。

## 8. 测试计划（先于实现填写）

- 新增用例：`tests/ir_ssa/test_ssa_scalar_float.mtm`（`function main(): f64`，含浮点算术、`cast`、一元 `-`/`!`，`tests/ir_ssa/test.ps1` 登记断言 `--ssa` 输出含 `@main`、`-> f64`（浮点返回类型可观察）、`block`/`br`/`ret` 稳定 token，以及 `cast`/`fadd` 等标量发射 token）。
- 红阶段命令与预期失败：`.\test.ps1 -Category ir_ssa -NoReport` —— 当前 `--ssa` 未对浮点返回函数开启 SSA，断言 `@main`/`-> f64` 失败。

## 9. 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category ir_ssa -NoReport`：`ir_ssa/test_ssa_scalar_float` 失败）
- [x] 绿阶段：实现后 `.\test.ps1 -Category ir_ssa -NoReport` 全绿；`.\test.ps1 -NoReport` 全量 **410/410**（原 409 + `ir_ssa` 新增 1）
- [x] `.\verify.ps1` **VERIFY OK**（文档门禁 0/0/0 + 全量 410/410）
- [x] `bootstrap` 固定点一致：`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（切片零影响）
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 10. 需要同步的文档

- [x] `documents/07-traceability.md`（FR-22 观察器：`--ssa` 标量覆盖更新）
- [x] `documents/plan/status.md`（C1 切片进度、新测试数字 410）
- [x] `documents/06-low-level-design.md`（§2.1 标注「切片 3：标量完备化（浮点/一元/转换）」）

## 11. 实际改动 / 偏离项（完成后填写）

### 实际改动
- `src/ir/ssa.h` / `src/ir/ssa.c`：`SsaInstr` 增 `imm`/`flags` 字段；`ssa_block_add_instr` 增 `long long imm, int flags` 形参并在 `ssa.c` 回填；打印对浮点（`fadd` 等）、一元（`neg`/`not`/`bitnot`）、cast（`cast`）做可区分渲染。
- `src/ir/irgen.c`：`ssa_type_ok` → `ssa_scalar_ok`（纳入 `is_float_type`）；`AST_FLOAT`/`AST_ENUM_VARIANT` 常量发射；`lower_binary` 浮点路径、`lower_unary`、`lower_cast` 补 SSA 发射；既有 `ssa_block_add_instr` 调用点补 `imm=0, flags=0`。
- `tests/ir_ssa/test_ssa_scalar_float.mtm` 新增并登记于 `tests/ir_ssa/test.ps1`。
- 受控文档：`07-traceability.md` 0.41→0.42、`06-low-level-design.md` 0.29→0.30、`plan/status.md` 0.116→0.117，各 +0.1。

### 偏离项
- `SsaInstr` / `ssa_block_add_instr` 签名变化：计划内（§6 已声明），此处显式记录。
- 观察（非本切片缺陷）：`.\verify.ps1 -Bootstrap` 的 L2 全量复验阶段因既有 git 测试夹具非幂等（`tests/git/test.ps1` 复用 `git-<PID>/repo.git`，第二次 `git commit` 报「nothing to commit」）而失败，与 TC-0104 无关。`.\verify.ps1`（单次全量）VERIFY OK；L2 自举固定点 `stage2.asm==stage3.asm`（12 modules）通过；根 bootstrap 固定点 SHA256 与 TC-0103 基线一致。