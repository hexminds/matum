---
id: TC-0309
title: 统一 L2 驱动模块文件名为 compiler/src/driver.mtm（对齐 namespace 与 matum.toml）
level: L1
status: Done
owner: funnyddq
created: 2026-12-31T12:30:00+08:00
related: [TC-0308, CM-17]
---

# TC-0309 — 统一 L2 驱动模块文件名为 `compiler/src/driver.mtm`

## 1. 背景与目标

`compiler/src/` 全部 12 个模块中，11 个严格遵守 `文件名 == [[module]].name == namespace 末段` 规则，唯独驱动模块文件名为 `compiler/src/main.mtm`，但其 `compiler/matum.toml` 模块名与第 1 行 `namespace` 均为 `driver` / `compiler::driver`。该不一致已导致多份文档（`compiler-maturity-plan.md`、`docs/zh-Hans/getting-started.md`）误写为 `compiler/src/driver.mtm`。

本卡将 `compiler/src/main.mtm` 重命名为 `compiler/src/driver.mtm`，消除唯一例外，不改变任何语言语义、编译产物行为或 CLI 契约。

## 2. 改动清单

- 重命名 `compiler/src/main.mtm` → `compiler/src/driver.mtm`
- `compiler/matum.toml`：`sources = ["src/main.mtm"]` → `sources = ["src/driver.mtm"]`
- `compiler/src/codegen_x64.mtm`：注释 `main.mtm` → `driver.mtm`
- `tests/compiler_pkg/test.py`：4 处 `compiler/src/main.mtm` → `compiler/src/driver.mtm`
- `docs/06-low-level-design.md`、`docs/07-traceability.md`：更新现行架构与追踪矩阵路径引用并升版（历史 ADR、`development-log.md` 与旧会话记录不追溯改写）

## 3. 验证方式

- `python tools/verify.py --bootstrap`：退出码 `0`（文档/版本/索引门禁 + L2 12 模块固定点 + C11 与 L2 全量测试）。
- `git grep -n "compiler/src/main\.mtm" compiler/ tools/ tests/ docs/06-low-level-design.md docs/07-traceability.md`：无残留引用。

## 4. 验收标准

- [x] `compiler/src/driver.mtm` 存在且 `compiler/src/main.mtm` 已移除。
- [x] `compiler/src/` 下 12 个模块全部满足 `文件名 == [[module]].name == namespace 末段`。
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（`VERIFY OK`，`216.64s`：C11 release `1136/1136`、L2 `876/876`、13 模块固定点 `19EA758BD488F3F1509C942576A3A8E303ACC87B6DFC5F167D0CEE71E1429344`）。
