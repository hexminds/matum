---
card_id: TC-0266
title: ADR-0060 M3b-2：非重叠字段拆分借用、R1 返回借用隐式绑定、实参别名与 linear 消费冻结（双前端）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T07:32:00+08:00
---

# TC-0266 ADR-0060 M3b-2：非重叠字段拆分借用、R1 返回借用隐式绑定、实参别名与 linear 消费冻结

## 1. 任务目标

按已批准的 [ADR-0060](../../docs/adr/0060-borrow-exclusivity-and-global-isolation.md)（`Accepted`）在 **M3b-1**（`TC-0265`，已落地 `fc0f1f1`）的精简版 Polonius CFG/loan 数据流底座上完成 **M3b-2**，在 C11 前端（`src/ir/irgen.c`）与 L2 自举前端（`compiler/src/sema_mem.mtm`）同步补齐四项能力：

1. **同结构体非重叠字段拆分借用**：
   - 将 `place` 从单根标识符扩展为 `base(.field)*` 规范化路径（如 `s`、`s.a`、`s.b`、`s.inner.x`）；
   - 两个路径共享根 `base` 但在某一字段层级分叉（如 `s.a` 与 `s.b`）判定为**不相交（disjoint）**，允许同时持有 `borrow_mut(s.a)` 与 `borrow_mut(s.b)`；
   - 一方是另一方的前缀（如 `s` 与 `s.a`）判定为**重叠（overlapping）**，按既有 XOR 冲突矩阵拦截；
   - 数组/切片下标借用（如 `a[i]` 与 `a[j]`）保守归为同根 `a`（重叠）。
2. **与 M2 `linear` 线性消费冻结联动**（回应 `ADR-0059` 复审触发条件）：
   - 对变量 `x` 执行消费操作（移动赋值、`return x`、按值传参、`linear_into_raw(x)`）时，若 `x`（或其子字段路径）存在活跃 `borrow` / `borrow_mut`，报 `compile_error`：
     - `cannot consume linear variable '<name>' while it is borrowed`
3. **函数调用实参别名检查**：
   - 同一次调用中若出现两个重叠路径的引用实参，且至少一个是 `borrow_mut(...)`（如 `foo(borrow_mut(x), borrow(x))`、`foo(borrow_mut(s), borrow_mut(s.a))`），直接按冲突矩阵报错。
4. **R1 返回借用隐式绑定与调用点借用传递**：
   - 返回类型为 `ref(T)` / `mut ref(T)` 的函数必须至少包含一个 `ref`/`mut ref` 形参，否则报 `compile_error`：
     - `cannot return reference without an input reference parameter`
   - 调用返回引用（或已知携带输入借用）的函数时（如 `let p = get(borrow(v), 0);`），将返回值 origin 保守 `subset` 绑定至该次调用中**全部**输入 loan/origin，从而拦截 `let p = get(borrow(v), 0); push(borrow_mut(v), x); print(dereference(p));` 这类扩容 UAF。

> **范围红线**：本卡为 **M3b-2**，**不做** M3c（`Slice`/`Str` 内置视图迁移与 `RawSlice`/`RawStr`）；受控文档同步（`docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`）另开收尾卡或在本卡确认后一并说明。

## 2. 五要素设计方案

1. **改动点与文件**：
   - **C11 前端（`src/ir/irgen.c`）**：
     - 扩展 `BxCtx` 的 `place` 表示为 `{ root, depth, fields[BX_MAX_FIELD_DEPTH] }`（`BX_MAX_FIELD_DEPTH = 4`），新增 `bx_places_overlap(const BxPlace *a, const BxPlace *b)`；
     - 在 `BxCtx` 中标记变量 `orig_is_linear[BX_MAX_ORIGINS]`，新增事件 `BX_EV_CONSUME_LINEAR`，在 `AST_VAR_DECL` / `AST_ASSIGN` / `AST_RETURN` / `AST_FUNC_CALL`（含 `linear_into_raw`）消费线性变量时发出，并在 `bx_report_conflict` 中按重叠路径检查并报告 `cannot consume linear variable '<name>' while it is borrowed`；
     - 在 `bx_build_expr` 的 `AST_FUNC_CALL` / `AST_METHOD_CALL` 中收集本次调用产生的引用实参（`BX_RES_LOAN` / `BX_RES_ORIGIN`），检查同次调用内的两两重叠别名（含 `mut`），若冲突则即时发出 `ADR-0060` 决策 6 诊断；
     - 在 `check_borrow_xor` 入口校验函数返回类型：若返回 `ref(T)` / `mut ref(T)` 且无任何 `ref`/`mut ref` 形参，报 `cannot return reference without an input reference parameter`；
     - 调用表达式返回值若绑定到 `let r = call(...)` / `r = call(...)`，且实参中包含借用/引用（`BX_EV_SUBSET_MULTI` 或向 `BX_EV_ASSIGN_LOAN` 记录多来源），将本次调用的输入 loan/origin 集合全部传播至接收变量 `r`（M3b-2 简化：仅需在调用点记录 `call_arg_loans[]` bitset 并绑定至 `dst_origin`）。
   - **L2 自举前端（`compiler/src/sema_mem.mtm`）**：
     - 与 C11 `check_borrow_xor` 逐行同构扩展：`place` 字段路径数组与 `bx_places_overlap`、`linear` 标记与 `BX_EV_CONSUME_LINEAR`、调用实参两两别名检查、R1 返回引用无引用形参诊断、调用返回值多来源 `subset` 传播。
   - **存量用例迁移（遵循 `AGENTS.md` §5 v0.18 规则）**：
     - 已排查：`tests/refs/test_escape_param_and_global.mtm` 中的 `global_ref()` 无引用形参却返回 `ref(i32)`，将被 R1 明确禁止；
     - 按最小面迁移：原 `test_escape_param_and_global.mtm` 保留 `id_ref(borrow(x))` 与参数透传正例（更新对应 `ExpectOutput` 或改为 `id_ref(borrow(g_val))`），同时将 `global_ref()` 单独迁入 `tests/borrow_xor/` 负例 `err_r1_no_ref_param.mtm` 并逐字断言 `cannot return reference without an input reference parameter`。
   - **新增测试（`tests/borrow_xor/` 扩展）**：
     - 正例：`ok_disjoint_fields.mtm`（同时 `borrow_mut(s.a)` 与 `borrow_mut(s.b)`）、`ok_r1_id_ref_non_conflict.mtm`（调用返回借用并在末次使用后修改原对象）；
     - 负例（逐字断言 `ADR-0060` 决策 6 诊断）：
       - `err_overlap_struct_and_field.mtm`（`s` 与 `s.a` 重叠）
       - `err_overlap_array_index.mtm`（`a[0]` 与 `a[1]` 保守重叠）
       - `err_consume_linear_while_borrowed.mtm`（`cannot consume linear variable 'h' while it is borrowed`）
       - `err_call_arg_alias_mut_shared.mtm`（`foo(borrow_mut(x), borrow(x))`）
       - `err_call_arg_alias_mut_mut.mtm`（`foo(borrow_mut(s), borrow_mut(s.a))`）
       - `err_r1_no_ref_param.mtm`（`cannot return reference without an input reference parameter`）
       - `err_r1_call_uaf_mutate.mtm`（`let p = id_ref(borrow(x)); x = 20; print(dereference(p));` → `cannot assign to 'x' while it is borrowed`）
2. **技术取向**：
   - 继续保持全部检查在 C11 `src/ir/irgen.c` 与 L2 `compiler/src/sema_mem.mtm` 中一次性完成（I-01 / I-03），零新 IR 指令、零后端改动、零运行时开销；
   - 字段路径用固定长度段数组（`depth <= 4`，超深保守截断为前缀，即按更大范围重叠处理，绝不漏报）；
   - R1 调用点借用传递使用**多来源绑定**（`BX_RES_CALL_DEPS` 记录本次调用中至多 8 个输入 loan/origin），在 `let r = f(...)` / `r = f(...)` 时为每个来源生成 `BX_EV_ASSIGN_LOAN` / `BX_EV_SUBSET`，无需修改不动点引擎核心结构；
   - 诊断文案严格逐字对齐 `ADR-0060` 决策 6。
3. **兼容性与影响面**：
   - 已知影响面：`tests/refs/test_escape_param_and_global.mtm` 的 `global_ref()` 被 R1 禁止（已规划迁入负例 + 最小面保留原正例意图）；
   - `compiler/` 自举源码与其余 53 个套件待实现后通过 `verify.py --bootstrap` 全量实测暴露并按同样口径处理。
4. **被否决方案及理由**：
   - **仅用字符串拼接 `"s.a"` 做相等比较**：无法区分前缀重叠（`s` vs `s.a`），会导致漏报；
   - **做数组符号索引证明（`a[i]` vs `a[j]`）**：超出 `ADR-0060` 决策 3.2 边界，显著增加双前端复杂度与维护风险；
   - **保留 `global_ref()` 为 R1 例外（仅因 `unsafe` 块放行）**：违背 `ADR-0060` 决策 4 明确契约（「无任何引用形参却声明返回 `ref(T)`/`mut ref(T)` 的函数，报 `compile_error`」）。
5. **验证方式与期望值来源**：
   - `tests/borrow_xor/` 全部新增正/负例（双前端逐字断言诊断）；
   - `python tools/format.py src/ir/irgen.c`；
   - `python tools/verify.py --bootstrap` 退出码 `0`（文档门禁、C11 全量、L2 13 模块固定点、L2 全量 0 Failed）。

## 3. 验收标准

- [x] 双前端均支持同结构体非重叠字段拆分借用（`s.a` vs `s.b` 通过，`s` vs `s.a` 与 `a[0]` vs `a[1]` 拦截）；
- [x] 双前端均支持 `linear` 消费冻结检查（逐字匹配 `cannot consume linear variable '<name>' while it is borrowed`）；
- [x] 双前端均支持同一次调用实参重叠别名检查；
- [x] 双前端均支持 R1 返回借用无引用形参诊断（逐字匹配）及调用点多来源借用传递；
- [x] `tests/refs/test_escape_param_and_global.mtm` 失效旧写法按 `AGENTS.md` §5 迁入负例 `err_r1_no_ref_param.mtm` 并保留原逃逸测试意图；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（C11 999/999、L2 13 模块固定点 `A2174257EC1213588F34537609DA0FDDDE09369763EA93AE4726AAA20DFE4D9C`、L2 772/772）。
