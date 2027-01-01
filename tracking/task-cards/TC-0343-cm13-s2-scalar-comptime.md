---
id: TC-0343
title: CM-13 S2：标量 comptime function 与 comptime { ... } AST 解释器（双前端同步）
status: Done
level: L2
created: 2027-01-01T00:55:00+08:00
adr: ADR-0075
---

# TC-0343 — CM-13 S2：标量 `comptime function` 与 `comptime { ... }`

## 1. 背景与目标

按 `ADR-0075`（`Accepted`）与 `docs/plan/compiler-maturity-plan.md` §2.5 B（T0 优先级），`CM-13` S1（`TC-0341`）已完成 `static_assert(cond, "msg")` 与双前端 `eval_const_int` 对齐。本卡实施 **S2**：

1. 双前端新增关键字 `comptime`（C11 `TOK_COMPTIME`，L2 `is_keyword_span` 登记 `"comptime"`）。
2. 支持 `comptime function name(params...): RetType { ... }` 声明（纯编译期函数，禁止 `unsafe` / `extern` / 内联 `asm` / `volatile_*` / `atomic_*` / 非 `comptime` 函数调用）。
3. 支持 `comptime { ... }` 表达式（在 `eval_const_int`、`static_assert`、全局/局部 `let` 初值及常规表达式位置求值为确定性 `i64` 标量常量）。
4. 在 `eval_const_int` 中支持调用 `comptime function`、以及 `let` 常量标量 / 布尔字面量（若源码存在 `true`/`false` 标识符）/ `enum` 变体常量。
5. 实现确定性资源预算（与 `ADR-0075` 一致）：最大执行步数 `65536`、最大调用递归深度 `64`，超限报确定性编译期错误。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**：
   - C11：`src/tokens.h`、`src/tokens.c`、`src/lexer.c`、`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/irgen.c`
   - L2：`compiler/src/tokens.mtm`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_ctx.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/driver.mtm`
   - 测试：`tests/layout/test.py` 及新增 `tests/layout/comptime_*.mtm` / `err_comptime_*.mtm`
   - 文档：`docs/plan/compiler-maturity-plan.md`、`.ai/sessions/SESSION-20270101-03.md`
2. **技术取向**：
   - AST 最小扩展：
     - C11：`AST_COMPTIME_BLOCK` 新节点类型（`expr` 或 `body` 为块节点），`ASTNode.is_comptime` 独立标志位。
     - L2：`AST_COMPTIME_BLOCK()` = `52`，`AstNode.is_comptime: i32` 独立字段（遵循 AGENTS.md §4 护栏，不占用 `flags` 掩码）。
   - 纯标量（`i64` 表示整数与布尔）AST 解释器：
     - C11 在 `src/ir/irgen.c` 内新增 `ComptimeEnv` / `comptime_eval_expr` / `comptime_eval_stmt` / `comptime_call_fn`。
     - L2 在 `compiler/src/codegen_x64.mtm`（或通过 `comptime_eval_*` 辅助函数）实现同构解释器，局部变量用固定栈帧表（`MAX_CT_LOCALS`）并值拷贝返回。
     - 允许语句：`let`、赋值、`if`/`elseif`/`else`、`while`、`return`、`break`、`continue`、表达式语句、块。
     - 允许表达式：整数/rune 字面量、局部变量/参数、一元 `-`/`~`/`!`、二元算术/比较/逻辑/位运算（复用除零/取模零/移位越界诊断）、`size_of`/`align_of`/`offset_of`、枚举变体、`comptime` 函数调用、嵌套 `comptime { ... }`。
     - `comptime` 函数在编译期调用时直接求值；在常规运行期位置调用 `comptime function` 时仍可按普通函数代码生成或直接常量折叠（当实参均为编译期常量时）；`comptime { ... }` 在运行期表达式位置直接降级为求值后的 `i64` 常量立即数。
     - 禁止项：在 `comptime` 上下文遇到 `unsafe`、`asm`、`volatile_*`、`atomic_*`、`extern` 或非 `comptime` 函数调用、指针解引用/取址、堆分配等，报确定性编译期错误。
     - 资源预算：`CT_MAX_STEPS = 65536`、`CT_MAX_DEPTH = 64`。
3. **兼容性与影响面**：
   - 新增关键字 `comptime`（检查全仓与测试无 `comptime` 标识符冲突）。
   - 不影响既有 `static_assert`、非 `comptime` 函数或目标代码 ABI/IR 契约（`I-01`～`I-05` 不变）。
   - 数组返回与 `.rodata` 常量表留待 `CM-13` S3。
4. **被否决方案及理由**：
   - 直接引入字节码虚拟机或 IR 解释器：L2 当前无独立 IR 层（`ADR-0073` Option A），且增加自举 TCB；小型 AST 解释器足以覆盖标量 `comptime` 并在双前端保持同构。
   - 不设步数/递归预算：死循环或无限递归会导致编译器挂起，违背 `ADR-0075` 确定性要求。
5. **验证方式与期望值来源**：
   - 在 `tests/layout/` 新增正例（`comptime function` + `while`/递归 + `comptime { ... }` + `static_assert` 联动 + 常规表达式使用）与负例（步数超限、递归超限、除零、调用 `extern`/非 `comptime` 函数、`unsafe` 禁止）。
   - 双前端运行 `python tools/verify.py --bootstrap`，期望 C11 与 L2 `layout`、`compiler_pkg` 及固定点均通过。

## 3. 验收标准

- [x] 双前端支持 `comptime function name(params...): RetType { ... }` 与 `comptime { ... }`。
- [x] `static_assert(align_up(0x1005, 4096) == 0x2000, ...)` 与递归/循环标量 `comptime` 函数在 C11 与 L2 均通过并产出相同结果（双前端 `layout 25/25 PASS`）。
- [x] 死循环触发 `comptime evaluation step limit exceeded`，无限递归触发 `comptime recursion limit exceeded`。
- [x] 在 `comptime` 函数中调用 `extern` 或非 `comptime` 函数、使用 `unsafe` 块均报编译期错误。
- [x] `python tools/verify.py --bootstrap` 已执行：全部文档与格式门禁通过、C11 release 构建通过、L2 28 模块固定点一致（`SHA256: 958EBDED3F5C3A8FA68433B45A8907222C805C5F7AF61FFBA882FCF8EC89FA7E`）、`59/60` 套件通过（`1142/1149 passed | 7 failed`，`layout 25/25`，`compiler_pkg 43/43`；唯一失败为既有 MSYS2 环境限制 `git 1/8`）。
