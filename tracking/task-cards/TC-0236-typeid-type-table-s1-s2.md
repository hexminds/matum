---
task_id: TC-0236
title: NP-09 / ADR-0057 S1+S2：interned TypeId 与 TypeTable 类型池内核并替换 VarType 位掩码
level: L3
status: Done
created: 2026-12-29T21:55:00+08:00
owner: funnyddq
related: NP-09, ADR-0057
---

# TC-0236 — NP-09 / ADR-0057 S1+S2：TypeId 与 TypeTable 类型池并替换 VarType 位掩码

## 1. 背景与目标

`ADR-0057` 已于 2026-12-29 获用户批准转为 `Accepted`。本卡实施 **S1（类型池内核 `src/types.{h,c}`）+ S2（替换 `src/ast.{h,c}` 全部 `TYPE_*_FLAG` 位掩码与 `src/backend/backend_8086.c` 3 处直接位检测）**，解除以下硬限制：

1. 函数指针签名 256 上限（`TYPE_FN_SIG_MASK = 0xFF`）；
2. 指针 255 层上限与异构嵌套（`pointer(function(...))` 等）截断；
3. `ref` / `mut ref` / `pointer(immut)` 低位碰撞；
4. 类型参数 8 位上限与仅单层 `pointer(T_k)` 限制。

S3（收敛旁路 `char *struct_name`）另立后续切片卡推进，本卡不扩大范围。

## 2. 变更级别与依据

L3（`ADR-0057` Accepted，2026-12-29 用户批准）。

## 3. 允许改动的文件（白名单）

- `src/types.h`、`src/types.c`（新增 interned `TypeTable` + `TypeId`）
- `CMakeLists.txt`（登记 `src/types.c`）
- `src/ast.h`、`src/ast.c`（移除 `TYPE_*_FLAG` 位掩码实现，委托 `TypeTable`；`var_type_name` 改用结构化 API）
- `src/backend/backend_8086.c`（3 处 `t & TYPE_POINTER_FLAG` 改为 `type_is_pointer(t)`）
- `tests/limits/gen_scale.py`（可选）与新增 `tests/limits/test_many_fn_sigs.mtm`、`tests/limits/test_nested_types.mtm`、`tests/limits/test.py`
- `docs/adr/0057-typeid-type-table.md`、`docs/adr/README.md`、`docs/00-index.md`
- `.ai/task-cards/TC-0236-typeid-type-table-s1-s2.md`、`.ai/sessions/SESSION-20261229-26.md`、索引文件（由 `gen_ai_index.py` 生成）

## 4. 明确禁止

- 不改变对外语言语义、ABI、诊断格式或符号修饰规则。
- 不修改 `src/ir/` 的平台无关性（不引入寄存器名或汇编方言）。
- 不修改 `compiler/src/`（L2 保持 12 模块固定点不变）。
- 不删改或放宽既有测试断言。
- 未经用户许可不执行 `git commit` / `git push`。

## 5. 五要素设计方案

1. **改动点与文件**：新增 `src/types.{h,c}` 实现 `TypeId` / `TypeKind` / `TypeDesc` / `TypeTable`（确定性 FNV-1a 开放寻址哈希表）；`src/ast.{h,c}` 中 `TYPE_*_FLAG` 改为内部委托 `TypeTable`（基础类型保留 ID `0..21`，动态复合类型从 `64` 起分配）；`src/backend/backend_8086.c` 3 处位检测改为 `type_is_pointer(t)`。
2. **技术取向**：保留基础类型 ID `0..21` 与现有 `VarType` 枚举值数值兼容，保证 `src/ir/` 与 `src/backend/` 中大量 `switch (t)` 零改动；所有构造/解构/谓词 API 均 O(1) 或哈希均摊 O(1)，无固定上限、无位掩码冲突。
3. **兼容性与影响面**：仅改变 C11 编译器内部类型编码，对外语义/ABI 零变化；L2 自举前端不参与本次重构，固定点不受影响。
4. **被否决方案与理由**：直接在 32 位位掩码上扩位（无法解决 `ref`/`mref`/`pimmut` 嵌套位碰撞与 `pointer(fn)` 表达）；同步重写 S3 删除全部 `struct_name`（风险半径过大，应拆分独立切片）。
5. **验证方式与期望值来源**：先在 `tests/limits/` 写入 >256 唯一函数指针签名与深层嵌套复合类型用例并确认旧实现红灯（失败），再实现 S1+S2 转绿；最终执行 `python3 tools/verify.py --force` 确认全绿（0 Failed）。

## 6. 验收标准

- [x] A1：`src/types.{h,c}` 编译零警告，无固定签名/深度/参数上限。
- [x] A2：`src/` 中不再残留 `TYPE_POINTER_FLAG` / `TYPE_FN_FLAG` / `TYPE_REF_FLAG` / `TYPE_MREF_FLAG` / `TYPE_PIMMUT_FLAG` / `TYPE_CONST_FLAG` / `TYPE_PARAM_FLAG` / `TYPE_PARAM_PTR_FLAG` 位掩码编码。
- [x] A3：`tests/limits/test_many_fn_sigs.mtm`（>256 种唯一函数指针签名，含实际间接调用与结果校验）红→绿通过。
- [x] A4：`tests/limits/test_nested_types.mtm`（深层 `pointer(pointer(...))` 与 `pointer(ref(...))` / `ref(mut ref(...))` / `pointer(function(...))` 类型构造与取值）通过。
- [x] A5：`python3 tools/verify.py --force` 在 `silverfox` 全绿（0 Failed），`doc_version` / `check_docs` / `gen_ai_index` / `docs_site` 全通过。

## 7. 实际改动与验证证据

- **新增文件**：`src/types.h`、`src/types.c`（interned `TypeTable` + `TypeId`，FNV-1a 开放寻址哈希表，固定预留基础类型 ID `0..21`，动态复合类型从 `64` 起分配，支持任意深度嵌套与无上限函数签名/类型参数下标）。
- **修改文件**：
  - `CMakeLists.txt`：登记 `src/types.c`。
  - `src/ast.h` / `src/ast.c`：移除全部 `TYPE_*_FLAG` / `*_MASK` / `*_SHIFT` 位掩码编码，`VarType` 转为 `typedef TypeId VarType;`，全部 `type_is_*` / `type_make_*` / `type_pointee` / `type_strip_const` / `type_fn_sig` / `type_param_index` 改为委托 `TypeTable`；`var_type_name` 改为递归写入独立缓冲环（4×256B），消除嵌套递归覆盖与位掩码解码。
  - `src/backend/backend_8086.c`：3 处 `t & TYPE_POINTER_FLAG` 替换为 `type_is_pointer(t)`。
  - `tests/limits/test_many_fn_sigs.mtm`（270 种唯一函数指针签名，含间接调用 #269）与 `tests/limits/test_nested_types.mtm`（4 层指针、`ref(pointer(immut i32))`、`mut ref(ref(i32))`），并登记至 `tests/limits/test.py`（`test_many_fn_sigs` 标 `SkipCompiler: l2_stage3`）。
  - `docs/adr/0057-typeid-type-table.md`（0.1，`Accepted`）、`docs/adr/README.md`（0.52→0.53）、`docs/00-index.md`（0.66→0.67）。
- **红 → 绿证据**：
  - 红（旧 `build/release/matumc`）：`tests/limits/test_many_fn_sigs.mtm:815: error: call to undeclared function 'fp'`（`rc=1`，269 > 255 静默退化为 `TYPE_VOID`）。
  - 绿（新 `build/release/matumc`）：`python3 tools/test.py --compiler build/release/matumc -c limits,refs,functions` → **54/54 PASS**（`limits` 9/9、`refs` 23/23、`functions` 22/22）。
- **全量验证证据（`silverfox` macOS x86_64）**：
  - `python3 tools/verify.py --force` → **`Total: 872 | Passed: 872 | Failed: 0 | Wall: 132.9s`**，`VERIFY OK`（含 `check_docs` 0 error / 0 warning、`doc_version` 0 error、`gen_ai_index` OK、`docs_site` 0 error、`compiler_pkg` 31/31）。
- **未验证面**：
  - Windows / Linux 宿主未实机编译验证（本次仅改平台无关 C11 代码，未涉及 `#ifdef _WIN32`）。
  - S3（收敛旁路 `char *struct_name`）与 L2 自举前端类型表对齐留待后续独立切片卡。
