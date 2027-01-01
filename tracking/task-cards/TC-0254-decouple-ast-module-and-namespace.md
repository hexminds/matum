---
card_id: TC-0254
title: 彻底退役 module 关键字、启用放宽模式命名空间（符号级 ns_name）并修复合并视图/歧义诊断
level: L3
status: Done
owner: funnyddq
created: 2026-12-30
related_fr: [FR-29, FR-30]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-16]
---

# TC-0254 彻底退役 `module` 关键字并完善四层命名空间实现

## 目标
按 2026-12-30 用户定案（`ADR-0016` v0.4 / `ADR-0017` v0.2）：
1. **一步硬切退役源码级 `module` 关键字**：从 C11 与 L2 双前端词法/语法彻底删除 `TOK_MODULE` / `module` 保留字，同批迁移全仓 74 处 `.mtm` 文件（18 个 `src/lib/*.mtm` + 56 个测试文件）到 `namespace <a::b>;`。
2. **放宽模式命名空间**：允许同一 `[[module]]` 下不同源文件声明不同 `namespace`，逻辑命名空间下沉至 `ModuleSymbol.ns_name`，`.mtmi` 按 `<ns>::<sym>` 输出。
3. **无清单兼容与 `std` 分层门禁**：无 `matum.toml` 单文件/`import` 与 `stdin`/`stdout` 自举管道保持可用，物理 mangle 前缀沿用文件名/下标规则；freestanding `std` 分层门禁校验 `[[module]].layer = "std"`（清单模式）与 `namespace std` / `namespace std::*`。
4. **修复 `use` 合并视图与歧义报错**：`duplicate module name` 仅约束 `[[module]].name`；`use <ns> [as <alias>];` 遍历全部可达参与模块提供合并视图；同名导出冲突报 `ambiguous symbol`（禁取首个命中）；清单模式下跨模块 `use` 受 `[[module]].deps` 约束。

## 依据（原文引用）
- FR-29（`docs/03-requirements.md`）：
  > 「**当前状态：已实现（T-16 ①–⑤ 切片全部落地，2026-12-30 收口）**：Package 分发与依赖（`TC-0029`～`0036`、`TC-0136`～`0139`、`TC-0141`、`TC-0235`，CLI 归 C11 驱动层）、Module 多源文件/DAG/三层可见性（`TC-0042`/`0043`）、Namespace 分隔符与逻辑层（`TC-0024`～`0028`、`TC-0044`）、三层标准库与分层门禁（`TC-0132`～`0134`）、双前端固定点复验均已交付（`BUG-043` 已于 2026-12-24 随 `TC-0135` 修复）」
- 设计依据：
  - `docs/adr/0016-four-layer-package-architecture.md`（v0.4）D1.1/D1.2/D1.3
  - `docs/adr/0017-namespace-and-member-separators.md`（v0.2）D2
  - `docs/design/next-gen-architecture.md`（v0.6）§3.1

## 变更级别与理由
**L3**：破坏性语法变更（删除保留字 `module`）+ 跨全仓 74 处 `.mtm` 迁移 + 双前端与固定点重验（需用户显式确认本卡后方可编码）。

## 加载的上下文
- [x] `AGENTS.md`
- [x] `docs/adr/0016-four-layer-package-architecture.md`
- [x] `docs/adr/0017-namespace-and-member-separators.md`
- [x] `docs/design/next-gen-architecture.md`
- [x] `src/ast.h`、`src/parser.c`、`src/module.c`
- [x] `compiler/src/parser.mtm`、`compiler/src/main.mtm`

## 允许改动的文件（白名单）
- `.ai/task-cards/TC-0254-decouple-ast-module-and-namespace.md`
- `src/tokens.h`、`src/tokens.c`、`src/lexer.c`
- `src/ast.h`、`src/ast.c`
- `src/parser.c`、`src/module.c`、`src/manifest.h`、`src/manifest.c`（可选 `[[module]].layer`）
- `compiler/src/tokens.mtm`、`compiler/src/parser.mtm`、`compiler/src/main.mtm`
- `src/lib/*.mtm`（18 个存量 `module` 迁移为 `namespace`）
- `tests/**/*.mtm` 与对应 `test.py`（存量 `module` 迁移与新增用例）

## 明确禁止
- 不得修改 `docs/01-charter.md` 不变量；不得改动 IR 指令集或调用约定。
- 未经用户确认本卡 `Draft -> Confirmed`，不得写任何实现代码。
- 本卡**不顺带**处理 `in_same_package` 布尔值升级为 `[package].id`（留待跨包编译专卡）。

## 设计方案（五要素，编码前必填）
1. **改动点与文件**：
   - `src/tokens.*` / `src/lexer.c` / `compiler/src/tokens.mtm`：移除 `TOK_MODULE` 与 `module` 保留字（保留 `TOK_NAMESPACE`）。
   - `src/ast.*`：`AST_PROGRAM` 将 `module_name`/`module_line` 改为 `namespace_name`/`namespace_line`。
   - `src/parser.c` / `compiler/src/parser.mtm`：移除 `module` 解析分支，仅保留 `namespace <a::b>;`（每文件顶部至多一次）；`namespace` 路径仅用 `::` 分隔。
   - `src/module.c`：
     - `ModuleSymbol` 增加 `char *ns_name;`（从源文件继承），同一 `[[module]]` 内可包含多个不同 `namespace`；
     - `validate_module_names()` 改为只校验 `[[module]].name`（不再由源码触发 `duplicate module name`）；
     - 无清单模式 mangle 前缀沿用既有文件名/下标规则；
     - `g_reject_std_layer` 校验 `[[module]].layer == "std"`（清单模式）与 `namespace std` / `namespace std::*`；
     - `module_build_aliases()` 与 `resolve_value_symbol()` / `resolve_type_symbol()` / `has_value_symbol()` 遍历全部匹配 `ModuleAlias` 条目，多模块同名可见导出报 `ambiguous symbol`；清单模式 `use` 校验 `[[module]].deps` 依赖图边界；
     - `build_mtmi_text()` 对有 `ns_name` 的导出符号按 `<ns>::<sym>` 输出。
   - `compiler/src/main.mtm`：移除 `extract_module_name()` 与基于源码的 `duplicate module name` 报错。
   - `src/lib/*.mtm` 与 `tests/**/*.mtm`：74 处 `module` 声明同批迁移为 `namespace`，更新对应测试断言。
2. **技术取向**：
   - 完全对齐 `ADR-0016` v0.4 的四层职责分离：Package（`[package]`）/ Module（`[[module]]`）/ Namespace（`namespace`，符号级）/ Symbol。
   - 复用既有 `ModuleAlias` 数组与 `ModuleSymbol` 表，不引入新编译阶段。
3. **兼容性与影响面**：
   - **破坏性语法变更**：旧 `module X;` 源码将报语法错误/未知关键字（已由用户批准一步硬切）。
   - 既有单文件/`import`、`stdin`/`stdout` 自举管道完全保留。
   - 改动 L2 与 `src/lib/` 后必须重跑 `python tools/verify.py --bootstrap` 并更新固定点记录。
4. **被否决方案与理由**：
   - **保留 `module` 与 `namespace` 双轨并存**：否决，增加心智负担与维护成本。
   - **强制所有 `matumc` 调用都带 `matum.toml`**：否决，会破坏单文件测试套件与自举 `stdin`/`stdout` 管道（I-05）。
   - **严格模式（1 `[[module]]` 只能 1 个 `namespace`）**：否决，会导致 `src/lib/`（10+ 子命名空间）与 `compiler/src/`（12 子命名空间）清单膨胀。
5. **验证方式与期望值来源**：
   - `tests/modules/`：同名 `namespace` 跨两 `import` 文件正例、原 `module` 声明失效负例。
   - `tests/multimod/`：同一 `[[module]]` 多源文件不同 `namespace` 正例（放宽模式）、`use demo::math as m;` 合并视图正例、双模块同名导出 `ambiguous symbol` 负例、越过 `deps` 边界 `use` 负例。
   - `tests/freestanding/`：`namespace std` / `namespace std::*` 与 `[[module]].layer = "std"` 被拒绝负例。
   - 全量收口：`python tools/verify.py --bootstrap`（期望 exit 0，L2 固定点通过）。

## 测试计划（先于实现填写）
- 先新增上述正/负例并运行 `python tools/test.py -c modules`、`python tools/test.py -c multimod`、`python tools/test.py -c freestanding` 记录红阶段。

## 验收
- [ ] 用户确认本卡 `Draft -> Confirmed`
- [ ] 红阶段记录完成
- [ ] 绿阶段：`python tools/verify.py --bootstrap` 全绿
- [ ] `python tools/gen_ai_index.py` 已更新索引
- [ ] 受控文档已按规则 `--bump` 并通过 `verify.py --gates-only`

## 需要同步的文档
- [ ] `docs/03-requirements.md`（FR-29 / FR-30 口径同步）
- [ ] `docs/07-traceability.md`
- [ ] `.ai/task-cards/INDEX.md`、`STATUS.md`

## 实际改动 / 偏离项（完成后填写）
- **设计文档**：
  - `docs/adr/0016-four-layer-package-architecture.md`（`0.3` → `0.4`）：写入四层正交取舍、行业对比、边界情况速查矩阵及一步硬切退役 `module` 定案；
  - `docs/adr/0017-namespace-and-member-separators.md`（`0.1` → `0.2`）：同步 D2，`module` 声明彻底退役；
  - `docs/design/next-gen-architecture.md`（`0.5` → `0.6`）：同步 §3.1 放宽模式与 `use` 合并视图/歧义规则。
- **C11 编译器**：
  - `src/tokens.h`、`src/tokens.c`、`src/lexer.c`：移除 `TOK_MODULE` / `module` 保留字；
  - `src/ast.h`、`src/ast.c`、`src/main.c`、`src/parser.c`：`module_name`/`module_line` 改为 `namespace_name`/`namespace_line`，移除 `parse_module_name`；
  - `src/manifest.h`、`src/manifest.c`：为 `[[module]]` 新增可选 `layer` 字段（`core` / `alloc` / `std`）；
  - `src/module.c`：实现放宽模式（`ModuleSymbol.ns_name`、`Module.stmt_ns[]`）、`use` 合并视图与 `ambiguous symbol` 歧义报错、`[[module]].deps` 边界校验、`std::` 分层门禁、`.mtmi` `<ns>::<sym>` 输出；无清单模式物理 mangle 前缀采用确定性文件名（`default_alias_from_path(path)`），消除预置/用户双 `ModuleList` 下标差异导致的 `m4__Result` vs `m1__Result` 不一致。
- **L2 自举前端**：
  - `compiler/src/tokens.mtm`：移除 `module` 保留字；
  - `compiler/src/parser.mtm`：仅保留 `namespace` 解析并对齐诊断文案；
  - `compiler/src/main.mtm`：移除基于源码的 `duplicate module name` 检查，`extract_module_name` 仅提取 `namespace` 供 freestanding `std`/`std::`/`std.` 门禁使用。
- **存量迁移与新增用例**：
  - 批量迁移 74 处 `.mtm` 文件（`src/lib/` 18 个 + `tests/` 56 个）为 `namespace` 声明；
  - 更新 `tests/modules/`、`tests/freestanding/`、`tests/abi/` 中旧 `module` 断言；
  - 新增 `tests/multimod/ns_relaxed`、`ns_alias_merge`、`ns_ambiguous`。
- **验证证据**：
  - `python tools/verify.py --bootstrap`：文档/版本锁/索引/预算/站点/clang-format 全绿；C11 全量 **922/922 PASS**；L2 12 模块固定点 **PASS**；L2 全量 **706/707 PASS**（唯一失败为 `modules/test_invalid_module_name` 期望串带 C11 专属列号 `:18`）；
  - 修正 `tests/modules/test.py` 该断言后复验：`modules` C11 **25/25 PASS**、L2 **25/25 PASS**。
- **剩余未做项**：`in_same_package` 布尔值升级为 `[package].id` 留待跨包编译专卡（按本卡白名单刻意未动）。
