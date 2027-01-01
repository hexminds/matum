---
card_id: TC-0160
title: T0②：core 层 Option(T) 与泛型 Slice(T) 共存落地及 L2 嵌套泛型类型实参
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-31, FR-34]
related_adr: [ADR-0028, ADR-0030, ADR-0032, ADR-0037, ADR-0048]
related_bug: [BUG-058, BUG-059, BUG-060]
---

# TC-0160 T0②：core 层 Option(T) 与泛型 Slice(T) 共存落地及 L2 嵌套泛型类型实参

## 目标

在 `core` 层（`src/lib/core.mtm`）落地零堆 `export enum Option(T) { Some(T), None }` 与参数化类型别名
`type Slice(T) = struct { data: pointer(T); length: usize; };`（计划 T0②），与 `core.memory` 既有非泛型
`struct Slice { data: pointer(byte); length: usize; }` 共存，并支持 T0 验收形态
`Option(Slice(i32))` 与 `Result(Slice(u8), AllocError)`（含 `?` 传播）双前端一致工作。

用户已拍板边界（2026-12-25）：
1. **Slice 共存**：不改名、不迁移旧非泛型 `Slice`（`cstr_to_bytes` 等签名保持 `Slice` 不变）。
   无括号 `Slice` 解析为 `core.memory` 非泛型 struct；带圆括号 `Slice(T)` 解析为泛型实例；两者是不同名义类型。
2. **本卡内补齐 L2 嵌套泛型实例作类型实参**：消除 L2 `mono_parse_type_desc` 不识别内层 `Slice(i32)`
   导致拆错实参、报 `type argument count mismatch` 的缺口。

## 依据

- `docs/plan/type-system-and-utf8-plan.md` §3 / §4.1 / §5 / §8：T0② 要求 `core` 补 `Option(T)` 与泛型 `Slice(T)`。
- ADR-0028（参数化 `type Name(T) = struct` 圆括号类型实参单态化）、ADR-0030（`core` 零堆、显式 `import`）、
  ADR-0032（解引用 `unsafe` 边界）、ADR-0037（`Option` 形态与 `None` 类型标注推断）、ADR-0048（聚合负载与 `?`）。
- 既有边界（本卡不改）：
  - 泛型函数签名内裸类型参数作类型实参（`function f[T](x: T): Option(T)`）双前端仍拒绝（ADR-0028 v1 边界）；
  - `?` 只作用于 `Result`，不作用于 `Option`；
  - `Option(i32)::Some(...)` 路径构造语法不支持，统一 `Option::Some(x)` 与类型标注；
  - L2 `match` 被匹配对象使用局部枚举变量；
  - `export type` 语法非法，裸 `type` 声明自动导出。

## 变更级别

**L2**（修改标准库公开类型契约与 C11/L2 前端泛型解析行为；不触及 I-01～I-12 不变量，沿用既有 Accepted ADR，无需新 ADR）。

## 白名单

- `src/lib/core.mtm`
- `src/parser.c`、`src/ast.c`、`src/ast.h`、`src/main.c`
- `compiler/src/codegen_x64.mtm`
- `tests/memory/test_core_option.mtm`、`tests/memory/test_core_slice.mtm`、`tests/memory/test.ps1`
- `tests/generics/err_slice_arg_count.mtm`、`tests/generics/err_slice_nominal_mismatch.mtm`、`tests/generics/test.ps1`
- `tests/freestanding/test.py`（`core_utf8_no_heap` 扩展 `Option` / 泛型 `Slice` 裸机零堆守卫）
- `docs/design/memory.md`、`docs/implementation/memory-implementation.md`、`docs/plan/type-system-and-utf8-plan.md`、`docs/07-traceability.md`、`docs/plan/status.md`（受控文档各升一轮 +0.1）
- `.ai/task-cards/TC-0160-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`（如发现未修新缺陷才新增条目）、`.ai/sessions/SESSION-20261225-26.md`

## 实现要点

1. `src/lib/core.mtm`：新增零堆 `export enum Option(T) { Some(T), None }` 与
   `type Slice(T) = struct { data: pointer(T); length: usize; };`（不 import 堆模块、不加运行期代码）。
2. `src/parser.c` `parse_type_spec_with_struct`：参数化 `type_alias_lookup(name)` 命中且当前 token 非 `(` 时，
   先回退查 `struct_registry_lookup(name)`（含 `.` 后段回退），找到非泛型 struct 则按 `TYPE_STRUCT` 返回，
   否则保留原 `type alias '%s' requires %d type argument(s)` 诊断。`Slice(i32)` 走既有 `generic_struct_instantiate`。
3. `compiler/src/codegen_x64.mtm`：
   - 把 `mono_expand_type_use` 的实例化主体抽为返回合成实例 token（失败 `-1`）的 `mono_expand_type_range`，
     原函数保留签名并负责回写 `type_tok` / `gen_role`；`mono_known_type` 识别已注册泛型 enum 实例。
   - `mono_parse_type_desc` / `mono_collect_type_args_at` 透传 `pool, prog, use_node, dep_only_min`，
     在标识符类型实参后遇到 `(` 时按括号深度配对调用 `mono_expand_type_range` 实例化内层泛型，
     将合成 token 作为实参描述符 `out.tok`（保留外层 `ptr`/`flags`/`arr` 累积）。
4. 测试（TDD 先红后绿，双前端）：
   - `memory/test_core_option`：`Option(i32)`/`Option(i64)`/`Option(Str)` 的 Some/None 构造、match 绑定、
     按值传参、`static_assert(size_of(Option(i32)) == 8)` 与 `Option(Slice(i32))` 嵌套实例；
   - `memory/test_core_slice`：同文件裸 `Slice`（`cstr_to_bytes`/`cstr_from_bytes_with_nul`）与 `Slice(i32)`/`Slice(u8)` 混用、
     `data`/`length` 字段、`pointer(T)` 读写、按值传参/返回、`Result(Slice(u8), AllocError)` 与 `?` Ok/Err 路径、`Option(Slice(u8))`；
   - `generics` 负例：`err_slice_arg_count`（`Slice(i32, u8)` → 共用子串 `type argument`）、
     `err_slice_nominal_mismatch`（`Slice(i32)` 传给 `Slice(u8)` → `struct type mismatch in argument 1`）；
   - `freestanding` `core_utf8_no_heap` 增加 `Option` / `Slice(u8)` / `Result(Slice(u8), AllocError)` 裸机用例并断言无堆符号。

## 验收

- [x] 红阶段：新增用例在改源码前 C11 / L2 跑出预期失败（记录实测数字与失败原因）。
- [x] 绿阶段：C11 与 L2 `memory`（13+2=15/15）、`generics`（49+2=51/51）、`datatypes`（40/40）、`allocator` 既有基线不回归；C11 `freestanding` 28/28。
- [x] `.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0，12 模块固定点一致。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 全量失败集合与改前基线（42 条既有失败）完全一致，无新增失败。
- [x] `.\verify.ps1` 全绿（受控文档各只升一轮 +0.1，`docs/site` 重建）。
- [x] 会话交接、任务卡索引与计划状态同步；未获授权不 `git commit`。

## 实际改动 / 验证记录

### 实际改动

1. `src/lib/core.mtm`：新增零堆 `export enum Option(T) { Some(T), None }` 与
   `type Slice(T) = struct { data: pointer(T); length: usize; };`（裸 `type` 默认导出，零 import、零堆依赖）。
2. C11 前端：
   - `src/parser.c` `parse_type_spec_with_struct`：参数化别名无圆括号时回退查 `struct_registry_lookup(name)`（含 `.` 后段），找到同名非泛型 struct（`core_memory__Slice`）则按 `TYPE_STRUCT` 解析；`Slice(T)` 圆括号走既有 `generic_struct_instantiate`。
   - BUG-058 修复（`src/ast.c`、`src/ast.h`）：`TypeAliasDef.template_struct` 改为用 identity `TypeArg`（`type_make_param(k)`）经 `ast_clone_subst` 深拷贝，`type_alias_def_free` 配套 `ast_free`，消除预注册临时 AST 释放导致的模板悬空。
   - BUG-059 修复（`src/ast.c`、`src/ast.h`、`src/main.c`）：`EnumDef` 增 `pre_registered` 标记，`pre_register_imported_types` 走 `enum_registry_register_pre`；`enum_registry_resolve_name` 对 `pre_registered == 0` 的精确同名真实定义优先于 `best` 后缀规范名，使根文件本地 `enum Option` 不被 `core__Option` 遮蔽（既有本地 `Option` 测试恢复通过）。
3. L2 前端（`compiler/src/codegen_x64.mtm`）：
   - 抽出共享 `mono_expand_type_range` 返回合成实例 token（原 `mono_expand_type_use` 包装回写 `type_tok`/`gen_role`），`mono_known_type` 补 `tok < 0` 守卫与 `find_enum_idx` 识别泛型 enum 实例。
   - `mono_parse_type_desc` / `mono_collect_type_args_at` 透传 `pool/prog/use_node/dep_only_min`，识别内层 `Ident(...)` 泛型实例并按括号深度配对递归实例化（支持 `Option(Slice(i32))`）。
   - BUG-060 修复：`mono_inst_struct` 替换 `gen_role=5` 字段 `type_tok` 时同步更新 `elem_tok`（修复 `Slice(i32).data` 按 8 字节缩放/解引用）。
4. 测试：新增 `memory/test_core_option`、`memory/test_core_slice` 正例与 `generics/err_slice_arg_count`、`generics/err_slice_nominal_mismatch` 负例；扩展 `tests/freestanding/test.py` `core_utf8_no_heap` 加入 `Option`/`Slice(T)`/`Result(Slice(u8), AllocError)` 裸机零堆断言。
5. 文档与治理：TC-0160 卡、索引、`bug-log`（BUG-058/059/060 Fixed）、`design/memory.md`（0.7→0.8）、`implementation/memory-implementation.md`（0.7→0.8）、`plan/type-system-and-utf8-plan.md`（0.6→0.7，T0② Done）、`07-traceability.md`（0.78→0.79）、`plan/status.md`（0.148→0.149）各升一轮 +0.1 并重建 `docs/site`（92 页）。

### 实测验证记录（全部真实命令输出）

- **红阶段（改源码前）**：C11 `memory` **13/15**、`generics` **49/51**；L2 `memory` **13/15**、`generics` **49/51**——4 条新用例全部按预期失败，既有用例全绿。
- **绿阶段定向套件**：
  - C11：`memory` **15/15**、`generics` **51/51**、`datatypes` **40/40**、`allocator` **17/17**、`freestanding` **28/28**（全 0 failed）。
  - L2：`memory` **15/15**、`generics` **51/51**、`datatypes` **40/40**、`compiler_pkg` **20/20**；`allocator` **16/17**（唯一失败 `allocator/test_alloc_layer_vec` 属基线既有 1 条）。
- **自举固定点**：`.\bootstrap.ps1 -NoClean -Mode l2` 退出码 **0**，`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`（12 模块固定点一致）。
- **L2 全量比对**：干净无并发环境下 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 实测 **488/530**（Failed **42**，`exit=1` 为既有 L2 驱动层失败）。用 Python 同时解析 `  <name> ... FAIL` 与 `[FAIL] <name>` 两种格式提取失败名集合，与改前基线 42 条失败集合比对：**新增失败 0、消失失败 0**，分布完全相同（`outpath` 15、`freestanding` 8、`libpath` 7、`registry` 7、`lockfile` 2、`manifest` 2、`allocator` 1）。注：首次基线跑时因并发编辑 `codegen_x64.mtm` 与中途挂起进程 PID 1740 锁住 `compiler_pkg_test.exe` 曾造成额外干扰，已按精确 PID 终止 1740 并在无并发条件下重跑确认（`compiler_pkg` 已 20/20 通过且无新挂起进程）。
- **统一门禁 `.\verify.ps1`**：`check_docs: 0 error / 0 warning`、`doc_version: 0 error（比对 89 份）`、`docs_site: 0 error`、C11 构建通过、C11 全量测试 **`Total: 669 | Passed: 669 | Failed: 0`**（`SUCCESS: All 669 tests passed.`），最终输出 **`VERIFY OK`**，退出码 **0**。
