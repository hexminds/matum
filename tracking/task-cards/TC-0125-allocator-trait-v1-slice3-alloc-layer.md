---
card_id: TC-0125
title: allocator trait v1 第三刀：alloc 层标准库模块与显式分配器容器（VecCore）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-22T02:30:00+08:00
related_fr: [FR-33]
related_adr: [ADR-0030, ADR-0034, ADR-0035]
related_task: [TC-0116, TC-0122]
---

# TC-0125 allocator trait v1 第三刀：alloc 层标准库模块与显式分配器容器（VecCore）

> **状态：Confirmed**（2026-12-22，用户指令「继续开发」授权）。依据 ADR-0030 三层标准库契约与 ADR-0034/ADR-0035 显式分配器契约，按 TDD 推进。

## 目标

1. **`alloc` 层标准库模块**（ADR-0030 三层 stdlib）：新增 `src/lib/alloc.mtm`（`module alloc;`），导出 `Result(T,E)` 参数化别名、`Allocator` trait、纯用户态 `Arena`/`ArenaState` 参考实现与显式分配器容器 `VecCore`（`vec_init`/`vec_push`/`vec_deinit`）。
2. **显式分配器参数**（ADR-0034 决策 1）：容器操作显式携带分配器参数（`vec_push[T, A: Allocator](v, a, x)`），分配/释放一律走 `A: Allocator` 约束，无全局可变状态。
3. **未传分配器报 `compile_error`**：调用需分配的 `alloc` 层泛型 API 而未显式传入分配器实参，报 `cannot infer type arguments for generic function`。
4. **容器命名规避 prelude 冲突**：容器名 `VecCore` 规避 prelude（`src/lib/buffer.mtm`）无模块声明 `class Vec` 在全局结构体注册表（按纯名字符串匹配、无命名空间隔离）中的同名字段覆盖。

**本卡不做**：不实现 `Result(T,E)` 推广（跨模块）；不做跨模块 trait 实现/导出泛型（BUG-031/032 记账）；不做 `Box(T,A)` 自动 Drop；不改 `new`/`delete`。

## 授权

用户「继续开发」指令，承接 TC-0122 第二刀未实现清单（`alloc` 层标准库模块 + 容器显式分配器参数 + 未传分配器 `compile_error`）。

## 依据（原文引用）

- ADR-0030：标准库分 core/alloc/std 三层，一律显式 `import`，无隐式注入。
- ADR-0034 决策 1：`free_raw` 释放强制携带大小与对齐（Sized Free），参数中显式携带实现类型，不使用全局可变状态。
- ADR-0034 决策 5：纯用户态 `Arena` 是 v1 的首个参考实现。
- FR-33 验收标准：C11 与 L2 双前端一致且固定点复验。
- 不变量：I-01/I-02/I-03/I-05/I-06/I-11。

## 变更级别与理由

L2：新增标准库模块 `src/lib/alloc.mtm` + 双前端测试用例；复用 TC-0116/TC-0122 已落地的 `trait`/`A: Trait`/`Result(T,E)` 别名/静态单态化机制，不引入新语法。

## 加载的上下文（开工前逐项确认）

- [x] AGENTS.md
- [x] ADR-0030、ADR-0034、ADR-0035
- [x] `docs/03-requirements.md` FR-33、`docs/06-low-level-design.md`、`docs/07-traceability.md`
- [x] `src/lib/buffer.mtm`（prelude `class Vec`）、`src/lib/alloc.mtm`
- [x] `tests/allocator/`、`tests/scripts/test_runner.ps1`

## 允许改动的文件（白名单）

- 标准库：`src/lib/alloc.mtm`（新增）
- 测试：`tests/allocator/`（新增用例与 `test.ps1`/`meta.json` 登记）
- 编译器修复：`compiler/src/codegen_x64.mtm`（BUG-037 裸库名导入结构体注册表模块归属；BUG-038 跨模块 MASM 关键字前缀）
- 受控文档：`docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/adr/0035-allocator-trait-v1-slice1.md`
- 记录：`.ai/bug-log.md`（BUG-037/038）、`.ai/task-cards/TC-0125-*.md`、`.ai/sessions/SESSION-20261222-05.md`

## 明确禁止

- 不得实现动态擦除/虚表/`call.indirect`。
- 不得改 `new`/`delete` lowering 与 freestanding 拒绝文案。
- 不得削弱既有 12 条 `tests/allocator/` 断言。
- 不得引入命名空间隔离机制（结构体注册表仍按纯名字匹配，本卡以 `VecCore` 命名规避）。

## 实现要点

1. `src/lib/alloc.mtm`：`module alloc;` 导出 `Result(T,E)`、`Allocator`、`ArenaState`/`Arena`、`VecCore` + `vec_init`/`vec_push`/`vec_deinit`；`vec_push[T, A: Allocator]` 增长策略 `new_cap=16 → ×2`，Sized Free 记账 `freed_bytes += size + align`。
2. 新增正例 `test_alloc_layer_vec`：`import "alloc"` + `VecCore` 完整生命周期（init/push×3/deinit），断言 7/9/16/12/16/1/20。
3. 新增负例 `err_missing_allocator_arg`：`vec_push(address(v), 7)` 缺分配器实参 → `cannot infer type arguments for generic function`。
4. 修复 BUG-037：裸库名导入（`import "alloc"`，`mod_idx=-1`）下结构体注册表模块归属标记写入 `-1`。
5. 修复 BUG-038：跨模块引用端与定义端一致地给 MASM 关键字函数名追加 `mtm_fn_` 前缀。

## 测试计划

- 套件 `tests/allocator/` 由 12 条扩到 14 条（新增 1 正例 + 1 负例）。
- 红阶段：`err_missing_allocator_arg` 应报 `cannot infer type arguments for generic function`（既有机制）；`test_alloc_layer_vec` 在裸库名导入 + 结构体注册表归属缺陷下红。
- 绿阶段：`test.ps1 -Category allocator -NoReport` C11 与 L2 各 14/14；`verify.ps1 -Bootstrap` 全绿；固定点 12 模块 SHA256 一致。

## 完成记录

- **完成时间**：`2026-12-22T23:29:26+08:00`
- **改动**：
  - `src/lib/alloc.mtm`：新增 alloc 层标准库模块（`Result(T,E)`、`Allocator`、`Arena`/`ArenaState`、`VecCore` + `vec_init`/`vec_push`/`vec_deinit`）。
  - `compiler/src/codegen_x64.mtm`：修复 BUG-037（裸库名导入结构体注册表模块归属标记 `mod_idx=-1`）；修复 BUG-038（跨模块引用端 MASM 关键字前缀 `mtm_fn_`）。
  - `tests/allocator/`：新增 `test_alloc_layer_vec`、`err_missing_allocator_arg`，登记 `test.ps1`/`meta.json`（套件 12→14 条）。
  - 文档：`docs/03-requirements.md`（0.27→0.28）、`docs/06-low-level-design.md`（0.39→0.40）、`docs/07-traceability.md`（0.54→0.55，FR-33 用例 12→14）、`docs/adr/0035-allocator-trait-v1-slice1.md`（0.4→0.5）。
  - 台账：`.ai/bug-log.md` 新增 BUG-037/038（Fixed）。
- **验证**：
  - `tests/allocator/` C11 与 L2 各 14/14。
  - `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → 12 模块固定点 SHA256 一致。
  - `verify.ps1 -Bootstrap` → VERIFY OK（全量 411/411，Failed 0）。
- **状态**：Completed（待提交/推送；本轮未授权版本控制写）。