---
id: TC-0285
title: ADR-0067：永不返回类型 never（双前端同步 + panic_handler 收紧为 : never）
status: Done
level: L3
adr: [ADR-0067]
created: 2026-12-31T01:09:30+08:00
owner: funnyddq
---

# TC-0285：ADR-0067 永不返回类型 `never`

## 1. 背景与目标

用户已批准 [ADR-0067](../../docs/adr/0067-never-type.md)（L3，`Accepted`，2026-12-31）：
- 定名关键字类型 **`never`**（TS 风格，零符号重载，不复用 `!`）；
- **Q1 = B**：`#[panic_handler]` 立即要求返回 `: never`，同步迁移本仓存量测试；
- **Q2 = A**：`return` / `break` / `continue` 保持纯语句，S1 仅覆盖 `panic(...)`、`: never` 函数调用与发散 `match`/`if-else`；
- **Q3 = A**：允许 `(): never`、`function(...): never` 与 `Result(T, never)` 等泛型实参，禁止普通 `struct` 字段直接声明 `f: never`。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - C11：`src/types.h`、`src/ast.h`、`src/ast.c`、`src/lexer.h`、`src/lexer.c`、`src/parser.c`、`src/ir/irgen.c`、`src/backend/x64_common.c`、`src/backend/x64_ir.c`
   - L2：`compiler/src/tokens.mtm`、`compiler/src/lexer.mtm`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`
   - 测试与迁移：`tests/never/`（新增）、`tests/panic/**`、`tests/utf8_types/test_str_freestanding.mtm`、`tests/x64_os/kernel/kernel.mtm`
   - 文档：`docs/adr/0067-never-type.md`、`docs/adr/README.md`、`docs/00-index.md`、`docs/06-low-level-design.md`（收口时同步）
2. **技术取向**：
   - 占用 `src/types.h` 预留槽位 `TYPE_NEVER = 25`（`TYPE_PRIM_COUNT` 25u → 26u）；L2 同步 `TY_NEVER() = 25`（或随 `TY_UNIT()` 顺延）。
   - 新增关键字记号 `TOK_NEVER`（L2 对应 `TK_NEVER()`），不复用 `TOK_NOT`。
   - `size_of(never) == 0`、`align_of(never) == 1`；IR/后端按无返回值处理（同 `TYPE_VOID`/`TYPE_UNIT`）。
   - `never` 在类型兼容/赋值/`match` 臂/`if-else` 分支统一时可隐式强制转换为任意 `T`；`T` 绝不可转为 `never`。
   - 内建 `panic(...)` 表达式类型改为 `TYPE_NEVER`。
   - 对声明返回 `never` 的函数做保守发散检查：包含显式 `return` 报错 `function returning 'never' must not return`；末尾可能落出报错 `function returning 'never' may return`。
   - `#[panic_handler]` 签名校验改为要求返回 `never`（`Q1=B`）。
   - 普通 `struct` 字段声明 `never` 报错 `struct field cannot have type 'never'`（`Q3=A`）。
3. **兼容性与影响面**：
   - 全仓 `git grep -n '\bnever\b'` 已核实无标识符冲突。
   - `Q1=B` 会使旧的 `#[panic_handler] ... : void` 失效，按升级失效用例规则将本仓存量正例迁移至 `: never`，并更新 `tests/panic/err_sig` 期望文案（若有）。
4. **被否决方案及理由**：
   - 否决符号 `!`（Rust 风格）：与逻辑非 `!` 重载，阅读心智负担重（用户明确选择 `never`）。
   - 否决 `#[noreturn]` 属性（C++ 风格）：无法表达 `Result(T, never)` 与 `function(...): never`，无法在 `match` 中统一类型。
   - 否决 `Q2=B`（`match` 臂内裸 `return`/`break`/`continue`）：增加控制流心智负担，当前语言已有 `?`。
5. **验证方式与期望值来源**：
   - `tests/never/` 覆盖：`: never` 死循环 / 调用 `panic` / 调用其他 `: never` 函数、`match` 与 `if-else` 发散分支统一、`Result(i32, never)` 构造、`size_of(never) == 0`、`function(...): never`、负例（`return`、落出末尾、非发散值返回 `never`、`struct` 字段 `never`、`#[panic_handler]` 返回 `void`）。
   - `python tools/verify.py --bootstrap`：C11 全量 0 Failed、L2 13 模块固定点 SHA256 一致、L2 全量 0 Failed、全部文档门禁 PASS。

## 3. 验收标准

- [x] 双前端新增 `never` 关键字与 `TYPE_NEVER` / `TY_NEVER()`，`size_of(never) == 0`。
- [x] `panic(...)` 类型为 `never`，可在 `match` 臂与 `if-else` 分支与任意类型 `T` 统一。
- [x] `(): never` 函数若含 `return` 或末尾可能落出，双前端均报对应 `compile_error`。
- [x] `struct` 字段声明 `never` 双前端均报 `compile_error`。
- [x] `#[panic_handler]` 要求返回 `: never`，存量测试迁移完成。
- [x] `python tools/verify.py --bootstrap` 退出码 `0`。
