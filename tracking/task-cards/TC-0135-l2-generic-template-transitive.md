---
card_id: TC-0135
title: BUG-043 第一刀：L2 跨模块泛型模板传递可见性（预置/传递导入）
level: L2
status: Done
owner: funnyddq
created: 2026-12-24
related_fr: [FR-29, FR-31]
related_adr: [ADR-0028, ADR-0030, ADR-0016]
related_task: [TC-0099, TC-0101, TC-0124, TC-0132, TC-0133, TC-0134]
---

# TC-0135 BUG-043 第一刀：L2 跨模块泛型 enum/模板实例化缺口

## 目标

修复 L2 自举前端（`compiler/src/*.mtm`）在跨模块使用泛型模板时的实例化缺口：当泛型 enum/struct/函数模板来自**预置库**（`core.memory`/`alloc.buffer` → `core::Result`）或**传递导入**（`import "alloc"` → `alloc` 内部 `import "core"`）时，`mono_expand` 只合并直接导入单元，模板不可见，导致 `Result(usize, StringError)` 等参数化类型未单态化，出现 `error: match requires an enum variable`。目标：让 L2 的模板可见性与 C11 前端（全局枚举/模板注册表）在预置与传递导入路径上一致，消除以下 3 条 L2 全量漂移：

- `memory/test_strbuf`（根行 12）
- `memory/test_views`（根行 35）
- `allocator/test_alloc_layer_vec`（克隆的 `alloc::vec_push` 体行 72）

## 依据（原文引用）

- BUG-043（`.ai/bug-log.md:725-737`）：三条失败均为「`error: match requires an enum variable`（跨模块 `core::Result` 实例化缺口，BUG-041 同类）」，修法第一刀为「在 L2 `codegen_x64.mtm` 补齐跨模块泛型 enum 模板预注册与实例变体解析（重验 BUG-041 全部用例）」。
- 01-charter I-05（`docs/01-charter.md`）：C11 与 L2 双前端语义一致。
- AGENTS.md §0 红线 1/2/9/10：不伪造结果、不削弱测试、未授权不提交、不留悬空引用。

## 变更级别与理由

L2：修改 L2 自举前端 `compiler/src/codegen_x64.mtm` 与 `compiler/src/main.mtm` 的跨单元泛型模板发现与预置导入边注册，涉及双前端一致性（I-05）与自举固定点复验；不改语言语义、不变量、公开 CLI 与 IR 契约。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/01-charter.md（I-05 / I-06 / I-07 / I-08）
- [x] docs/03-requirements.md（FR-29 / FR-31）
- [x] .ai/bug-log.md（BUG-041 / BUG-043）
- [x] compiler/src/codegen_x64.mtm（`mono_expand` / `mono_imp_*` / `emit_unit_mod`）
- [x] compiler/src/main.mtm（`resolve_all_imports` / `maybe_add_prelude` / `collect_structs_from_file_mod`）
- [x] tests/memory/test.ps1、tests/allocator/test.ps1

## 允许改动的文件（白名单）

- compiler/src/codegen_x64.mtm
- compiler/src/diag.mtm
- compiler/src/main.mtm
- tests/memory/test.ps1、tests/memory/test_result_prelude.mtm
- .ai/bug-log.md（BUG-043 关闭）
- .ai/task-cards/TC-0135-l2-generic-template-transitive.md

## 基线（现状盘点）

- L2 `mono_expand` 的模板来源仅限本单元 pool 与 `mono_imp_merge_deps` 合并的**直接导入**单元（`StructReg.imp_src_mod/imp_dst_mod` 与 `g_dep_*` 边）；`maybe_add_prelude` 仅把预置文件追加为独立输入单元，不登记根单元→预置单元的导入边。
- 实测（2026-12-24T15:09+08:00）：`tests/memory/test_strbuf.mtm`、`tests/memory/test_views.mtm`、`tests/allocator/test_alloc_layer_vec.mtm` 在 `bootstrap/l2_stage3.exe` 下均报 `error: match requires an enum variable`；C11 全量 513/513。
- 新增红用例 `memory/test_result_prelude`（无 module/import，经预置使用 `Result(usize, StringError)` + `match`）：C11 通过（输出 3），L2 报 `test_result_prelude.mtm:6:21: error: match requires an enum variable`（红）。

## 设计要点

1. **传递闭包**：`mono_expand` 合并依赖时沿导入边做传递闭包（单元键 `sr.imp_src_mod/imp_dst_mod` 与清单模块键 `g_dep_*` 两条路径），而不再只看直接导入；`mono_imp_dep_has_generics` 同步改为闭包判定，避免 `has == 0` 的根单元在只有传递模板时提前返回。
2. **收敛合并范围**：直接导入保持既有 `mono_imp_merge_one`（任意泛型节点即合并）；传递可达单元仅当其 pool 含泛型**模板声明**（`gen_role` 1/3/4/6）时才合并，避免把纯使用点单元（如 `alloc.buffer` 的 `Result` 使用）整棵 AST 重复带入每个单元，控制 compile 开销与实例重复面。
3. **预置导入边**：`main.mtm` 在 `resolve_all_imports` 中 `maybe_add_prelude` 成功追加预置输入后，用新增的 `sr_register_import_edge(root=0, prelude_idx)` 登记隐式导入边（无别名绑定），使 `root → alloc.buffer → core` 闭包可达 `core::Result` 模板，与 C11 预置全局枚举语义对齐。
4. **限定类型实参与指针算术标签**：模板可见后暴露两处下游缺口——`mono_parse_type_desc` 不识别 `mod::Type` 形式类型实参（`core::AllocError` 被拆成多个伪实参 → `type argument count mismatch`），以及 `expr_type_tag` 的二元算术把 `pointer + integer` 归类成整数标签（payload 校验报 `payload type mismatch`）；分别按「限定名整体视为一个类型实参（取末段 token）」与「指针算术保留 `TY_PTR`」对齐 C11。
5. **固定点**：改动仅影响 L2 codegen 的模板发现、类型实参解析与表达式类型标签，确定性不变；`bootstrap.ps1 -NoClean -Mode all` 复验 L1 `stage1.asm == stage2.asm` 与 L2 12 模块 `l2_stage2.asm == l2_stage3.asm`。

## 验收（可判定）

- [x] 红阶段：`.\test.ps1 -Category memory -Compiler bootstrap\l2_stage3.exe -NoReport` 中 `memory/test_result_prelude` 失败；C11 侧通过（7/7）。
- [x] 绿阶段：新增 `memory/test_result_prelude` 在 C11 与 L2 均通过；L2 下 `memory/test_strbuf`、`memory/test_views`、`allocator/test_alloc_layer_vec` 三条由失败转通过。
- [x] C11 全量 `.\verify.ps1`：**514/514**（原 513 + 新增 1），`VERIFY OK`。
- [x] L2 全量 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport`：**466/466（0 失败）**（并一并修复 `memory/test_vec` AST 转储递归挂起、`basics/scope_token_lex`、`freestanding/core_memory_no_heap_refs`、`diag_error_lit` 悬空指针与 `mono_node_can_see_tmpl` 兄弟单元遮蔽）。
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode all`：L1 `stage1.asm == stage2.asm`、L2 12 模块固定点一致。
- [x] `python tools/check_docs.py`、`python tools/doc_version.py --check`、`python tools/gen_docs_site.py --check` 全 0 error。

## 测试计划

- 红阶段：新增 `tests/memory/test_result_prelude.mtm` 与 `tests/memory/test.ps1` 用例，先确认 C11 PASS / L2 FAIL。
- 绿阶段：修改 `compiler/src/codegen_x64.mtm`、`compiler/src/main.mtm`，重建 L2 后复验三条目标用例与全套。

## 偏离项 / 风险

- 本卡只修 BUG-043 第一刀（跨模块泛型模板可见性）；`memory/test_alloc` L2 运行 SIGSEGV、`basics/scope_token_lex` 四合一转储通道、L2 freestanding 单单元 EXTERN 合并仍留待后续刀。
- 预置隐式导入边仅用于泛型模板闭包发现，不改变名称解析/可见性规则。

## 实际改动 / 收口

- `compiler/src/codegen_x64.mtm`：
  - 新增 `sr_register_import_edge`、`mono_pool_has_templates`、`mono_idx_has`、`mono_imp_closure_units`、`mono_imp_closure_mods`；
  - `mono_parse_type_desc` 支持 `mod::Type` 限定类型实参；`expr_type_tag` 指针算术保留 `TY_PTR`；
  - 新增合并单元节点区间表 `g_mr_*`、`mono_mr_find`、`mono_node_can_see_tmpl`，防止无关单元同名 `type Result = struct` 遮蔽 `buffer.mtm` 的 `core::Result`；
  - `struct_reg_collect_mod` 登记 `AST_EXTERN_DECL`（`sym_kind=3`），跨模块同名判定过滤 `sym_kind=3`，freestanding（`is_lib == 2`）分支去重发射 `EXTERN <name>:PROC`。
- `compiler/src/main.mtm`：
  - `resolve_all_imports` 为预置单元登记隐式导入边，并在 `--tokens` 下根单元解析失败时提前输出 token 序列；
  - 修复 `dump_ast_rec` 非节点字段误递归与重复 `dump_ast_tree`；
  - freestanding 路径接入 `resolve_all_imports(..., skip_prelude=1)` 与 `struct_reg_collect_mod`。
- `compiler/src/diag.mtm`：`diag_error_lit` 拷贝字面量至静态缓冲 `g_lit_buf: char[256]`，修复 `cg.src` 释放后的悬空指针。
- `tests/memory/test.ps1`、`tests/memory/test_result_prelude.mtm`：新增预置路径 `Result(usize, StringError)` 用例。
- `.ai/bug-log.md`：`BUG-043` 置为 `Fixed`，当前 `Open` 清零。
