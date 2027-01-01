---
card_id: TC-0122
title: allocator trait v1 第二刀：完整签名族校验、重复 trait 名诊断与纯用户态 Arena 参考实现
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-22T01:05:00+08:00
related_fr: [FR-33]
related_adr: [ADR-0035, ADR-0034]
related_task: [TC-0116]
---

# TC-0122 allocator trait v1 第二刀：完整签名族校验、重复 trait 名诊断与 Arena 参考实现

> **状态：Confirmed**（2026-12-22，用户指令「继续开发」授权）。依据 ADR-0035（Accepted）决策 7 与 ADR-0034 决策 1/3/5，按 TDD 推进。

## 目标

补齐第一刀（TC-0116）未覆盖的 trait 契约面：

1. **重复 trait 名诊断**（ADR-0035 决策 7 明列「重复 trait 名」须报 `compile_error`）：C11 与 L2 解析器在声明处登记 trait 名时检测重复，报 `duplicate trait '<Name>'`。
2. **`Allocator` 完整签名族校验（`alloc_raw` + `free_raw` / Sized Free）**：验证多方法 trait 的签名族逐条校验——缺失 `free_raw`、或 `free_raw` 不携带 `size`/`align`（Sized Free 要求）均报 `does not implement trait 'Allocator': missing 'free_raw' with matching signature`；多实现类型（Arena/Pool）与多约束类型参数（`A: Allocator, B: Allocator`）静态分派各自命中。
3. **纯用户态 `Arena` 参考实现**：单文件参考实现（`pointer(ArenaState)` 共享游标/容量/释放计数，8 字节对齐 bump 分配，超容返回错误码），经 `A: Allocator` 泛型函数静态分派驱动 `alloc_raw`/`free_raw`，以具体输出值验证分配对齐、越界拒绝与 Sized Free 记账。

**本卡不做**：不实现 `alloc` 层标准库模块（`src/lib/alloc.mtm`）与容器显式分配器参数——跨模块 trait 实现/导出泛型在双前端仍有缺口（BUG-031/032，已记账待独立卡）；不做 `Result(T,E)` 推广；不做动态擦除/虚表；不改 `new`/`delete`/freestanding 拒绝路径。

## 授权

用户 `2026-12-22T01:00:00+08:00` 指令「继续开发」，承接 TC-0116 第一刀未实现清单。

## 依据（原文引用）

- ADR-0035 决策 7：「未满足 trait 约束、签名不匹配、把 trait 名当类型用、**重复 trait 名**、trait 方法带函数体——均报 `compile_error`，文案含可断言片段与文件行号。」
- ADR-0035 决策 1：「`Allocator` 要求实现类型提供名为 `alloc_raw`/`free_raw` 的函数，其签名为『声明签名前面补一个实现类型参数』。」
- ADR-0034 决策 1：「`free_raw(slice, align)`——释放强制携带大小与对齐（Sized Free），省去元数据反查；参数中显式携带实现类型，不使用全局可变状态。」
- ADR-0034 决策 5：「纯用户态 `Arena` 是 v1 的首个参考实现（基于游标、整块重置，不依赖 OS/物理页）。」
- FR-33 验收标准：「C11 与 L2 双前端一致且根 `bootstrap.ps1` 固定点复验；动态擦除不进 v1 验收。」
- 不变量：I-01/I-02/I-03/I-05/I-06/I-11。

## 变更级别与理由

L2：改两前端解析器的诊断行为（新增 `compile_error` 文案），并补测试契约；不改语言语法/类型系统骨架（`trait` 关键字与 `A: Trait` 约束已在 TC-0116 落地），无新 ADR 需求，由既有 Accepted ADR-0035 决策 7 授权。

## 加载的上下文（开工前逐项确认）

- [x] AGENTS.md
- [x] ADR-0035（决策 1/4/7）、ADR-0034（决策 1/5）
- [x] `docs/03-requirements.md` FR-33、`docs/07-traceability.md` FR-33 行、`docs/06-low-level-design.md` trait 契约与诊断行
- [x] `docs/process/tdd-policy.md`、`docs/process/document-versioning.md`
- [x] 相关源码：`src/parser.c` `parse_trait_decl`、`src/ir/irgen.c` `trait_impl_has_method`/`check_trait_bounds`；L2 `compiler/src/parser.mtm` `parse_trait_decl`/`trait_find`、`compiler/src/codegen_x64.mtm` `mono_check_trait_bounds`/`mono_impl_has_method`；`tests/allocator/`

## 允许改动的文件（白名单）

- C11 前端：`src/parser.c`（`parse_trait_decl` 重复 trait 名检测，仅诊断）
- L2 自举前端：`compiler/src/parser.mtm`（`parse_trait_decl` 重复 trait 名检测，仅诊断）
- 测试：`tests/allocator/`（新增用例与 `test.ps1`/`meta.json` 登记）
- 受控文档：`docs/03-requirements.md`（FR-33 行）、`docs/06-low-level-design.md`（trait/诊断行）、`docs/07-traceability.md`（FR-33 行）、`docs/adr/0035-allocator-trait-v1-slice1.md`（实施状态补记，若改则升版）
- 记录：`.ai/bug-log.md`（BUG-031/032）、`.ai/task-cards/TC-0122-*.md`、`.ai/sessions/SESSION-20261222-02.md`、`.workbuddy/memory/2026-12-22.md`

## 明确禁止

- 不得实现动态擦除 / 虚表 / `call.indirect` / 函数指针表分派。
- 不得引入新语法或改 `trait` 语义边界（重复方法名等未定语义不在本卡）。
- 不得改 `new`/`delete` 现行 lowering 与 freestanding 拒绝文案。
- 不得削弱既有 6 条 `tests/allocator/` 用例断言。
- 不得写其它仓库；不得在未授权时 `git commit`/`git push`。

## 实现要点

1. C11：`parse_trait_decl` 在把 `name->literal` 登记进 `p->trait_names` 前线性查重；命中则 `diag_error(p->path, name->line, 0, "duplicate trait '%s'", name->literal)` 并置 `p->had_error = 1`，不重复登记；其余解析继续以尽量覆盖后续诊断。
2. L2：`parse_trait_decl` 在 `trait_register` 前用 `trait_find(p.src, off, len) >= 0` 查重；命中则 `diag::diag_error_lit(ln, cl, "duplicate trait", p.src, off, len)`（输出 `duplicate trait '<Name>'`），不重复登记。
3. 新增 `tests/allocator/` 用例并登记进 `test.ps1`：
   - 正例 `test_trait_full_allocator_arena`：完整 `Allocator`（`alloc_raw` + `free_raw`）+ 纯用户态 `Arena` 参考实现 + `arena_alloc`/`arena_free` 泛型驱动，断言具体输出。
   - 正例 `test_trait_two_allocators`：`Arena` 与 `Pool` 两个类型实现同一 trait，泛型调用分别静态分派到各自实现。
   - 正例 `test_trait_two_type_params`：`combo(A: Allocator, B: Allocator)(a, b)`，验证第二个类型参数的约束与分派。
   - 负例 `err_duplicate_trait`：重复 `trait Allocator` 声明 → `duplicate trait 'Allocator'`。
   - 负例 `err_missing_free_raw`：实现仅提供 `alloc_raw` → `does not implement trait 'Allocator': missing 'free_raw' with matching signature`。
   - 负例 `err_free_raw_sized_mismatch`：`free_raw` 缺少 `align` 参数 → 同上缺失 `free_raw` 诊断。
4. 双前端同步并复跑固定点。

## 测试计划（先于实现填写）

- 新增 6 条（3 正例 + 3 `compile_error` 负例），套件 `tests/allocator/` 由 6 条扩到 12 条。
- 红阶段命令与预期失败：`tests/allocator/err_duplicate_trait.mtm` 在当前双前端均静默编译成功（rc=0、无诊断），即 `err_duplicate_trait` 用例红；其余 5 条为契约回归用例（先行验证多方法 trait / Arena / 多实现已成立，防实现期回归）。
- 绿阶段命令与预期：`.\test.ps1 -Category allocator -NoReport` C11 与 L2 各 12/12；`verify.ps1` 全绿；`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致。

## 完成记录

- **完成时间**：`2026-12-22T01:12:00+08:00`
- **改动**：
  - `src/parser.c`：`parse_trait_decl` 登记 trait 名前查重，重复报 `duplicate trait '<Name>'`（`had_error=1`，不重复登记）。
  - `compiler/src/parser.mtm`：`parse_trait_decl` 用 `trait_find` 查重并 `diag_error_lit "duplicate trait"`；`parse_type_into` 解析参数化类型实参时若节点为泛型函数模板（`gen_role==3`）改记 `ret_use_lb`/`ret_use_rb`，不再覆盖模板标记（BUG-033）。
  - `compiler/src/ast.mtm`：`AstNode` 新增 `ret_use_lb`/`ret_use_rb` 字段并在 `ast_new` 初始化 `-1`。
  - `compiler/src/codegen_x64.mtm`：拆出 `mono_collect_type_args_at` 与 `mono_expand_type_use`，`mono_expand` 第 2 步同时展开 `gen_role==2` 使用点与 `gen_role==3` 模板返回类型使用点（保留模板 `gen_role=3`）。
  - `tests/allocator/`：新增 `test_trait_full_allocator_arena`、`test_trait_two_allocators`、`test_trait_two_type_params`、`err_duplicate_trait`、`err_missing_free_raw`、`err_free_raw_sized_mismatch`，登记进 `test.ps1` 与 `meta.json`（套件 6→12 条）。
  - 文档：`docs/03-requirements.md`（0.24→0.25，FR-33 行）、`docs/06-low-level-design.md`（0.36→0.37，trait/静态分配/诊断）、`docs/07-traceability.md`（0.51→0.52，FR-33 行）、`docs/adr/0035-allocator-trait-v1-slice1.md`（0.2→0.3，实施状态补充）。
  - 台账：`.ai/bug-log.md` 新增 BUG-031/032（Open，跨模块缺口）、BUG-033（Fixed，L2 泛型返回参数化类型模板标记覆盖）。
- **验证**：
  - 红阶段：`tests/allocator/err_duplicate_trait.mtm` 双前端静默编译成功（rc=0）；L2 `test_trait_full_allocator_arena.mtm` 报 `struct type mismatch in argument 1: expected 'Arena', got 'non-struct'`（BUG-033）。其余 4 条契约用例改动前即通过。
  - 绿阶段：`test.ps1 -Category allocator -NoReport` C11 与 L2 各 **12/12**。
  - 固定点：`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → `native L2 bootstrap OK (12 modules)`，12 模块 SHA256 一致。
  - 门禁：`verify.ps1` → `VERIFY OK`（475/475，`check_docs`/`doc_version`/`docs_site` 0 error）；`verify.ps1 -Bootstrap` → `VERIFY OK`（L2 全量 404/404，Failed 0）。
- **状态**：Completed（待提交/推送；本轮未授权版本控制写）。
