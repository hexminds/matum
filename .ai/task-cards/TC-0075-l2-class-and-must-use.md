# TC-0075 — L2 `class` 面向对象（单继承、`new`/`delete`、方法分发与 `#[must_use]`）对齐

- **任务编号**: TC-0075
- **关联需求**: T-17 (M5 多模块自举编译器 L2 面向对象语义与代码生成对齐)
- **变更级别**: L2（`compiler/src/` 内部 AST/Parser/Codegen 补齐，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 完整支持 `class` 单继承、`new`/`delete`、方法分发（含 `self` 与基类方法继承/覆盖）以及 `#[must_use]` 检查，打通 `tests/class/`（16/16）与 `tests/must_use/`（5/5）套件：
1. **AST 与 Parser**（`ast.mtm`、`parser.mtm`）：
   - 新增 `AST_NEW`（37）与 `AST_DELETE`（38）节点。
   - 升级 `parse_struct_decl` 区分 `struct` 与 `class`：支持 `class Derived : Base { ... }` 单继承解析、`struct` 继承拒绝（`only class supports inheritance`）、`struct` 内方法拒绝（`methods are only allowed in class`），以及 `class` 内字段与方法（含 `#[must_use]` 属性）解析。
   - 在 `parse_primary` 支持 `new ClassName[(args)]`，在 `parse_stmt` 支持 `delete expr;`。
2. **Codegen 与语义**（`codegen_x64.mtm`）：
   - `StructReg` 记录 `is_class` 与 `base_idx`，派生类继承基类全部字段偏移；支持跨模块 `Class` 方法与继承信息传递。
   - 类方法按 `<Class>__<method>` 注册并自动注入 `self: pointer(<Class>)` 首参。
   - `AST_CALL` 支持 `recv.method(args)` 沿继承链静态解析方法并传入 `self` 指针；支持 `AST_NEW`（`malloc` + 零初始化 + 继承链 `init` 调用，校验 `new on unknown class` 与 `class has no init method to accept constructor arguments`）与 `AST_DELETE`（校验 `delete requires a pointer` 并调用 `free`）。
   - 补齐 `#[must_use]` 对函数/方法/结构体返回值在 `AST_EXPR_STMT` 中的未使用检查。

## 2. 影响面白名单

- `compiler/src/ast.mtm`
- `compiler/src/parser.mtm`
- `compiler/src/codegen_x64.mtm`
- `documents/plan/status.md`（同步运行记录并升版 `0.93` → `0.94`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0075-l2-class-and-must-use.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举固定点一致（`native L2 bootstrap OK (8 modules)`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category class -NoReport` **16/16 全绿**。
3. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category must_use -NoReport` **5/5 全绿**。
4. `.\verify.ps1` 全绿（`VERIFY OK`）。
