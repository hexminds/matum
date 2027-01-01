---
card_id: TC-0349
title: CM-15 S2：零堆 dynamic(Trait) 确定性 vtable 发射、值接收者 thunk 与间接调用降级（ADR-0077）
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T15:45:00+08:00
adr: ADR-0077
requirements: [FR-33]
---

# TC-0349 — CM-15 S2：零堆 `dynamic(Trait)` vtable 发射、thunk 与方法派发

## 1. 任务目标

依据已批准的 [ADR-0077](../../docs/adr/0077-zero-heap-dyn-trait.md)（`Accepted`）§4 与 §6，在 **C11 宿主前端**与 **L2 自举前端**同步落地 `dynamic(Trait)` 的 **S2 切片**：

1. **确定性 vtable 数据段发射**：按声明顺序（父 trait 深度优先、去重、跳过空标记父 trait，再追加自身方法）收集方法槽位；符号名为 `__vtbl_<Trait>__<Concrete>_<fnv1a8hex>`，每个槽位发射 1 个指针宽度符号地址（`dq` / `QWORD`）。
2. **直连与值接收者 thunk 跳板**：
   - 实现函数首参为 `pointer(C)` / `ref(C)` / `mut ref(C)` 时，vtable 槽位**直连**实现函数（零包装开销）。
   - 实现函数首参为值 `C` 时，发射确定性跳板函数 `__dthunk_<Trait>__<C>__<method>(data_ptr: pointer(byte), args...)`，解引用 `*cast(pointer(C), data_ptr)` 并调用真实实现函数。
3. **胖指针构造与方法间接调用降级**：
   - `as_dynamic(Trait, ptr_or_ref)` 构造 16 字节胖指针 `{ data_ptr, vtable_ptr }`（零堆分配）。
   - `dev.method(args...)` 加载 `data = dev.data_ptr`、`vtbl = dev.vtable_ptr`、`fn_ptr = *(vtbl + slot * 8)`，通过 `IRF_INDIRECT`（C11）/ `call rax`（L2）发起间接调用。
4. **独立目标与零堆验证**：覆盖 `--target=x64-freestanding --no-runtime` 编译且不引用 `malloc`/`realloc`/`free`。

## 2. 五要素设计方案

### 2.1 改动点与白名单文件

- **C11 前端**：
  - `src/ir/ir.h` / `src/ir/ir.c`：新增 `IR_INIT_SYMS`、`IrSymInit`（`name` / `export_name` / `is_user` / `overloaded` / `overload_index` / `is_plain_extern`）以及 `IrGlobal.init_syms` / `init_sym_count`。
  - `src/ir/ssa.c`：`ssa_lower_to_ir_with_meta` 同步拷贝 `init_arr` / `init_arr_len` / `is_rodata` / `init_syms` / `init_sym_count`。
  - `src/backend/x64_ir.c`：发射 `IR_INIT_SYMS` 全局数据（调用 `resolve_func_link_name` + `g_be->emit_data_sym_qword`）。
  - `src/backend/x64_ssa.c`：`is_agg` 纳入 `type_is_dyn_trait`。
  - `src/ir/irgen.c`：
    - `trait_collect_methods`（父 trait 深度优先去重，跳过空标记父 trait）。
    - `trait_find_impl_method`（同时匹配 `pointer(C)`/`ref(C)`/`mut ref(C)` 指针接收者与 `C` 值接收者，输出 `is_ptr_recv`）。
    - `ensure_dyn_vtable`（FNV-1a 8 位十六进制后缀、`__vtbl_<Trait>__<C>_<hash>`、按需生成值接收者 thunk `__dthunk_<Trait>__<C>__<method>` 并登记 `IR_INIT_SYMS` 全局）。
    - `lower_call_expr` 中 `as_dynamic(Trait, ptr_or_ref)` 分配 16 字节局部槽位并写入 `{ data_ptr, &vtable }`。
    - `lower_method_call_expr` 与 `expr_type_cx` 支持 `dynamic(Trait)` 方法解析与 `IRF_INDIRECT` 间接派发（`-O1` 下标记 `ssa_func->incomplete = 1`）。
    - 16 字节 `dynamic(Trait)` 的 `let` 赋值、参数传递、结构体字段、定长数组元素拷贝与返回走既有聚合槽位/拷贝通路。
- **L2 自举前端**：
  - `compiler/src/codegen_ctx.mtm`：新增 vtable 登记表与 thunk 队列字段。
  - `compiler/src/codegen_data.mtm`：发射已登记的只读 vtable 数据（`__vtbl_...` + `dq` 槽位）。
  - `compiler/src/codegen_mono.mtm`：`as_dynamic` 一致性检查支持指针/引用接收者与值接收者。
  - `compiler/src/codegen_x64.mtm`：同步 `as_dynamic` 胖指针构造、thunk 发射、以及 `dev.method(args...)` 间接调用降级。
- **测试**：
  - `tests/dynamic_trait/` 新增运行期用例：`test_heterogeneous_array.mtm`、`test_supertrait_dispatch.mtm`、`test_value_receiver_thunk.mtm`、`test_freestanding_no_heap.mtm`。

### 2.2 技术取向

- IR 保持完全平台无关：仅用 `IR_INIT_SYMS` + 既有 `IR_LEA` / `IR_LOAD_IND` / `IR_STORE_IND` / `IR_CALL (IRF_INDIRECT)`，不在 `src/ir/` 泄漏任何寄存器或汇编方言（红线 #6 / I-02）。
- 符号名复用既有 `resolve_func_link_name` 与 `g_be->emit_data_sym_qword`，自动兼容 Win64 Tatum、Win64 MASM、Linux ELF64、macOS Mach-O。
- 值接收者 thunk 以纯 `IrFunc`（C11）或标准汇编函数（L2）发射，无需额外 ABI 特例。

### 2.3 兼容性与影响面

- 存量静态 trait 约束（`A: TraitName`）与 `impl Trait for Type;` 行为完全保持不变。
- `dynamic(Trait)` 仅在构造与方法派发时触发 vtable/thunk 生成，不增加未使用程序的产物开销。

### 2.4 被否决方案及理由

- 否决为所有实现统一生成 thunk：违背 ADR-0077 §4，指针/引用接收者应直连实现函数以保持零包装开销。
- 否决在 `src/ir/` 直接拼装 `.quad` / `dq` 字符串：违反不变量 I-02 与红线 #6。

### 2.5 验证方式与期望值来源

- TDD：先补 `tests/dynamic_trait/` 运行期用例确认红阶段。
- C11：`python tools/test.py -c dynamic_trait`。
- L2：`python tools/test.py -c dynamic_trait --compiler bootstrap/l2_stage3.exe`。
- 收口：`python tools/verify.py --bootstrap` 退出码 `0`。

## 3. 验收标准

- [x] `test_heterogeneous_array.mtm`（`dynamic(Writer)[2]` 含指针接收者实现）在双前端返回预期值 `4`。
- [x] `test_supertrait_dispatch.mtm`（`trait ReadWrite: Reader` 继承链 + 多态派发）在双前端返回预期值 `17`。
- [x] `test_value_receiver_thunk.mtm`（值接收者 `struct Point` 经 thunk 派发）在双前端返回预期值 `42`。
- [x] `test_freestanding_no_heap.mtm` 在 `--target=x64-freestanding --no-runtime` 下编译通过且汇编产物不含 `malloc`/`realloc`/`free`。
- [x] `python tools/verify.py --bootstrap` 退出码 `0`。
