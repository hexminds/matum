---
card_id: TC-0280
title: ADR-0066 S1：零大小单元类型 ()（ZST）与 void 返回等价性（双前端）
level: L3
status: Done
owner: funnyddq
created: 2026-12-30T14:42:00+08:00
related_adrs: [ADR-0066, ADR-0057]
---

# TC-0280：ADR-0066 S1 单元类型 `()`（ZST）双前端落地

## 1. 背景与授权边界

按已批准的 [ADR-0066](../../docs/adr/0066-unit-and-tuple-types.md)（`Accepted`，2026-12-30，Q1=A, Q2=A, Q3=B），先行落地 **S1**：零大小单元类型 `()`（`TYPE_UNIT = 24`，`size_of(()) == 0`，`align_of(()) == 1`），打通 `let u: () = ();`、`function f(): ()`（与 `void` 返回位置等价）、`let x: void` 显式报错、`Result((), E)` 与 `Option(())`（含 `match` / `?` 传播）。多元组 `(A, B, ...)`、`.0/.1`、`let (a, b)` 与 `match` 元组模式归 S2 另卡实施。

## 2. 五要素设计方案

1. **改动点与文件**：
   - C11：`src/types.h`（`TYPE_PRIM_COUNT` `24u→25u`）、`src/ast.h`（`TYPE_UNIT`、`AST_UNIT`）、`src/ast.c`（`ast_new_unit`、`type_name`、`struct_field_type_size`/`align`）、`src/parser.c`（`parse_type_spec` 识别 `()`、`parse_primary` 识别 `()`、`parse_var_decl` 拒绝裸 `void`）、`src/ir/irgen.c`（`AST_UNIT` 降级、`size_of`/`align_of`、`void`/`()` 返回位置等价、`Result((), E)`/`Option(())` 零尺寸负载）、`src/backend/x64_common.c`（`type_size`/`type_align`）、`src/backend/x64_ir.c` & `src/backend/backend_8086.c`（`TYPE_UNIT` 按 0 字节无操作处理）。
   - L2：`compiler/src/ast.mtm`（`AST_UNIT()=49`）、`compiler/src/parser.mtm`（`()` 类型与字面量）、`compiler/src/codegen_x64.mtm`（`TY_UNIT()=22`、`size_of`/`align_of`、`emit_expr(AST_UNIT)`、`void`/`()` 返回等价、`let x: void` 报错）、`compiler/src/backend_8086.mtm`（如有 `TY_VOID` 分支同步）。
   - 测试：新增 `tests/unit_tuple/`（`meta.json`、`test.py`、正例/边界/负例）。
2. **技术取向**：复用既有 `TYPE_VOID` 的零操作发射路径与 `ADR-0057` 预留 `TypeId` 槽位 `24`，不在 `src/ir/` 新增指令。
3. **兼容性与影响面**：完全兼容存量 `function f(): void`（返回位置 `void` 与 `()` 等价）；禁止裸 `void` 变量声明（新增显式诊断 `void cannot be used as a variable type`）；不影响既有 `struct`/`enum`/`str`/`rune`。
4. **被否决方案**：
   - 使用 `struct Unit {}` 代替内核 `()`：无法获得真正的 `size_of == 0` 与 `void` 返回等价语义。
   - 在 S1 同时改动多元组与 `match` 递归模式：改动面过大，不利于双前端锁步与固定点排查。
5. **验证方式与期望值来源**：
   - 先写会红的 `tests/unit_tuple/` 用例（TDD）；
   - 单套件 `python tools/test.py -c unit_tuple` 验证；
   - 收口运行 `python tools/verify.py --bootstrap`（退出码 `0`、双前端全绿、L2 13 模块二进制固定点一致）。

## 3. 验收标准

- [x] `let u: () = ();`、`size_of(()) == 0`、`align_of(()) == 1` 双前端通过；
- [x] `function f(): ()` 无 `return` / `return;` / `return ();` 与 `function g(): void { return (); }` 双前端通过；
- [x] `Result((), i32)` / `Option(())` 构造、`match`、`?` 双前端通过；
- [x] `let x: void = ();` 双前端编译报错并逐字匹配 `void cannot be used as a variable type`；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`。
