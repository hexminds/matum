---
card_id: TC-0286
title: ADR-0068：原生非标签 union 类型（Q1=A, Q2=B, Q3=B，双前端同步）
level: L3
status: Done
created: 2026-12-31T01:40:00+08:00
adr: ADR-0068
---

# TC-0286 — ADR-0068：原生非标签 `union` 类型

## 1. 授权边界与白名单

- 文档：`docs/adr/0068-untagged-union-type.md`、`docs/adr/README.md`、`docs/00-index.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`（收口时同步）
- C11 前端：`src/tokens.h`、`src/tokens.c`、`src/lexer.c`、`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/irgen.c`
- L2 自举前端：`compiler/src/tokens.mtm`、`compiler/src/lexer.mtm`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`
- 测试：`tests/union/`（新建）

## 2. 五要素设计方案

1. **改动点与文件**：
   - 词法：`TOK_UNION` / `TK_UNION()` 关键字 `"union"`。
   - AST：`AST_STRUCT_DECL` / `StructDef` 新增 `is_union`（L2 复用 `AstNode.flags` 空闲位 `EF_UNION() = 524288`），支持 `union Name { f: T; ... }` 与泛型 `type Name(T) = union { f: T; ... };`（亦兼容 `type Name[T] = union { ... };`——对齐现有 `parse_type_alias` 语法）。
   - 布局：所有字段偏移恒为 `0`；非 `packed` 下 `total_align = max(field_align)`（与 `#[align(N)]` 取大），`packed` 下 `total_align = 1`；`total_size = align_up(max(field_size), total_align)`；复用现有聚合值拷贝、传参/返回/sret、`size_of`/`align_of`/`offset_of`。
   - 静态检查：
     - 空 `union`：`union '<Name>' must have at least one field`
     - 禁止继承
     - 禁止 `never` 字段（ADR-0067 Q3=A）
     - 禁止 `linear` 字段（ADR-0059）
     - 禁止非逃逸引用/视图字段（`ref`/`mut ref`/`Slice`/`Str`，ADR-0060 B1）
     - 禁止 `String` 字段（Q2=B，含未来删 `String` 的退役口径）
     - 读取 `union` 字段必须在 `unsafe` 块或 `unsafe function` 内：`reading union field '<field>' requires an unsafe block or function`（Q1=A：写字段与整体拷贝安全）
   - 泛型实例化：`ast_clone_subst`（C11）与 `mono_inst_struct`（L2）克隆并保留 `is_union` / `EF_UNION()`，并在实例化后复查 `never`/`linear`/`String`/引用禁令。
2. **技术取向**：复用现有 `struct` 符号表与聚合代码生成管线，零新增 IR 指令（I-02），所有校验在前端完成（I-03）。
3. **兼容性与影响面**：不改变既有 `struct` / `class` / `enum` 行为；全仓无任何 `union` 标识符冲突。
4. **被否决方案及理由**：
   - `#[union] struct` 属性语法：外观误导，与普通 `struct` 语义差异过大。
   - 无判别位 `enum`：与 `match` 穷尽性语义冲突。
   - 手动 `u8[N]` + 指针强转：无编译期对齐与尺寸推导，易错。
5. **验证方式与期望值来源**：
   - 新增 `tests/union/` 套件覆盖：基本读写与位重解释、多字段零偏移布局（`size_of`/`align_of`/`offset_of`）、`#[packed]`/`#[align(N)]`、嵌套 `struct`/`union`、泛型 `type Slot(T) = union { ... }`、负例（安全上下文读字段、含 `String`/`linear`/`never`/`ref` 字段、空 `union`）。
   - 收口运行 `python tools/verify.py --bootstrap`（退出码 `0`，L2 13 模块固定点一致，C11/L2 全量 0 Failed）。
