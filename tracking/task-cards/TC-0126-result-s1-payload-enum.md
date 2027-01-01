---
card_id: TC-0126
title: Result 推广 S1：带负载枚举（enum 泛型参数、变体负载与构造表达式）
level: L3
status: Done
owner: funnyddq
created: 2026-12-23T10:30:00+08:00
related_fr: [FR-34]
related_adr: [ADR-0028, ADR-0030, ADR-0036, ADR-0037]
related_task: [TC-0099, TC-0101]
---

# TC-0126 Result 推广 S1：带负载枚举（enum 泛型参数、变体负载与构造表达式）

> **状态：Done**（2026-12-23T11:26:00+08:00，S1 纯语言能力切片双前端落地并通过 `verify.ps1 -Bootstrap`）。依据 ADR-0028 单态化泛型与 ADR-0036 切片分解，按 TDD 推进，C11 与 L2 双前端同步。

## 目标

把 `enum` 从现有无负载整数枚举升级为「支持泛型参数 + `Variant(T)` 变体负载 + 判别位布局 + 变体构造表达式」的带负载枚举（判别联合）。这是 `Result(T,E)`/`Option(T)` 的语义地基，为 S2 `match`、S3 `?`、S4 `Result` 迁移铺路。

1. **带负载 enum 声明语法**：`enum` 支持类型参数表与变体负载，语法骨架 `enum Name(T1, T2) { VariantA, VariantB(T1), VariantC(T1, T2), ... }`；无参时 `enum Name { ... }` 退化为现有 tagless 形式，行为完全不变。
2. **判别位 + 负载联合布局**：判别位用 `i32`（与现有整数判别值宽度一致），负载区为各变体负载 union（大小/对齐取所有负载类型最大值，无负载变体负载区为 0），编译期确定、零运行期开销、无堆、无 RTTI。
3. **变体构造表达式**：沿用现有 `::` 访问，扩展为 `Enum::Variant(arg, ...)`；tagless 变体 `Enum::Variant` 与现有 `Color::RED` 完全一致。
4. **单态化**：`irgen` 阶段按类型实参展开实例，实例符号沿用 ADR-0028 的 `__T<hash>`（FNV-1a 32 位 8 位小写十六进制），确定性、无 RTTI。

**本卡不做**：不实现 `Result(T,E)` 迁 `core` 层（S4）、不改 `src/lib/alloc.mtm`（`Result` 仍为 struct 别名）、不做 `match` 模式匹配（S2）、不做 `?` 运算符（S3）、不新增关键字。

## 授权

ADR-0037 已 `Accepted`（2026-12-23，L3），明确 S1 边界为「纯语言能力切片」：带负载枚举能力 + 判别位布局 + 构造表达式；`Result` 迁移与 `alloc.mtm` 改动并入 S4。本卡承接 ADR-0037 决策 1～5，逐项落地。

## 依据（原文引用）

- FR-34：「扩展 `enum` 支持带负载变体（判别联合，`enum Result(T,E) { Ok(T), Err(E) }`，判别位 + 变体 payload）；… tagless enum（FR-12）语义不变，带负载为扩展」；「S1 带负载枚举判别位布局（纯语言能力，正例 + 判别位/布局断言；`Result` 迁 `core` 并入 S4）」；「每个切片 C11 与 L2 双前端一致 + 根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致」。
- ADR-0037 决策 1～5：带负载 enum 声明语法（类型参数表圆括号 + `Variant(T)` 负载）、判别位 + 负载联合布局、变体构造表达式（实参个数/类型逐个匹配，类型实参优先从实参推断，无负载变体需接收位置类型标注）、AST/IR 表示扩展（`AST_ENUM_DECL` 与 `EnumDef` 注册表新增负载类型/负载个数/类型参数名）、不新增关键字。
- ADR-0028 决策 2/4/5：类型实参圆括号、值位置无 turbofish、单态化实例符号 `__T<hash>`（`generic_mangled_name`）。
- 不变量：I-02（单态化编译期展开、无 RTTI）、I-05（双前端同步 + 固定点）、NFR-01（确定性）。

## 变更级别与理由

L3：扩展 `enum` 语义与 AST/IR 表示（`AST_ENUM_DECL`/`EnumDef` 注册表新增字段、`irgen` 新增判别位/负载布局降级路径），并双前端同步。判断依据：改变既有语言构造（`enum`）的语义与内存布局，触及 AST/IR 表示，远超 L2（新增标准库/测试）的范畴。

## 加载的上下文（开工前逐项确认）

- [x] AGENTS.md
- [x] ADR-0028、ADR-0030、ADR-0036、ADR-0037
- [x] `docs/03-requirements.md` FR-34、`docs/07-traceability.md`
- [x] `src/ast.h`（`AST_ENUM_DECL` L251-256、`EnumDef` L419-427）、`src/ast.c`（`enum_registry_register` L806+、`ast_enum_decl_add_variant` L772+）
- [x] `src/parser.c`（`parse_enum_decl` L673+、`::` 变体访问 L994/L1480/L1708）、`src/ir/irgen.c`（enum 常量注册 L581-586、变体引用 L938/L3167、算术拒绝 L2025、cast L2954+）
- [x] `compiler/src/parser.mtm`（`parse_enum_decl` L1268+）、`compiler/src/codegen_x64.mtm`（`register_enum` L1688、`find_enum_idx`/`find_enum_val` L1537+、`resolve_sr_enum_val` L1159）
- [x] `tests/datatypes/`（`test_enum*` 7 个 + `test_scope_enum` + `test_noenum`）、`tests/generics/`、`tests/modules/ns_type_*`、`src/lib/jsonc.mtm`

## 允许改动的文件（白名单）

- 编译器 C11 前端：`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/irgen.c`
- 自举前端 L2：`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`
- 测试：`tests/datatypes/`（新增用例与 `test.ps1`/`meta.json` 登记）、`tests/generics/`（新增用例与 `test.ps1`/`meta.json` 登记）
- 受控文档：`docs/03-requirements.md`、`docs/06-low-level-design.md`（如需登记布局）、`docs/07-traceability.md`、`docs/adr/0037-result-s1-payload-enum.md`
- 记录：`.ai/task-cards/TC-0126-*.md`、`.ai/bug-log.md`（如有缺陷）、`.ai/sessions/` 本卡交接记录

## 明确禁止

- 不得改 `src/lib/alloc.mtm`（`Result` 仍为 struct 别名，待 S4）。
- 不得实现 `match`/`?`/`Option`/`Result` 内建关键字或运算符。
- 不得引入动态擦除/虚表/`call.indirect`/RTTI。
- 不得改变存量 tagless enum（FR-12）的判别值、`::` 访问、`cast` 行为与任何断言。
- 不得引入堆分配：负载存储为栈内联（按既有 struct 传值规则），负载类型必须编译期定大小。
- 不得削弱既有 14 条 `tests/allocator/` 断言、既有 `tests/generics/`/`tests/datatypes/` 断言与 `jsonc`/`ns_type_*` 用例。
- 不得改 `new`/`delete` lowering、freestanding/8086 拒绝文案（本卡不新增任何目标相关行为）。

## 实现要点

1. **`src/ast.h` / `src/ast.c`**：`AST_ENUM_DECL` 新增「enum 类型参数名列表 + 每变体负载类型列表/负载个数」；`EnumDef` 注册表同步新增；`enum_registry_register` 复制负载类型与类型参数。tagless enum 时这些字段为空，路径与现状一致。
2. **`src/parser.c`**：`parse_enum_decl` 解析 `enum Name(T1, T2) { ... }` 类型参数表与 `Variant(T1, T2)` 负载（零个/多个类型表达式，沿用既有类型位置语法：定宽整数/浮点、`pointer(T)`、数组、别名实例 `Other(U)`）；判别值沿用默认递增 + `= int` 显式指定，带负载与 tagless 变体可混用。变体构造表达式 `Enum::Variant(arg, ...)` 扩展解析。
3. **`src/ir/irgen.c`**：单态化时按类型实参展开带负载 enum 实例；计算判别位（`i32`）+ 负载联合大小/对齐；tagless 变体构造仍降为整数常量（不变），带负载变体构造发射「判别位 + 负载写入」。实例符号 `__T<hash>` 复用 `generic_mangled_name`。
4. **`compiler/src/parser.mtm` / `compiler/src/codegen_x64.mtm`**：同步扩展 L2 前端的 `parse_enum_decl` 与 `register_enum` 降级路径，行为与 C11 逐一对齐。
5. **类型实参推断**（对齐 ADR-0028 决策 4）：带负载变体优先从构造实参类型推断；无负载变体（如 `Option::None`）须由接收位置类型标注确定实例化类型，仍无法确定报 `compile_error`。

## 测试计划（先于实现填写）

- **套件与用例**：
  - `tests/generics/`：新增正例（泛型带负载 enum 声明与构造 `Option(i32)::Some(42)`、无负载变体 + 类型标注 `let x: Option(i32) = Option::None;`、多负载变体、判别位布局断言——构造不同变体返回不同判别值）；新增 `compile_error` 负例（构造实参个数不匹配、负载类型不匹配、无负载变体无法推断泛型实例、对 tagless 变体带实参构造、非法负载类型）。
  - `tests/datatypes/`：新增非泛型带负载 enum 判别位布局正例（纯判别位、混用 tagless 与带负载变体），确保 FR-12 tagless 存量用例零回归。
  - 存量回归：`tests/datatypes/test_enum{,_2,_simple,_min,_bad_arith,_to_number}.mtm`、`test_scope_enum.mtm`、`test_noenum.mtm`、`tests/modules/ns_type_*`、`src/lib/jsonc.mtm` 全绿、行为不变。
- **红阶段命令与预期失败**：`.\test.ps1 -Category generics -NoReport` 与 `.\test.ps1 -Category datatypes -NoReport`——新增正例因 parser/irgen 尚未支持带负载 enum 而报错/失败，新增负例因尚未产生目标诊断而红。

## 验收

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [x] 绿阶段：实现后 `.\test.ps1 -Category generics -NoReport` 与 `.\test.ps1 -Category datatypes -NoReport` 全绿（C11 与 L2 双前端一致，记录命令 + 通过数）
- [x] `.\verify.ps1 -Bootstrap` 通过（全量含 `generics`/`datatypes`/`allocator`/`jsonc`/`modules`）
- [x] `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点 12 模块 SHA256 一致（改动涉及代码生成）
- [x] 受控文档已 `--bump` 且本卡只升一轮（`python tools/doc_version.py --check` 0 error）
- [x] `python tools/check_docs.py` 0 error / 0 warning
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `docs/07-traceability.md` FR-34 行状态更新（S1 已落地，待 S2）
- [x] `docs/03-requirements.md` FR-34 状态更新
- [x] `docs/06-low-level-design.md`（如需登记带负载 enum 判别位/负载联合布局）
- [x] `docs/adr/0037-result-s1-payload-enum.md`（version +0.1，记录落地与偏离）
- [x] `docs/00-index.md`（FR-34 状态摘要同步）

## 实际改动 / 偏离项（2026-12-23T11:26:00+08:00）

- **C11 前端**：`src/ast.h`（`enum_payload_layout` 导出声明）、`src/ast.c`（`struct_field_type_size` 支持 TYPE_ENUM；统一负载尺寸/对齐计算；修复三变体以上扩容越界；`generic_enum_instantiate` 清空 `enum_type_params`）、`src/parser.c`（枚举变量保留 `struct_name`）、`src/ir/irgen.c`（`gen_add_local_ex`/`type_align_named` 支持 TYPE_ENUM；新增 `enum_variant_index`/`enum_payload_type_match`/`resolve_payload_enum_variant`/`emit_enum_zero`/`emit_enum_payload_writes`，`lower_var_decl`/`lower_assign` 零化后写判别位与负载）、`src/backend/x64_common.c`（`type_size_named` 返回真实 enum 布局大小）、`src/backend/x64_ir.c`（栈槽与 BSS 数组元素尺寸）。
- **L2 自举前端**：`compiler/src/parser.mtm`（`parse_enum_decl` 解析类型参数表 `gen_role=6`、变体负载 `AST_TYPE_PARAM` 子节点、void 负载诊断）、`compiler/src/codegen_x64.mtm`（`CodegenCtx` 增枚举布局字段与 `loc_enum_idx`/`glob_enum_idx`；`prim_size_span`/`node_type_align`/`enum_payload_node_size`/`register_enum` 布局；`ge_*`、`mono_inst_enum`、`g_gn_*` 实例实参反查与去重；`enum_find_variant`/`enum_ctor_callee`/`enum_from_expected`/`enum_payload_arg_ok`/`emit_enum_payload_arg`/`emit_enum_ctor_to`/`expr_enum_idx`；`AST_VAR_DECL`/`AST_ASSIGN` 零化+构造；`to_number` 只读 i32 判别位；5 条诊断）。
- **红/绿证据**：红阶段新增 8 条用例在双前端均失败；绿阶段 C11 `generics 16/16`、`datatypes 36/36`，L2 `generics 16/16`、`datatypes 36/36`；`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致（模块 5 SHA256 `6AF5AE517A8109E0AEF6DD95EC48FE70A9DDBAD0C570DB5CD3586A0B12991611`）；`verify.ps1 -Bootstrap` `VERIFY OK`（C11 490/490、L2 `-SkipRom8086` 419/419，`check_docs` 0 error / 0 warning、`doc_version` 0 error、`docs_site` 0 error）。
- **版本升级清单**（各 +0.1，无连升）：`docs/00-index.md` 0.30→0.31、`docs/03-requirements.md` 0.29→0.30、`docs/06-low-level-design.md` 0.40→0.41、`docs/07-traceability.md` 0.56→0.57、`docs/adr/0037-result-s1-payload-enum.md` 0.1→0.2。
- **偏离项**：无。未触及 `src/lib/alloc.mtm`，未实现 `match`/`?`，存量 tagless enum 全量零回归。
- **未解决问题**：无（本卡范围）。未执行 `git commit`/`git push`（未授权）。
