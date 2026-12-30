---
card_id: TC-0267
title: ADR-0060 M3c：Slice/Str 内置非逃逸借用视图（B1/R1）与 RawSlice/RawStr 迁移（双前端）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T07:50:00+08:00
---

# TC-0267 ADR-0060 M3c：Slice/Str 内置非逃逸借用视图与 RawSlice/RawStr 迁移

## 1. 任务目标

按已批准的 [ADR-0060](../../docs/adr/0060-borrow-exclusivity-and-global-isolation.md)（`Accepted`）决策 5，在 M3a（`TC-0264`）与 M3b（`TC-0265` / `TC-0266`）基础上落地 **M3c**：

1. 在 `src/lib/core.mtm` 与 `src/lib/memory.mtm` 中提供 POD 类型 `RawSlice(T)`、`RawSlice`、`RawStr`（供 `unsafe` 持久化、FFI 与自举内部缓冲结构使用，允许存入结构体字段与全局变量）。
2. 在 C11 前端（`src/ir/irgen.c`）与 L2 自举前端（`compiler/src/sema_mem.mtm`）中将 `Slice`、`Slice(T)`、`Str` 识别为内置非逃逸借用视图类型（底层仍为 `{ptr/data, length}` 胖指针，零额外运行期字段），并施加：
   - **B1（非逃逸）**：禁止存入 `struct` / `class` 字段与顶层全局变量（`RawSlice` / `RawSlice(T)` / `RawStr` 放行），诊断文案严格复用 `ADR-0060` 决策 6：
     - `reference type cannot be stored in struct field '<field>'`
     - `reference type cannot be used in global variable '<name>'`
   - **R1（返回借用隐式绑定）**：非 `unsafe`（安全）函数若返回 `Slice` / `Slice(T)` / `Str`，必须至少包含一个 `ref` / `mut ref` 或视图（`Slice` / `Slice(T)` / `Str`）形参，否则报：
     - `cannot return reference without an input reference parameter`
   - `unsafe` 函数（如 `cstr_to_bytes`、`cstr_to_str_unchecked`、`make_slice3` 从裸指针 / `CStr` / `RawSlice` / `RawStr` 构造视图）按 `ADR-0060` 决策 5.3 豁免 R1 签名约束。

> **范围说明**：经全仓排查，`src/lib/`、`compiler/src/` 与 `tests/` 中均无任何 `struct` 字段或全局变量使用 `Slice` / `Slice(T)` / `Str`（零存量结构体迁移冲击）。`mut Slice(T)` 新语法暂不在既有解析器中，且全仓无任何用法，留作后续增量切片；受控文档同步（`docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`）不在本卡扩大范围。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `src/lib/core.mtm`：新增泛型 POD `type RawSlice(T) = struct { data: pointer(T); length: usize; };`（与 `Slice(T)` / `RawSlice` 共存）。
   - `src/lib/memory.mtm`：新增非泛型 POD `struct RawSlice { data: pointer(byte); length: usize; }` 与 `struct RawStr { ptr: pointer(byte); length: usize; }`。
   - `src/ir/irgen.c`：
     - 新增 `ir_type_is_view(VarType t)`（剥离 `const` 后通过 `type_struct_name(t)` 剥离命名空间前缀，匹配 `"Slice"`、`"Str"` 或前缀 `"Slice__T"`，显式排除 `"RawSlice"` / `"RawStr"`）；
     - 新增 `ir_type_is_non_escaping(VarType t)` = `ir_type_is_ref_any(t) || ir_type_is_view(t)`；
     - `check_b1_decls` 使用 `ir_type_is_non_escaping` 校验结构体字段与顶层全局变量；
     - `check_borrow_xor` 的 R1 检查：
       - `ir_type_is_ref_any(ret)`：保持严格（无论是否 `unsafe`，须有 `ir_type_is_ref_any` 形参）；
       - `!decl->is_unsafe && ir_type_is_view(ret)`：须至少有一个 `ir_type_is_non_escaping` 形参，否则报 `cannot return reference without an input reference parameter`。
   - `compiler/src/sema_mem.mtm`：
     - 新增 `b1_node_is_view(sc, np)`（`np.ptr_depth == 0 && np.type_tok >= 0 && (np.flags & (TF_REF | TF_MREF)) == 0`，匹配 token 文本 `"Slice"` 或 `"Str"`，天然排除 `RawSlice` / `RawStr` 与 `pointer(Slice)` / `pointer(Str)`）；
     - 新增 `b1_node_is_non_escaping(sc, np)` = `b1_node_is_ref(np) || b1_node_is_view(sc, np)`；
     - `check_b1_decls` 使用 `b1_node_is_non_escaping`；
     - `check_borrow_xor` 的 R1 检查与 C11 逐字同构（安全函数返回视图时检查 `b1_node_is_non_escaping` 形参；`is_unsafe` = `(fp.flags / 2) % 2`）。
   - `tests/borrow_xor/`：新增 M3c 正/负例：
     - 正例：`ok_m3c_raw_views_in_struct.mtm`、`ok_m3c_view_local_and_param.mtm`
     - 负例：`err_m3c_b1_struct_slice.mtm`、`err_m3c_b1_struct_slice_generic.mtm`、`err_m3c_b1_struct_str.mtm`、`err_m3c_b1_global_slice.mtm`、`err_m3c_b1_global_str.mtm`、`err_m3c_r1_safe_return_str.mtm`、`err_m3c_r1_safe_return_slice.mtm`
2. **技术取向**：
   - 纯编译期静态检查，零新增 IR 指令、零后端改动、零运行时开销（I-01 / I-02 / I-03）。
   - C11 按 `type_struct_name` 剥离命名空间前缀后判定（兼容泛型 `Slice__T<hex>` 修饰名）；L2 按 AST `type_tok` 判定（天然覆盖 `Slice`、`Slice(T)` 与 `Str`）。
   - 诊断文案严格逐字复用 `ADR-0060` 决策 6。
3. **兼容性与影响面**：
   - `src/lib/memory.mtm` 的 `cstr_to_bytes(cs: CStr): Slice`、`cstr_to_str_unchecked(cs: CStr): Str` 与 `tests/memory/test_core_slice.mtm` 的 `make_slice3(base: pointer(i32), off: usize): Slice(i32)` 均为 `unsafe function`，不受安全函数 R1 拦截；
   - 全仓无任何既有 `struct` 字段或全局变量使用 `Slice`/`Slice(T)`/`Str`；
   - `tests/memory/` 中 `Result(Str, StringError)` / `Option(Slice(i32))` 等枚举值返回不受 B1 结构体字段/全局限制影响。
4. **被否决方案及理由**：
   - **把 `unsafe` 函数返回 `Slice`/`Str` 也纳入 R1 无条件拒绝**：会直接破坏 `core.memory` 的 `cstr_to_bytes`、`cstr_to_str_unchecked` 等合法的裸指针→视图构造原语，违背 `ADR-0060` 决策 5.3（「转安全视图须经 `unsafe`」）。
   - **在 `sema_mem.mtm` / `irgen.c` 用子串 `strstr(name, "Slice")` 匹配**：会误伤 `RawSlice` / `RawSlice(T)`，必须精确匹配基名 `"Slice"` / `"Str"` 或泛型前缀 `"Slice__T"`。
   - **本卡同步新增 `mut Slice(T)` 语法**：涉及双前端解析器语法扩展与新类型标记，不属于既有 `Slice`/`Str` 迁移，拆出以控制单卡验证面。
5. **验证方式与期望值来源**：
   - `tests/borrow_xor/` 全部新增正/负例（双前端逐字断言诊断）；
   - `python tools/format.py src/ir/irgen.c`；
   - `python tools/verify.py --bootstrap` 退出码 `0`（文档门禁 + C11 全量 + L2 13 模块固定点 + L2 全量 0 Failed）。

## 3. 验收标准

- [x] `src/lib/core.mtm` 提供 `RawSlice(T)`，`src/lib/memory.mtm` 提供 `RawSlice` 与 `RawStr`；
- [x] 双前端对 `struct` 字段及全局变量中的 `Slice` / `Slice(T)` / `Str` 精确报 `ADR-0060` 决策 6 诊断，`RawSlice` / `RawSlice(T)` / `RawStr` 放行；
- [x] 双前端对安全函数无引用/视图形参却返回 `Slice` / `Slice(T)` / `Str` 报 `cannot return reference without an input reference parameter`，`unsafe` 裸指针→视图构造函数放行；
- [x] `tests/borrow_xor/` 新增 9 条 M3c 正/负例双前端全通过（`33/33`）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（C11 `1008/1008`、L2 13 模块固定点 `1DC8D62AAB809F19BBC63F4E08FAF1F0629D83C0DAD380E4201B5AAB8840CA30`、L2 `781/781`）。
