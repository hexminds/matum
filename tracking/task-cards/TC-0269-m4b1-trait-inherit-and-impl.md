---
card_id: TC-0269
title: ADR-0062 M4b-1：trait 继承（: Super）与显式标记实现（impl Trait for Type;）（双前端）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T08:54:00+08:00
adr: ADR-0062
---

# TC-0269 ADR-0062 M4b-1：`trait` 继承与 `impl Trait for Type;` 显式标记实现

## 1. 五要素设计方案

1. **改动点与文件**：
   - C11 前端：`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/ir/irgen.c`
   - L2 自举前端：`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`
   - 测试：`tests/allocator/` 新增正/负例（继承 + 显式标记实现 + 缺失标记/未知父 trait/未知 trait/缺父签名）
2. **技术取向**：
   - **上下文关键字** `impl` 与 `for`（不新增全局保留字，避免误伤存量变量/字段名）；
   - `trait Sub: Super1, Super2 { ... }`：在 `AST_TRAIT_DECL` 记录父 trait 列表（C11 动态字符串数组，L2 在 `parser.mtm` / `codegen_x64.mtm` 记录于 trait 元数据表）；
   - `impl Trait for Type;`：新增 `AST_IMPL_TRAIT` 节点（保存 trait 名与 target 类型名）；
   - 语义校验：
     - 父 trait 必须存在（否则 `unknown supertrait '<Name>'`）；
     - `impl Trait for Type;` 中的 trait 必须存在（否则 `unknown trait '<Name>'`），且 `Type` 必须递归满足 `Trait` 及其所有父 trait 的方法签名族；
     - 泛型函数实参校验 `A: Trait` 时：若 `Trait` 为空体（marker trait）或带有父 trait，则要求具体类型 `T` 存在显式 `impl Trait for T;`（否则报 `type '<T>' does not implement trait '<Trait>'`）；同时递归校验父 trait 约束；
     - 存量非空且无父 trait 的 `trait Allocator { ... }` 保持原有结构化签名匹配，完全向后兼容。
3. **兼容性与影响面**：
   - 零运行时开销：`AST_IMPL_TRAIT` 不发射任何 IR 或汇编；
   - 不影响既有 `tests/allocator/`、`src/lib/alloc.mtm` 与 L2 自举代码；
   - `M4b-2`（`Arena-1/2`）与 `M4b-3`（D-A `new`/`delete` 淘汰）在后续独立任务卡实施。
4. **至少一条被否决方案及理由**：
   - **N-A（约定式空壳函数 `non_blocking_marker`）**：用户拍板否决，改为正统的 `trait Sub: Super` + `impl Trait for Type;`（N-B）；
   - **把 `impl` / `for` 做成全局保留字**：否决，上下文关键字风险更小且不破坏存量标识符。
5. **验证方式与期望值来源**：
   - 新增 `tests/allocator/` 正例与 `compile_error` 负例，先红后绿；
   - `python tools/test.py -c allocator` 快测；
   - `python tools/verify.py --bootstrap` 全绿（C11 全量 + L2 13 模块固定点 + L2 全量 0 Failed）。

## 2. 验收标准

- [x] 双前端均支持 `trait Sub: Super { ... }` 与 `impl Trait for Type;` 解析；
- [x] 双前端对 `unknown supertrait '<Name>'`、`unknown trait '<Name>'`、`type '<T>' does not implement trait '<Trait>'` 及缺父 trait 方法签名均报逐字一致的 `compile_error`；
- [x] 正例（如 `trait NonBlockingAllocator: Allocator {}` + `impl NonBlockingAllocator for Arena;` + `function on_irq[A: NonBlockingAllocator](a: A)`）双前端编译运行通过；
- [x] `python tools/verify.py --bootstrap` 退出码 0，L2 13 模块固定点 SHA256 一致（`FA434D5CB511561058D996BF87BBDAABBE1F21C7E300FD38A0F994D200A37343`）。
