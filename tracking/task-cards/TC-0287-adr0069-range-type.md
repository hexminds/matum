---
id: TC-0287
title: ADR-0069：范围类型 Range(T)/RangeInclusive(T) 与 ../..= 运算符（Q1=A, Q2=A, Q3=B，双前端同步）
level: L3
status: Done
created: 2026-12-31T02:03:00+08:00
adr: ADR-0069
---

# TC-0287 — 范围类型 `Range(T)` / `RangeInclusive(T)` 与 `..` / `..=` 运算符（ADR-0069）

## 1. 目标与边界

按已批准的 [ADR-0069](../../docs/adr/0069-range-type.md)（**Q1 = A, Q2 = A, Q3 = B**），在 C11 与 L2 双前端同步落地 `NP-14` 最后一项：
- **标准库类型**：在 `src/lib/core.mtm` 新增 `Range(T)` 与 `RangeInclusive(T)` 泛型 POD 结构体（零堆、兼容 freestanding/uefi）。
- **词法**：新增 `..` 与 `..=` token（C11 `TOK_DOTDOT` / `TOK_DOTDOTEQ`；L2 `TK_DOTDOT()` / `TK_DOTDOTEQ()`）。
- **语法**：在逻辑或（`||`）与按位或（`|`）之间（或比较运算符外层）解析非结合二元范围表达式 `start..end`、`start..=end`，拒绝链式 `a..b..c`。
- **语义与降级**：零新增 IR 指令；前端校验两端点均为整数标量类型且类型匹配（允许一端无后缀整数字面量随另一端类型推断），直接降级为 `Range(T) { start: lhs, end: rhs }` / `RangeInclusive(T) { start: lhs, end: rhs }` 结构体构造。
- **不覆盖**：`for`/`in` 循环、无界范围（`..n`/`n..`/`..`）、`slice[a..b]`、辅助方法（`Range::contains` 留待未来 `impl`/关联方法 ADR）。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/lib/core.mtm`：新增 `Range(T)` 与 `RangeInclusive(T)`；
   - `src/tokens.h`、`src/tokens.c`、`src/lexer.c`：新增 `TOK_DOTDOT`、`TOK_DOTDOTEQ`；
   - `src/parser.c`：在 `parse_range()`（位于 `parse_logical_and()` / `parse_equality()` 之间）解析 `..` / `..=`，拒绝链式范围；直接构建 `AST_STRUCT_LIT`（或带 `is_inclusive` 的范围节点）供 `irgen` 降级；
   - `src/ast.h`、`src/ast.c`（如需 `AST_RANGE` 节点以便 `irgen` 做精确端点类型推断与诊断）；
   - `src/ir/irgen.c`：对 `AST_RANGE` 执行整数端点校验、类型推断/匹配检查，然后复用 `lower_struct_lit` 生成 `core::Range(T)` / `core::RangeInclusive(T)`；
   - `compiler/src/tokens.mtm`、`compiler/src/lexer.mtm`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`：L2 同步实现；
   - `tests/range/`：新增正例、边界与负例测试套件（双前端一致）。
2. **技术取向**：
   - 采用独立轻量 AST 节点 `AST_RANGE`（字段 `left`/`right` + `is_inclusive` 标志），而不是在 parser 里盲目生成 `Range(i32)`，因为 parser 阶段不知道变量表达式（如 `0..n` 中 `n: usize`）的静态类型；在 `irgen` / `codegen_x64` 中即可一次完成端点整数校验、单侧字面量类型推断和泛型实例名构造。
   - **L2 自举护栏**：复用现有 `AstNode` 字段（`left`、`right`、`flags` 位），`ast.mtm` 新增 `AST_RANGE()` 并按需 grep 全部读取点；范围构造复用现有结构体值初始化与 `Range__T...` 单态化路径。
3. **兼容性与影响面**：
   - 新增 token `..` / `..=` 与原有 `.`、浮点字面量 `1.5` 互不冲突（两词法器小数点均只前瞻 `0-9`）；
   - 现有 `for`/`in`/结构体/枚举/函数调用不受任何影响；
   - `Range(T)` / `RangeInclusive(T)` 为纯泛型 POD 结构体，遵循现有 `size_of`/`align_of`/ABI 规则。
4. **被否决方案及理由**：
   - **否决在 parser 直接拼 `AST_STRUCT_LIT("Range", ...)`**：parser 无类型环境，无法推导 `2..n`（`n: usize`）或拒绝 `1.0..2.0`、`x: i32 .. y: i64`。
   - **否决新增专用 `IR_RANGE` 指令**：违反尽量复用现有 IR 的原则；范围本质就是两个同型标量字段的结构体。
5. **验证方式与期望值来源**：
   - 新增 `tests/range/`（`run` + `compile_error`），期望值由数学定义与 ADR-0069 诊断文案直接给出；
   - `python tools/verify.py --bootstrap` 全量通过且 L2 固定点 SHA256 一致。

## 3. 验收标准

- [x] `Range(T)` 与 `RangeInclusive(T)` 定义于 `src/lib/core.mtm` 且在宿主与 freestanding 下可用；
- [x] C11 与 L2 均支持 `a..b`、`a..=b` 词法与解析，拒绝 `a..b..c` 链式范围；
- [x] 端点类型匹配与整数校验双前端一致（含 `0..n` 推断、`x: i32 .. y: i64` 报错、`1.0..2.0` 报错、`bool` 端点报错）；
- [x] `tests/range/` 双前端全部通过（7/7）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（0 Failed）。

## 4. 升级失效用例处置记录

- `tests/modules/test.py` 中 `modules/test_invalid_module_name`（输入 `namespace invalid..name;`）原断言 `"error: expected ;, got '.'"`。因 ADR-0069 新增合法词法 token `'..'`，双前端仍拒绝非法 `namespace` 声明并报 `"error: expected ;, got '..'"`；已按 `AGENTS.md` §5 将该预期逐字对齐，同时补齐 L2 `compiler/src/parser.mtm` 对 `TK_DOTDOT`/`TK_DOTDOTEQ` 的拦截。
