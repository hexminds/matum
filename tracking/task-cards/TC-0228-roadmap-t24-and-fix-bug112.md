---
card_id: TC-0228
title: 登记 T-24 低优先级超时待办并修复 BUG-112（fetch 夹具幂等清理）
level: L1
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [NFR-03]
related_adr: [ADR-0055]
related_task: [T-24]
---

## 目标

1. 在 `docs/plan/roadmap.md` 登记低优先级待办 `T-24`（`std.sys` 子进程捕获真超时控制）。
2. 修复 `BUG-112`：`tests/fetch/test.py` 创建 `closure_dir` 前未清理残留 `.matum/deps/` 缓存，导致 `fetch/closure_registry` 偶发失败（`TC-0220` 与 `TC-0226` 均曾命中）。

## 允许改动的文件（白名单）

- `docs/plan/roadmap.md`（已升版 `0.67` → `0.68`）
- `tests/fetch/test.py`
- `.ai/bug-log.md`
- `.ai/task-cards/TC-0228-roadmap-t24-and-fix-bug112.md`
- `.ai/sessions/SESSION-20261229-17.md`

## 验收

- [x] `docs/plan/roadmap.md` 新增 `T-24` 并升版 `+0.1`（`0.67` → `0.68`）。
- [x] `tests/fetch/test.py` 连续运行多次均 `16/16` 通过（连续 3 次 + 全量并发均 `16/16`）。
- [x] `.ai/bug-log.md` 中 `BUG-112` 标为 `Fixed`。
- [x] `python tools/verify.py` 全绿（C11 `890/890`，`Wall: 96.6s`）。
