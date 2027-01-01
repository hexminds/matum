---
card_id: TC-0273
title: 清理历史 AST_NEW / AST_DELETE / IR_NEW / IR_DELETE 与 L2 AST_OBJ_NEW / AST_OBJ_DEL 死代码
status: Done
level: L2
owner: funnyddq
created: 2026-12-30T10:50:00+08:00
adr: ADR-0062
---

# TC-0273 清理历史 `new`/`delete` AST、IR 与后端死代码

## 1. 五要素设计方案

1. **改动点与文件**：
   - C11：`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/ir/ir.h`、`src/ir/ir.c`、`src/ir/irgen.c`、`src/ir/ssa.c`、`src/backend/x64_ir.c`、`src/backend/backend_8086.c`
   - L2：`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/main.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/sema_mem.mtm`、`compiler/src/backend_8086.mtm`
2. **技术取向**：
   - 保留双前端 `parser` 中对 `TOK_NEW`/`TOK_DELETE`（C11）与 `"new"`/`"delete"`（L2）的 D-A `compile_error` 诊断，并做最小错误恢复（返回 `ast_new_null()` / `-1`），**不再**构造 `AST_NEW` / `AST_DELETE` / `AST_OBJ_NEW` / `AST_OBJ_DEL` 节点。
   - 删除 C11 侧全部 `AST_NEW` / `AST_DELETE` / `ast_new_new` / `ast_new_delete` / `parse_delete` / `lower_new` / `g_allocator_diag` / `IR_NEW` / `IR_DELETE` / `emit_new` 死代码与枚举项（保留 `g_freestanding` 等仍在使用的逻辑）。
   - 删除 L2 侧全部 `AST_OBJ_NEW` / `AST_OBJ_DEL` 枚举函数与分支。
3. **兼容性与影响面**：
   - 语言表层行为零变化：`new`/`delete` 仍报 `new/delete are removed; use explicit Allocator (alloc_raw/free_raw or Arena)`。
   - `malloc`/`realloc`/`free` unmangled 保留符号逻辑保持不变。
   - 内部 AST/IR 枚举编号因删除死项前移，所有调用点同批编译，无持久化序列化格式受影响。
4. **至少一条被否决方案及理由**：
   - **只删后端分支、保留 `AST_NEW`/`IR_NEW` 枚举占位**：否决，用户明确要求清理历史枚举与后端死代码，留空占位会持续造成维护与审计噪音。
5. **验证方式与期望值来源**：
   - `python tools/format.py` 检查并格式化修改过的 C11 文件；
   - `python tools/verify.py --bootstrap` 全绿（C11 全量 54 套件 + L2 13 模块固定点 + L2 全量 54 套件 0 Failed）。

## 2. 验收标准

- [x] 全仓 `src/` 与 `compiler/src/` 不再含 `AST_NEW` / `AST_DELETE` / `IR_NEW` / `IR_DELETE` / `AST_OBJ_NEW` / `AST_OBJ_DEL` 枚举与死代码；
- [x] `new` / `delete` 的 D-A `compile_error` 诊断保持不变；
- [x] `python tools/verify.py --bootstrap` 退出码 0，L2 13 模块固定点一致（`621E4CD400FBA0BED1EDC250759046CDBABE7F8BB0D16E71399D83B963F8DB09`）。
