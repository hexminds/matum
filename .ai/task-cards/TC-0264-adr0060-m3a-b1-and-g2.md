---
card_id: TC-0264
title: ADR-0060 M3a：B1 非逃逸引用禁令与 G2 裸可变全局 unsafe 隔离（双前端）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T06:26:00+08:00
---

# TC-0264 ADR-0060 M3a：B1 非逃逸引用禁令与 G2 裸可变全局 `unsafe` 隔离

## 1. 任务目标

按已批准的 [ADR-0060](../../docs/adr/0060-borrow-exclusivity-and-global-isolation.md)（`Accepted`）切片 **M3a**，在 C11 前端（`src/ir/irgen.c`）与 L2 自举前端（`compiler/src/sema_mem.mtm`）同步落地两项低耦合、零运行时开销的静态检查：

1. **B1（非逃逸第二类引用）**：
   - 禁止 `ref(T)` / `mut ref(T)`（含元素为引用类型的定长数组）出现在 `struct` / `class` 字段声明中；
   - 禁止 `ref(T)` / `mut ref(T)`（含引用数组）出现在顶层全局变量声明中；
   - 覆盖泛型结构体实例化场景（`type Box[T] = struct { val: T }` 用 `ref(i32)` 实例化时触发同等字段诊断）。
2. **G1～G2（全局可变状态 `unsafe` 隔离）**：
   - `const` 全局变量在安全区可直接读取（G1，0 额外指令，仍禁止写入/`borrow_mut`）；
   - 未标 `const` 的裸可变全局变量，在 `unsafe` 块/函数外禁止直接读取、写入、取地址（`address(g)`）或借用（`borrow(g)` / `borrow_mut(g)`）（G2）。

> **范围红线**：只做 **M3a**（B1 + G1～G2）；**不做** M3b（Polonius CFG/loan 独占借用与 R1 返回借用绑定）、**不做** M3c（V1 `Slice`/`Str` 内置视图迁移与 `RawSlice`/`RawStr`）、**不做** G3 标准库同步原语（`SpinLock`/`IrqCell`/`OnceInit`）。

## 2. 五要素设计方案

1. **改动点与文件**：
   - **C11 前端（`src/ir/irgen.c`）**：
     - 扩展 `check_linear_decls(program)` 或新增同级 `check_ref_and_global_safety(program)`（位于 `irgen.c` 声明检查阶段，`lower_function` 之前）：
       - 扫描 `AST_STRUCT` / `AST_CLASS` 字段与单态化后的泛型结构体实例，拦截 `ref(...)` / `mut ref(...)` 及含引用元素的定长数组，报错 `reference type cannot be stored in struct field '<field>'`；
       - 扫描顶层 `AST_VAR_DECL` 全局变量，拦截引用类型，报错 `reference type cannot be used in global variable '<name>'`。
     - 在函数体静态检查（`lower_function` 或 `check_definite_init` 邻接 pass）中追踪当前是否处于 `unsafe` 函数/`unsafe` 块内，收集全局非 `const` 变量集合；遇到对裸可变全局的读、写、`address(g)`、`borrow(g)`、`borrow_mut(g)` 且 `!in_unsafe` 时报错 `access to mutable global '<name>' requires unsafe block`。
   - **L2 自举前端（`compiler/src/sema_mem.mtm` & `compiler/src/codegen_x64.mtm`）**：
     - 在 `compiler/src/sema_mem.mtm` 新增同构 `check_b1_decls(sc, prog)` 与 `check_g2_globals(sc, fn_idx)`，诊断文案与 C11 逐字一致；
     - 在 `codegen_x64.mtm` 的 `emit_unit_mod` / `emit_func` 调用点接入（保持 `codegen_x64 → sema_mem` 单向依赖）。
   - **存量兼容迁移（开工前先盘点）**：
     - 实测盘点 `tests/`、`src/lib/` 与 `compiler/src/` 中在非 `unsafe` 函数里直接读写裸可变全局的用例/代码：
       - 若为合法测试全局布局/赋值的用例 → 显式包裹 `unsafe { ... }`（或将只读全局改为 `const`），**不删用例、不弱化断言**；
       - `compiler/src/codegen_x64.mtm` 等文件中若存在未标 `unsafe` 的全局状态访问函数，按最小面显式标记 `unsafe` 或包裹 `unsafe { ... }`，确保 L2 13 模块固定点自举通过。
   - **测试新增**：
     - 新增 `tests/borrow_b1_g2/` 套件（含 `meta.json` 与 `test.py`）：覆盖 B1（struct 字段 `ref`/`mut ref`/引用数组、class 字段、泛型 `Box[ref(i32)]`、全局变量 `ref`/`mut ref` 正负例）与 G1/G2（`const` 全局安全读正例、裸可变全局安全读/写/`address`/`borrow`/`borrow_mut` 负例、`unsafe` 块/函数内读写正例）。
2. **技术取向**：
   - 全部检查在前端 AST/语义阶段一次性完成（I-01 / I-03），后端与 `src/ir/` 零改动（I-02 / I-12）；
   - B1 与 G2 的诊断文案严格逐字对齐 `ADR-0060` 决策 6 表格；
   - 局部声明作用域优先：若函数内局部变量/参数与全局变量同名，局部变量遮蔽全局变量，**不误报** G2。
3. **兼容性与影响面**：
   - 破坏性变化：安全区内直接读写裸可变全局的既有代码/测试会触发 G2 编译错误，需按上述规则包裹 `unsafe` 或改为 `const`；
   - B1 若在存量 `tests/` 中命中“结构体字段存 `ref`”，同样需逐条核实并调整夹具（注：C4 局部逃逸与 ADR-0033 测试可能存在少量构造样本）；
   - `compiler/` 自举包是最大影响面之一：已在 `codegen_x64.mtm` 观测到大量 `let g_...` 顶层变量，开工第一步先跑基线筛出非 `unsafe` 访问点数量再最小化处理。
4. **被否决方案及理由**：
   - **为存量测试添加 `--allow-unsafe-globals` 逃生开关**：会削弱安全边界并长期留下两套语义口径，违背 `AGENTS.md`「不削弱测试」与 ADR-0060 设计初衷；
   - **把 `G2` 延后到 M3c 再开**：G2 本身是独立、低耦合的语法/作用域检查，早开可以尽早把裸可变全局暴露出来，防止 M3b 开发期间新增更多安全区全局依赖；
   - **在 `src/parser.c` 里直接拦截 B1**：会遗漏泛型单态化实例化（如 `Box[ref(i32)]`）且不利于与 `sema_mem.mtm` 对齐。
5. **验证方式与期望值来源**：
   - 新增 `tests/borrow_b1_g2/` 套件（双前端均跑通，负例断言逐字诊断文案片段）；
   - `python tools/format.py src/ir/irgen.c`；
   - `python tools/verify.py --bootstrap` 退出码 `0`（含文档/协作门禁、C11 全量并发、L2 13 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe`、L2 全量 0 Failed）。

## 3. 验收标准

- [x] `struct` / `class` 字段（含引用数组与泛型实例化 `Box[ref(i32)]`）出现 `ref(T)` / `mut ref(T)` 时，双前端均报 `reference type cannot be stored in struct field '<field>'`；
- [x] 全局变量声明为 `ref(T)` / `mut ref(T)` 时，双前端均报 `reference type cannot be used in global variable '<name>'`；
- [x] `const` 全局变量在安全区可正常读取（G1），无额外开销；
- [x] 非 `const` 裸可变全局在安全区被读、写、`address`、`borrow`、`borrow_mut` 时，双前端均报 `access to mutable global '<name>' requires unsafe block`；在 `unsafe` 块/函数内均正常通过；局部变量遮蔽同名全局时不误报；
- [x] 存量测试中受影响的合法裸全局用例已完成最小化 `unsafe` / `const` 迁移，无删除用例、无弱化断言；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（C11 全量 **966/966**、L2 13 模块固定点 `0CAB54A78591DD0ECBC66AEA91D5553B91054B52683F2773FB66EB37317ABBE0` 一致、L2 全量 **739/739** 0 Failed）。
