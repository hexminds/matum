---
card_id: TC-0283
title: ADR-0066 S2：多元组 (A, B, ...)、.0/.1 访问、let 解构与 match 元组模式（双前端）
level: L3
status: Done
owner: funnyddq
created: 2026-12-30T15:40:00+08:00
related_adrs: [ADR-0066, ADR-0057, ADR-0049]
---

# TC-0283：ADR-0066 S2 多元组 `(A, B, ...)` 双前端落地

## 1. 背景与授权边界

按已批准的 [ADR-0066](../../docs/adr/0066-unit-and-tuple-types.md)（`Accepted`，2026-12-30，**Q1=A**、**Q2=A**、**Q3=B**），在 `TC-0280`（S1 单元类型 `()`）的基础上落地 **S2**：
- 多元组类型 `(T,)`（1 元必须尾逗号）、`(T0, T1)`、`(T0, T1, ...)`（2 元及以上尾逗号可选）；
- 多元组构造字面量 `(e0,)`、`(e0, e1)`、...（从左到右求值，支持嵌套）；
- 位置访问 `t.0`、`t.1` 及嵌套链 `t.1.0`（处理词法器将 `.1.0` 拆为 `.` + `1.0` 的 `TOK_FLOAT` 情况），编译期越界诊断 `tuple index out of bounds`；
- 局部解构绑定 `let (a, b) = expr;`（支持 `_` 通配与嵌套解构），元数不匹配报 `tuple destructuring arity mismatch`；
- `match` 臂内元组解构与嵌套模式（Q3=B）：直接 `match (p) { (0, y) => ..., (x, y) => ... }` 与枚举负载元组 `Result::Ok((x, y)) => ...`；
- 底层统一脱糖为确定性命名的匿名 `struct __tuple_<arity>__<canon_T0>__<canon_T1>...`（字段 `_0`, `_1`, ...，默认 C 布局，与同名字段的命名 `struct` 名义隔离）。

## 2. 五要素设计方案

1. **改动点与文件**：
   - C11：`src/ast.h` / `src/ast.c`（新增 `AST_TUPLE_LIT`、解构绑定模式支持、`tuple_register_struct` 确定性匿名结构体注册辅助）、`src/parser.c`（`parse_type_spec` 支持 `(T,)` / `(T0, T1, ...)`；`parse_primary` 支持元组字面量与 `.0`/`.1` 含 `TOK_FLOAT` 拆分；`parse_var_decl` 支持 `let (a, b) =` 嵌套解构；`parse_match` 支持元组/嵌套/字面量模式）、`src/ir/irgen.c`（`AST_TUPLE_LIT` 栈槽物化、`lower_struct_base`、`expr_type_cx`/`expr_struct_name_cx`、`lower_match_expr` 支持直接元组匹配与枚举负载内嵌套元组解构、元组越界/名义隔离/元数诊断）。
   - L2：`compiler/src/ast.mtm`（新增 `AST_TUPLE_LIT` 节点与辅助字段）、`compiler/src/parser.mtm`（同步元组类型、字面量、`.0`/`.1` 含 float 拆分、`let (a, b) =` 解构、`match` 元组模式）、`compiler/src/codegen_x64.mtm`（同步 `tuple_register`、构造发射、字段访问、解构、`match` 元组模式、诊断）。
   - 测试：扩展 `tests/unit_tuple/`（新增正例、边界与负例并登记 `test.py`）。
2. **技术取向**：复用既有匿名 `struct` 注册表（`struct_registry_register` / `StructReg`）与 C 默认布局，**不**在 `src/ir/` 新增任何 IR 指令；嵌套 `.1.0` 通过 parser 拆分 `TOK_FLOAT` 字面量解决，避免改变数字字面量词法规则。
3. **兼容性与影响面**：完全兼容存量 `(expr)` 括号分组、`()` 单元类型、`struct`/`enum`/`match`；仅新增无歧义的 `(e, ...)`、`.k`（仅用于元组）、`let (...) =` 与 `match` 元组模式。
4. **被否决方案**：
   - 新增 `IR_TUPLE` 与专用寄存器打包 ABI：牵动双后端 Win64/SysV/Mach-O/8086-rom ABI，风险远大于收益。
   - 允许无尾逗号 1 元元组 `(T)`：与括号表达式 `(expr)` 及括号类型产生不可消除歧义。
5. **验证方式与期望值来源**：
   - 先写会红的 `tests/unit_tuple/` 用例（TDD）；
   - 单套件 `python tools/test.py -c unit_tuple` 验证 C11；
   - 收口运行 `python tools/verify.py --bootstrap`（退出码 `0`、双前端全绿、L2 13 模块二进制固定点一致）。

## 3. 验收标准

- [x] 1 元 `(x,)`、2 元 `(a, b)`、3 元 `(a, b, c)`、嵌套 `(a, (b, c))` 与 `t.1.0` 访问双前端通过（`unit_tuple/test_tuple_basic`）；
- [x] `let (a, b) = expr;`、`let (a, _) = expr;`、嵌套 `let (a, (b, c)) = expr;` 双前端通过（`unit_tuple/test_tuple_destruct`）；
- [x] `divmod` 多返回、`Result((i32, i32), i32)` / `Option((i64, i64))` 与 `size_of`/`align_of`（含 `(i32, ())`）双前端通过（`unit_tuple/test_tuple_destruct`、`test_tuple_basic`、`test_tuple_result_match`）；
- [x] `match` 直接元组解构（含整数字面量与通配符）及枚举负载内嵌套元组 `Result::Ok((x, y))` 双前端通过（`unit_tuple/test_tuple_result_match`）；
- [x] 负例：`tuple index out of bounds`、`tuple destructuring arity mismatch`、命名 `struct` 与元组名义隔离报错双前端通过（`unit_tuple/err_tuple_oob`、`err_tuple_arity`、`err_tuple_nominal`）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（C11 56 套件 1084/1084、L2 56 套件 841/841、L2 13 模块固定点 SHA256 `23FEBAA5...07EE`）。
