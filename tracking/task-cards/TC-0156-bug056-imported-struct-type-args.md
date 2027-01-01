---
card_id: TC-0156
title: 修复 BUG-056：C11 跨模块预注册导入结构体（泛型类型实参）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-34, FR-31]
related_adr: [ADR-0028, ADR-0048]
related_bug: [BUG-056]
---

# TC-0156 修复 BUG-056：C11 跨模块预注册导入结构体（泛型类型实参）

## 目标

修复 BUG-056：C11 前端在根文件解析阶段对 `Result(ImportedStruct, E)` 等泛型类型实参报
`unknown type 'ImportedStruct'`（导入的非预置模块结构体尚未进入全局 `struct_registry`），
并保证泛型实例化时结构体布局正确。同时修复预注册扫描在注释/标识符含 `import` 子串时
提前终止的问题。

## 依据

- `.ai/bug-log.md` BUG-056：C11 `parse_type_arg_list` 解析期 `struct_registry_lookup` 失败；
  建议「补消费模块 `import` 后使用 `Result(ImportedStruct, StringError)` 双前端正例与未知类型负例」。
- BUG-039 既有设计：跨模块入口预注册导入枚举（`src/main.c` `pre_register_imported_enums`）；
  BUG-056 是同一机制对结构体的缺口（枚举已预注册、结构体未预注册）。
- ADR-0028（单态化泛型 `__T<hash>`）与 ADR-0048（聚合负载）为既有契约，不新增架构决策。

## 变更级别

**L2**（修复跨模块解析行为，不改语法/IR/不变量；无新 ADR；需双前端一致与固定点复验）。

## 白名单

- `src/main.c`
- `tests/generics/test_imported_struct_type_arg.mtm`、`tests/generics/imported_types_mod.mtm`、`tests/generics/err_unknown_result_arg.mtm`、`tests/generics/test.ps1`
- `docs/design/memory.md`、`docs/implementation/memory-implementation.md`、`docs/plan/type-system-and-utf8-plan.md`、`docs/plan/status.md`
- `.ai/task-cards/TC-0156-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`、`.ai/sessions/**`

## 实现要点

1. `src/main.c`：`pre_register_imported_enums` → `pre_register_imported_types`：
   - 先递归扫描 import 并预注册依赖模块（依赖优先），再解析当前文件；
   - 除 `AST_ENUM_DECL` 外，把 `AST_STRUCT_DECL` 也 `struct_registry_register` 进全局表，
     使根文件解析期类型实参校验与泛型实例布局（`enum_payload_layout`/`struct_registry_register`）能看到导入结构体；
   - 扫描 import 时校验 `import` 左/右词边界并跳过空白后匹配 `"`，不再因注释/文件名含 `import`
     子串而提前 `break`。
2. 测试：
   - 正例 `tests/generics/test_imported_struct_type_arg.mtm`（夹具模块 `tests/generics/imported_types_mod.mtm`
     导出 `ImportedBox`）：`static_assert(size_of(Result(ImportedBox, StringError)) == 24)`、
     `size_of(Holder(ImportedBox)) == 24`、Ok/Err 构造与 match 字段读、泛型别名 `Holder(T)` 实例化、
     `?` 传播（`Result(ImportedBox, StringError)` → `Result(i64, StringError)`）；
   - 负例 `tests/generics/err_unknown_result_arg.mtm`：未知结构体作 `Result` 实参仍报 `unknown type`；
   - 双前端（C11 / L2）运行 `generics` 全绿。
3. 文档与台账：BUG-056 状态 `Fixed`（记录修法/证据/关联卡），同步清理 memory/implementation/plan/status 中的 BUG-056 表述。

## 验收

- [x] 红阶段：C11 `generics` 48/49（新正例失败，原因 `unknown type '<ImportedStruct>'`）
- [x] 绿阶段：C11 `generics` 49/49、L2 `generics` 49/49
- [x] `.\verify.ps1` 全绿（文档门禁 0 error）
- [x] `.\bootstrap.ps1 -NoClean -Mode all` 固定点一致（未改编译器源码，预期不变）
- [x] 受控文档升版、`docs/site/` 重建、BUG-056 置 `Fixed`、会话交接

## 实际改动 / 验证记录（完成后填写）

**实际改动**

- `src/main.c`：`pre_register_imported_enums` → `pre_register_imported_types`：
  - 先递归扫描 `import` 并预注册依赖模块（依赖优先），再解析当前文件；
  - 解析成功时除 `AST_ENUM_DECL` 外，把 `AST_STRUCT_DECL` 也 `struct_registry_register(stmt, source_path)`；
  - 修正 import 扫描：校验 `import` 左右词边界（`isalnum`/`_`），要求其后跳过空格/Tab 即为 `"`，
    不再因注释/文件名含 `import` 子串而 `break`；引入 `<ctype.h>`。
- 测试：
  - `tests/generics/imported_types_mod.mtm`（夹具，非预置模块导出 `ImportedBox { value: i64; tag: i32 }`）；
  - `tests/generics/test_imported_struct_type_arg.mtm`（`import "core"; import "imported_types_mod";`）：
    `static_assert(size_of(Result(ImportedBox, StringError)) == 24)`、
    `static_assert(size_of(Holder(ImportedBox)) == 24)`、`Result::Ok`/`Result::Err` 构造与
    `match` 字段读、`Holder(T)` 泛型别名实例化、`?` 传播（`Result(ImportedBox, StringError)` →
    `Result(i64, StringError)`）；期望输出 `7/345/4/9/345/345/1`；
  - `tests/generics/err_unknown_result_arg.mtm`：`Result(Missing, StringError)` → 仍报 `unknown type`；
  - `tests/generics/test.ps1` 新增两条断言（正例 `run`、负例 `compile_error`）。
- 文档：`docs/design/memory.md` 0.6→0.7、`docs/implementation/memory-implementation.md` 0.6→0.7、
  `docs/plan/type-system-and-utf8-plan.md` 0.5→0.6、`docs/plan/status.md` 0.144→0.145；
  `docs/site/` 重建（92 页）。
- 台账/流程：`.ai/bug-log.md` BUG-056 → `Fixed`（Open 汇总移除），`.ai/task-cards/README.md`、
  本卡、`.ai/sessions/SESSION-20261225-22.md`。

**验证记录（实跑）**

- 基线：`generics` C11/L2 既有 47/47。
- 红阶段：`.\test.ps1 -Category generics -NoReport` → **48/49**（新正例 FAIL，`unknown type 'VecCore'`；
  改用夹具模块后红阶段为 `unknown type 'ImportedBox'`）。
- 绿阶段：C11 `generics` **49/49**；L2 `generics`（`bootstrap\l2_stage3.exe`）**49/49**。
- 全量：`.\verify.ps1` → **660/660**、`VERIFY OK`、退出码 0；`check_docs` 0 error、`doc_version`
  0 error（89 份）、`docs_site` 0 error。
- 自举：`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0；L1 `stage1.asm == stage2.asm`
  （SHA256 `14553AE1…8DD047` 与基线一致）；L2 12 模块 `l2_stage2.asm == l2_stage3.asm`。
- 原始探针 `Result(Arena, core::StringError)`（`import "alloc"; import "core";`）C11 `-S`
  由失败转为 `exit=0`。

**偏离 / 遗留**

1. 新测试夹具改用同目录模块 `imported_types_mod.mtm` 而非 `alloc.VecCore`：L2 对
   `import "alloc"` 的 `-o` 路径存在既有失败（`alloc.mtm:36 Result::Err payload type mismatch`，
   与基线 `allocator` L2 `test_alloc_layer_vec` 失败同源），非本缺陷范围；L2 本身对合法导入结构体
   类型实参路径改动前即可编译。
2. L2 对未知类型实参的诊断措辞为 `unknown type in type arguments ' 'Missing'`（带多余引号/空格），
   与 C11 `unknown type 'Missing'` 不同；本卡负例断言共用前缀 `unknown type`，措辞统一留待后续。
3. `CString` 仍留在预置 `buffer.mtm`；是否迁回 `alloc.mtm` 的显式 `Allocator` 版本另议。
4. 未 `git commit`（未获提交许可），改动留在工作区。
