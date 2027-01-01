---
card_id: TC-0255
title: 将 Module.in_same_package 布尔标记升级为基于 [package].id 的身份判定
level: L1
status: Done
owner: funnyddq
created: 2026-12-30
related_fr: [FR-29]
related_adr: [ADR-0016]
related_task: [T-16]
---

# TC-0255 `package` 可见性按 `[package].id` 身份判定

## 目标
关闭 `TC-0254` 收口时遗留的风险项：将 `src/module.c` 中 `Module.in_same_package` 布尔标记替换为 `char *package_id`（来自 `manifest->id`），确保 `VIS_PACKAGE` 可见性与 `[[module]].deps` 依赖边界严格按 `[package].id` 字符串相等判定。

## 依据（原文引用）
- `docs/adr/0016-four-layer-package-architecture.md`（v0.4）D1.1：
  > 「`package` 可见性按**同一 Package 身份（`[package].id`）**判定，不得退化为无身份区分的布尔标记（跨包合并编译时，不同 Package 的模块互相不得访问对方的 `package` 符号）。」

## 变更级别与理由
**L1**：单文件（`src/module.c`）内部可见性判定数据结构收敛，不改变公开 CLI、IR 或 L2 自举前端。

## 允许改动的文件（白名单）
- `.ai/task-cards/TC-0255-package-id-visibility.md`
- `src/module.c`
- `.ai/task-cards/INDEX.md`、`.ai/STATUS.md`（经 `gen_ai_index.py`）

## 设计方案（五要素）
1. **改动点与文件**：`src/module.c` 用 `char *package_id;` 替代 `int in_same_package;`，新增 `modules_same_package()` 比较非空 `package_id`，在 `free_module_metadata()` 中释放。
2. **技术取向**：复用既有 `manifest->id` 字符串（与 `build_mtmi_text()` 输出的 `package_id` 同源）。
3. **兼容性与影响面**：单包 `matum.toml` 下所有模块共享同一 `manifest->id`，既有 `pkg_ok` / `ns_use` / `ns_alias_merge` 行为完全不变；空 `package_id` 或不同 `package_id` 之间不再误放行 `VIS_PACKAGE`。
4. **被否决方案与理由**：维持布尔值 `in_same_package` 并仅加注释——违反 ADR-0016 D1.1，后续接入多包合并时必出越权漏洞。
5. **验证方式与期望值来源**：`python tools/verify.py`（C11 全量并发，重点 `multimod` 11/11 与 `modules` 25/25 通过）；注：当前 `main.c` 尚无多 `matum.toml` 合并编译入口，故跨包 `VIS_PACKAGE` 拒绝负例待多包加载专卡补齐。

## 验收
- [x] `src/module.c` 中不再存在 `in_same_package` 字段
- [x] `python tools/verify.py` 全绿（922/922 PASS，`VERIFY OK`）
- [x] `python tools/gen_ai_index.py` 已更新索引

## 实际改动 / 偏离项（完成后填写）
- `src/module.c`：用 `char *package_id;`（取自 `manifest->id`）替代 `int in_same_package;`，新增 `modules_same_package()` 严格比较非空 `[package].id`，在 `module_can_use_target()`、`symbol_accessible()` 中使用，并在 `free_module_metadata()` 中释放。
- 验证：`python tools/verify.py` → `Total: 922 | Passed: 922 | Failed: 0 | VERIFY OK`（`multimod` 11/11、`modules` 25/25）。
- 说明：当前 `src/main.c` 尚无多 `matum.toml` 合并编译入口，故跨包 `VIS_PACKAGE` 拒绝负例待多包加载专卡补齐。
