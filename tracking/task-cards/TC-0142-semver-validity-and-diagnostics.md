---
card_id: TC-0142
title: Phase 1 SemVer 规范正确性与 ADR-0042 D8 候选诊断（SL-01～SL-04）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0042, ADR-0019, ADR-0046]
related_task: [T-16]
---

# TC-0142 Phase 1 SemVer 规范正确性与候选诊断

## 目标

按 `docs/plan/semver-lock-improvement-plan.md` Phase 1 落地 SL-01～SL-04：修正预发布纯数字段判定与字母段优先级、解析期拒绝前导零与溢出并防止 `^`/`~` 上界回绕、补齐 ADR-0042 D8 要求的候选/目录列表诊断、把全仓 SemVer 合法性校验收敛到 `semver_parse()`。不改变已冻结的预发布匹配作用域（SL-08 暂缓），不改变任何对外契约语义。

## 依据（原文引用）

- **FR-29**（`03-requirements.md`）：「四层代码组织模型（Package / Module / Namespace / Symbol）**目标态**：Package 分发与依赖（清单/锁/版本/Workspace）、Module 编译单位（多源文件、DAG、三层可见性）、Namespace 逻辑名称层、Symbol 实体归属；链接仍用 host 工具链」；验收标准原文：「每个落地切片另开 ADR/任务卡，验收须含：Package 身份隔离同名 Namespace 的正例、循环依赖 `compile_error` 断言、可见性三层用例、固定点复验；源码语法沿用 `.mtm` + `function`/`let`」。
- **ADR-0042**（Accepted）：D1 版本约束语法、D2 SemVer 比较与预发布版优先级、D3 候选来源与枚举规则（「该 id 下一个合法候选都没有时报错，并列出该 id 下全部可见目录名」）、D8 诊断文案（「候选清单在『不可满足』与『无合法版本』两种情形下必须列出，便于用户判断是约束写错还是版本没发布」）。
- **改进计划**（`docs/plan/semver-lock-improvement-plan.md`）：SL-01、SL-02、SL-03、SL-04 目标与验收判据，Phase 1 分阶段建议。
- **用户 2026-12-25 决策**：SL-08 暂缓，其余 11 项按 Phase 分三张卡执行。

## 变更级别与理由

**L2**：跨 `semver` / `manifest` / `lockfile` / `resolve` 四个模块，统一 SemVer 合法性校验口径并扩充诊断内容；不改变 ADR-0042 已冻结的匹配/求解语义、不改不变量、不改 IR 与自举前端。按「判不准取高一级」定为 L2，依据为 Accepted ADR-0042 与改进计划。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/00-index.md、docs/03-requirements.md（FR-29）、docs/06-low-level-design.md §7
- [x] docs/adr/0042-version-solving-semver-range.md、docs/adr/0019-dependency-spec-and-lock-format.md、docs/adr/0046-lock-leaf-identity-validation.md
- [x] docs/plan/semver-lock-improvement-plan.md、docs/process/task-card.md
- [x] src/semver.c/h、src/manifest.c/h、src/lockfile.c、src/resolve.c、src/depverify.c
- [x] tests/depspec/test.ps1、tests/resolve/test.ps1、tests/manifest/test.ps1、tests/lockfile/test.ps1

## 允许改动的文件（白名单）

- `src/semver.c`、`src/semver.h`
- `src/manifest.c`、`src/manifest.h`（`manifest_valid_semver` 收敛转发）
- `src/lockfile.c`、`src/resolve.c`
- `tests/depspec/**`、`tests/resolve/**`、`tests/manifest/**`、`tests/lockfile/**`（仅补断言/用例，保留原断言零改动）
- `docs/plan/semver-lock-improvement-plan.md`（实现进度）
- `.ai/task-cards/TC-0142-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 不得改动 `semver_range_matches` 的预发布匹配作用域（SL-08 暂缓，须先修订 ADR-0042 并获批）。
- 不得改 `matum.lock` v1 格式、字段集、排序规则与 `--verify-lock` 匹配键。
- 不得改自举前端 `matumc.mtm`、lexer/parser/IR/后端。
- 不得删改既有测试断言；不得引入第三方依赖或隐式联网。
- 未获用户明确许可不得 `git commit` / `git push`。

## 实现要点

1. SL-01：`is_all_digits(const char *s, size_t len)` 仅全 `[0-9]` 判为数字段；数字段按去前导零后长度+字典序比较且低于字母段；字母段按 ASCII 字典序比较（切片比较，不拷贝）。
2. SL-02：`parse_version_at` 拒绝每段前导零与超过 `UINT_MAX` 的数值；`expand_caret_tilde` 检查 `up` 上界分量（`major` / `minor`）为 `UINT_MAX` 时报错，避免 `+1` 回绕。
3. SL-03：`no candidate version` 与 `version conflict` 追加 `candidates: [v1, v2, ...]`；`no published version found` 追加目录内可见条目；列表按目录名 UTF-8 字节序升序（D3），追加在原诊断末尾以兼容既有子串断言。
4. SL-04：`manifest_valid_semver` 内部直接转发 `semver_parse()`，全仓仅一份 SemVer 合法性校验实现；`lockfile.c` 与 `manifest.c` 共用。

## 测试计划（先于实现填写）

- 新增用例：`tests/depspec/`（前导零、溢出、`^4294967295.0.0`、`~0.4294967295.0`、`01.2.3` 等）、`tests/resolve/`（三类诊断追加候选/目录列表）、`tests/manifest/`（前导零/非法预发布段与锁判定一致）、`tests/depspec/`（预发布比较序 `1.0.0-2 < 1.0.0-1alpha < 1.0.0-alpha`、`1.0.0-01 < 1.0.0-01a` 可通过 `--check-specs` 与 `--resolve` 候选择优间接断言）。
- 红阶段：`.\test.ps1 -Category <相关套件> -NoReport` → 新增用例失败；绿阶段：全量 `.\test.ps1 -NoReport` 通过。

## 验收

- [x] 红阶段：新增 15 条用例，`.\test.ps1 -Category <depspec|manifest|lockfile|resolve> -NoReport` → depspec 33/38（5 failed）、manifest 15/17（2 failed）、lockfile 17/19（2 failed）、resolve 24/28（4 failed）；`resolve/sl01_diff_digit_alnum` 实测选 `1.0.0-1000` 而非 `1.0.0-2a`，证实 SL-01 混合段误判
- [x] 绿阶段：`.\build.ps1 -SkipTest` + `.\test.ps1 -NoReport` → **595/595，exit 0**（原 580 条零改动）
- [x] `.\verify.ps1` 通过（三阶段完成后统一跑门禁：`VERIFY OK`，606/606，文档三项 0 error）
- [x] 受控文档已 `--bump` 且本卡只升一轮（`docs/plan/semver-lock-improvement-plan.md` 0.1→0.2，三阶段共用一次升版）
- [x] 提示音：done（三阶段完成后统一发）
- [x] DoD 任务级清单全部勾选（门禁/升版/提示音见上）

## 需要同步的文档

- [x] `docs/plan/semver-lock-improvement-plan.md`（SL-01～04 落地状态，§5 执行状态）
- [x] `docs/plan/status.md`、`docs/plan/risks.md`（本卡未新增风险与运行数字，未涉及）
- [x] `.ai/task-cards/README.md`（TC-0142 登记）

## 实际改动 / 偏离项（完成后填写）

1. SL-01：`src/semver.c` 新增 `is_all_digits(s, len)`，仅全字符 `[0-9]` 走数值比较（去前导零后长度 + 字典序），混合段与字母段按 ASCII 字典序比较且高于纯数字段；比较改为 `strncmp` 切片，不拷贝。
2. SL-02：`parse_version_at` 拒绝每段前导零（`01`）与超过 `UINT_MAX` 的数值；`expand_caret_tilde` 在 `major`/`minor` 达 `UINT_MAX`（`^`/`~` 上界回绕）时返回 `version range upper bound overflow` 诊断。
3. SL-03：`resolve.c` 候选枚举增加 `StrList visible` 收集全部可见目录名；`no candidate version` / `version conflict` 追加 `; candidates: [..]`，`no published version found` 追加 `; visible entries: [..]`，列表按目录名 UTF-8 字节序升序（ADR-0042 D3）。
4. SL-04：`manifest_valid_semver` 改为直接转发 `semver_parse()`，`lockfile.c` 亦改调 `semver_parse()` 后释放；全仓仅一份合法性校验实现。
5. 测试：新增 15 条用例（depspec 5、manifest 2、lockfile 2、resolve 6），既有 580 条断言零改动；红阶段 depspec 33/38、manifest 15/17、lockfile 17/19、resolve 24/28；绿阶段 595/595；最终全量 606/606（含 Phase 2/3 新增）。
