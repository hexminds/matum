---
card_id: TC-0143
title: Phase 2 求解器与锁写入稳健性（SL-05～SL-07）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0042, ADR-0045, ADR-0019]
related_task: [T-16]
---

# TC-0143 Phase 2 求解器与锁写入稳健性

## 目标

按 `docs/plan/semver-lock-improvement-plan.md` Phase 2 落地 SL-05～SL-07（SL-08 按用户决策暂缓）：`resolve_lock_find` 检测重复 `source` 与 `depverify.c` 口径统一；`CandidateList` 枚举期一次解析并复用 `SemVer`；`lock_pkg_cmp` 增加第三排序键 `source` 保证同 `(name, version)` 不同 `source` 时输出确定。

## 依据（原文引用）

- **FR-29**（`03-requirements.md`）：「四层代码组织模型（Package / Module / Namespace / Symbol）**目标态**：Package 分发与依赖（清单/锁/版本/Workspace）、Module 编译单位（多源文件、DAG、三层可见性）、Namespace 逻辑名称层、Symbol 实体归属；链接仍用 host 工具链」；验收标准原文：「每个落地切片另开 ADR/任务卡，验收须含：Package 身份隔离同名 Namespace 的正例、循环依赖 `compile_error` 断言、可见性三层用例、固定点复验；源码语法沿用 `.mtm` + `function`/`let`」。
- **ADR-0042**（Accepted）：D3「枚举顺序固定为目录名的 UTF-8 字节序升序，不依赖 `readdir` 顺序（C3）」、D4 三层求解算法。
- **ADR-0045**（Accepted）：D1「条目按 `(name, version)` 的 UTF-8 字节序升序排列」；SL-07 在不违背该排序主键的前提下追加第三稳定键。
- **ADR-0019**（Accepted）：D4「同一 source 在锁里出现两次即歧义，报错」。
- **改进计划**：SL-05、SL-06、SL-07 目标与验收判据。
- **用户 2026-12-25 决策**：SL-08 暂缓，其余 11 项按 Phase 分三张卡执行。

## 变更级别与理由

**L2**：跨 `resolve` / `depclosure` / `lockfile` 模块，统一重复锁条目判定并改内部求解数据结构；不改公开 CLI 契约、不改锁格式、不改不变量。依据为 Accepted ADR-0042 / ADR-0045 / ADR-0019 与改进计划。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/03-requirements.md（FR-29）、docs/06-low-level-design.md §7
- [x] docs/adr/0042-version-solving-semver-range.md、docs/adr/0045-lock-writing-and-locked-frozen.md、docs/adr/0019-dependency-spec-and-lock-format.md
- [x] docs/plan/semver-lock-improvement-plan.md、docs/process/task-card.md
- [x] src/resolve.c/h、src/depclosure.c、src/lockfile.c、src/depverify.c

## 允许改动的文件（白名单）

- `src/resolve.c`、`src/resolve.h`
- `src/depclosure.c`（调用 `resolve_lock_find` 的歧义处置）
- `src/lockfile.c`（`lock_pkg_cmp`）
- `tests/resolve/**`、`tests/lockwrite/**`、`tests/depverify/**`（仅补用例/断言，保留原断言）
- `docs/plan/semver-lock-improvement-plan.md`（实现进度）
- `.ai/task-cards/TC-0143-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 不得改动 `semver_range_matches` 的预发布匹配作用域（SL-08 暂缓）。
- 不得改变 `matum.lock` v1 格式、字段集、主排序键 `(name, version)` 与 `--verify-lock` 匹配键。
- 不得改变候选枚举顺序（仍为目录名 UTF-8 字节序升序）与求解结果。
- 不得改自举前端、IR、后端；不得引入第三方依赖；未获许可不得提交。

## 实现要点

1. SL-05：`resolve_lock_find` 检测重复 `source`，与 `depverify.c` 的「two lock entries share source '<key>'」口径一致；同步检查 `depclosure.c` 中所有调用点，保证重复锁在 `--resolve` 与 `--verify-lock` 两者均明确报错且不崩溃。
2. SL-06：`CandidateList` 存 `{ char *name; SemVer ver; }`，枚举期解析一次并丢弃非法目录；选择循环用 `semver_range_matches` 与 `semver_compare` 的已解析 `SemVer`，消除重复 `semver_parse` 与 `semver_range_accepts_exact`。
3. SL-07：`lock_pkg_cmp` 依次比较 `name`、`version`、`source`；解析侧 `check_order` 保持对重复 `(name, version)` 的既有拒绝，不扩大锁格式。

## 测试计划（先于实现填写）

- 新增用例：`tests/resolve/`（重复 `source` 锁 → `--resolve` 报错）、`tests/depverify/`（同一锁 → `--verify-lock` 报错）、`tests/lockwrite/`（同 `(name, version)` 不同 `source` 两次不同输入顺序写出逐字节一致或用等价单元测试验证）。
- 红阶段：`.\test.ps1 -Category resolve -NoReport` 等 → 新增用例失败；绿阶段：全量 `.\test.ps1 -NoReport` 通过。

## 验收

- [x] 红阶段：`.\test.ps1 -Category resolve -NoReport` → 28/30（2 failed：`sl05_dup_source_resolve`、`sl05_dup_source_verify`）
- [x] 绿阶段：`.\build.ps1 -SkipTest` + `.\test.ps1 -NoReport` → 597/597（修正测试断言行号 8→9）；补 `lockwrite/sl07_input_order_independent` 后 `lockwrite` 16/16
- [x] `.\verify.ps1` 通过（三阶段完成后统一跑门禁：`VERIFY OK`，606/606，文档三项 0 error）
- [x] 受控文档已 `--bump` 且本卡只升一轮（`docs/plan/semver-lock-improvement-plan.md` 0.1→0.2，三阶段共用一次升版）
- [x] 提示音：done（三阶段完成后统一发）
- [x] DoD 任务级清单全部勾选（门禁/升版/提示音见上）

## 需要同步的文档

- [x] `docs/plan/semver-lock-improvement-plan.md`（SL-05～07 落地状态，§5 执行状态）
- [x] `.ai/task-cards/README.md`（TC-0143 登记）

## 实际改动 / 偏离项（完成后填写）

1. `resolve_lock_find` / `resolve_lock_find_git` 改为检测重复 `source`（返回 -2），新增 `resolve_lock_find_checked` / `resolve_lock_find_git_checked` 与 `depverify.c` 统一报 `two lock entries share source '<key>'`；`depclosure.c` 全部调用点改用 checked 版。
2. `CandidateList` 改为 `{ char *name; SemVer ver; }`，枚举期一次解析，选择循环用 `semver_range_matches` + `semver_compare`；`lock_pkg_cmp` 增加第三键 `source`。
3. **覆盖局限**：SL-07 的同 `(name, version)` 不同 `source` 极端输入无法由 CLI 构造（锁解析 `check_order` 拒绝重复 `(name, version)`，闭包求解拒绝同 id 多来源），故以 `lockwrite/sl07_input_order_independent`（依赖声明顺序不同→写出逐字节一致）覆盖确定性，第三键作为防御性加固保留；该局限按 AGENTS §5 显式记录。
4. `--resolve` 路径未向 `depclosure_run` 传 `lock_path`（沿用原接口），重复锁诊断无锁文件行号前缀，但文案与 `--verify-lock` 一致；`--verify-lock` 可精确锚到 `matum.lock:<行>`。
