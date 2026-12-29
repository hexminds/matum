---
card_id: TC-0262
title: 同步 ADR-0059 后续文档（需求、低层设计、追踪矩阵与设计参考）
status: Done
level: L1
owner: funnyddq
created: 2026-12-30T06:00:00+08:00
adr: ADR-0059
---

# TC-0262 同步 ADR-0059 后续文档

## 1. 任务目标

履行 `ADR-0059`（已于 `8d3ea1b` 批准、`TC-0261` / `1c7d66d` 在双前端落地）的批后文档同步义务，单卡补齐以下 6 份受控文档（参照 `ADR-0058` 同步提交 `3c82d96` 口径）：

1. `docs/03-requirements.md`（`0.46` → `0.47`）：扩展 `FR-14`，补记 `linear` 线性资源、传染性规则、三态消费检查、`defer`/`errdefer` 联动、`linear_into_raw`/`linear_from_raw` 与 `tests/linear/` 验收标准；
2. `docs/06-low-level-design.md`（`0.71` → `0.72`）：补充 `linear` 无运行期布局契约与 8 条双前端逐字一致诊断契约；
3. `docs/07-traceability.md`（`0.112` → `0.113`）：在 `FR-14` 行关联 `ADR-0059`、`TC-0261` 与 `tests/linear/`；
4. `docs/design/keywords.md`（`0.12` → `0.13`）：在声明关键字与附录速查表登记 `linear`（含 `linear_into_raw`/`linear_from_raw` 说明）；
5. `docs/design/design.md`（`0.5` → `0.6`）：新增 §2.11 概述 `linear` 线性资源与三态消费约束；
6. `docs/design/special-syntax.md`（`0.2` → `0.3`）：新增 §9.2c `linear` 语法、原语与 `tests/linear/` 测试链接，并在附录一页速查表补行。

> **范围红线**：纯文档同步，不改 `src/`、`compiler/`、`tests/`，不顺手修改 `docs/00-index.md` 中既有 `ADR-0058` 行状态文字（已在 `SESSION-20261230-20` 记账，另行处理）。

## 2. 验收标准

- [x] 上述 6 份受控文档均 `+0.1` 升版且 `last_reviewed` 更新为 `2026-12-30`；
- [x] 所有诊断文案与 `ADR-0059` 决策 6 逐字一致，所有测试链接均指向 `tests/linear/` 中实际存在的文件；
- [x] `python tools/gen_ai_index.py` 更新索引并写入 `.ai/STATUS.md`；
- [x] `python tools/verify.py --gates-only` 退出码 `0`（不重跑代码/测试套件）。
