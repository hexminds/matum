---
card_id: TC-0257
title: NP-11 / ADR-0029 S4f：修复 x64_ir 负 64 位立即数零扩展、SSA cast 32 位截断折叠与 struct/enum sret/match 完整性守卫
level: L2
status: Done
owner: funnyddq
created: 2026-12-30T04:28:00+08:00
related_fr: [FR-04]
related_adr: [ADR-0029]
related_task: [NP-11]
---

# TC-0257 NP-11 / ADR-0029 S4f：x64 负 64 位立即数加载、SSA cast 折叠与聚合/枚举完整性守卫

## 目标
修复将 `--ssa-codegen` 差分测试扩展到 `class`/`datatypes`/`memory`/`generics`/`refs` 5 个高阶套件（基线 64/94）时定位出的三类根因缺陷：
1. `x64_ir.c` 的 `emit_load_scalar()` 对 `op.imm < 0 && is_64bit_type(op.type)` 错误发射 `mov eax, -1`（在 x86-64 下零扩展为 `0x00000000FFFFFFFF`）。
2. `ssa.c` 的 `ssa_fold_constants_func()` 在 `IR_CAST` 常量折叠时漏掉了 `TYPE_I32`/`TYPE_U32` 宽度截断。
3. `irgen.c` 中 `lower_return()`（sret 结构体/带负载枚举返回）、`emit_enum_variant_construct()`、`lower_qmark()`、`lower_match()` 等发射未双发射的 `IR_STRUCT_COPY` 时未置 `cx->ssa_func->incomplete = 1`。

## 变更级别与理由
**L2**：涉及 `src/backend/x64_ir.c`、`src/ir/ssa.c`、`src/ir/irgen.c` 三个模块，不改变公开 CLI、语言语义、IR 方言无关性或 L2 自举前端。

## 允许改动的文件（白名单）
- `.ai/task-cards/TC-0257-np11-s4f-ssa-types-sret-enum-guards.md`
- `src/backend/x64_ir.c`
- `src/ir/ssa.c`
- `src/ir/irgen.c`
- `tests/ir_ssa/test.py`
- `.ai/sessions/`（新增交接记录）
- `.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`（经 `gen_ai_index.py`）

## 设计方案（五要素）
1. **改动点与文件**：
   - `src/backend/x64_ir.c`：`emit_load_scalar()` 在 `IRV_IMM` 分支中，当 `op.imm < 0 && is_64bit_type(op.type)` 时使用 `mov rax, %lld` 进行符号扩展，而非零扩展的 `mov eax, %lld`。
   - `src/ir/ssa.c`：`ssa_fold_constants_func()` 在 `IR_CAST` 折叠分支补齐 `TYPE_I32`/`TYPE_U32` 的截断归一化（`(int)v` / `(unsigned int)v`）。
   - `src/ir/irgen.c`：在 `lower_return()`（`is_struct_sret || ret_enum`）、`emit_enum_variant_construct()`（line 2167）、`lower_qmark()`（lines 4297/4367/4385）、`lower_match()`（lines 4662/4688）以及任何未双发射的 `IR_STRUCT_COPY` 处补齐 `if (cx->ssa_on && cx->ssa_func) cx->ssa_func->incomplete = 1;`。
   - `tests/ir_ssa/test.py`：补充高阶 `--ssa-codegen` 回归用例（`class/test_class_struct_by_value`、`datatypes/integer/test_i64`、`datatypes/integer/test_u32_print`）。
2. **技术取向**：最小精确修复；保持 SSA 双发射保真与 `incomplete` 守卫一致性；保持平台无关性（I-02，`x64_ir.c` 修改仅在后端）。
3. **兼容性与影响面**：`x64_ir.c` 仅修复此前因默认路径不折叠负 64 位立即数而未暴露的真实符号扩展缺陷；其余改动仅影响 `--ssa*` 路径。
4. **被否决方案与理由**：
   - 在 `ssa.c` 中禁止折叠所有负立即数：治标不治本，且掩盖了 `x64_ir.c` `emit_load_scalar()` 自身的 x86-64 零扩展 bug。
5. **验证方式与期望值来源**：
   - 高阶 5 套件差分测试（`class`/`datatypes`/`memory`/`generics`/`refs`）：从基线 64/94 显著提升，记录每条仍未对齐的用例与根因。
   - `python tools/verify.py`（全量门禁 + 构建 + 全量并发测试）。

## 验收
- [x] `src/backend/x64_ir.c` 修复负 64 位 `IRV_IMM` 零扩展 bug
- [x] `src/ir/ssa.c` 修复 `IR_CAST` 常量折叠 `i32`/`u32` 截断
- [x] `src/ir/irgen.c` 补齐未双发射 `IR_STRUCT_COPY` 的 `incomplete = 1` 守卫
- [x] 高阶套件差分通过率大幅提升并贴实测数字（**64/94 → 94/94**，5 套件全对齐）
- [x] `python tools/verify.py` 全绿（**931/931 PASS**，`ir_ssa` **36/36**，`VERIFY OK`）

## 实际改动 / 实测证据
- `src/backend/x64_ir.c`：`emit_load_scalar()` 对 `op.imm < 0 && is_64bit_type(op.type)` 改发 `mov rax, %lld`，修复 x86-64 下 `mov eax, -1` 零扩展为 `0x00000000FFFFFFFF` 的缺陷。
- `src/ir/ssa.c`：`ssa_fold_constants_func()` 在 `IR_MOVE`（按 `ins->type` 归一化）与 `IR_CAST` 常量折叠中补齐 `TYPE_I32`/`TYPE_U32` 截断与窄类型掩码。
- `src/ir/irgen.c`：
  - `ssa_scalar_ok()` 排除 `is_128bit_type(t)`（修复 `datatypes/test_i128_s3_abi`）。
  - `lower_func()` 对 `fn->sret` 或未纳入 SSA 标量集合的形参（如按值结构体/带负载枚举/数组）置 `incomplete = 1`。
  - `emit_enum_variant_construct()`、`lower_question_expr()`、`lower_match_expr()` 及 `lower_return()`（sret）置 `incomplete = 1`。
  - 将 `lower_var_decl()`、`lower_assign()`、`lower_field_assign()`、`lower_array_assign()`、`lower_return()` 中 5 处 SSA 绑定/存储/返回移至 `convert_to()` 之后（修复 `test_u32_print`、`test_float_conversion`、`test_float_int_assign`）。
- `tests/ir_ssa/test.py`：新增 5 条 `--ssa-codegen` 端到端回归断言（`class_struct_by_value`、`i64`、`u32_print`、`float_int_assign`、`float_conversion`）。
- 验证：
  - 高阶 5 套件差分（默认 vs `--ssa-codegen`）：**94/94 match**（`class` 11/11、`datatypes` 44/44、`memory` 15/15、`generics` 20/20、`refs` 4/4）。
  - `python tools/verify.py`：`Total: 931 | Passed: 931 | Failed: 0 | Wall: 110.2s | VERIFY OK`（`ir_ssa` 36/36）。
