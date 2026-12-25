---
card_id: TC-0144
title: Phase 3 边界与持久化硬化（SL-09～SL-12）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0045, ADR-0042, ADR-0019]
related_task: [T-16]
---

# TC-0144 Phase 3 边界与持久化硬化

## 目标

按 `docs/plan/semver-lock-improvement-plan.md` Phase 3 落地 SL-09～SL-12：统一路径缓冲上限到 2048、消除 `compare_prerelease` 的 256 字节栈缓冲与长标识退化、在平台层补 `platform_file_sync()`（Linux `fsync` / Windows `FlushFileBuffers`）并在锁写入读回校验前调用、补齐 `^0.0.0` / `^0.0.x` / `~0.0.x` / `=` / `||` 等边界测试矩阵与 `semver.h` 不支持运算符注释。

## 依据（原文引用）

- **FR-29**（`03-requirements.md`）：「四层代码组织模型（Package / Module / Namespace / Symbol）**目标态**：Package 分发与依赖（清单/锁/版本/Workspace）、Module 编译单位（多源文件、DAG、三层可见性）、Namespace 逻辑名称层、Symbol 实体归属；链接仍用 host 工具链」；验收标准原文：「每个落地切片另开 ADR/任务卡，验收须含：Package 身份隔离同名 Namespace 的正例、循环依赖 `compile_error` 断言、可见性三层用例、固定点复验；源码语法沿用 `.mtm` + `function`/`let`」。
- **ADR-0045**（Accepted）：D1 锁字节形态、D4 原子写（tmp + rename、失败不产半截锁）。
- **ADR-0042**（Accepted）：D1 版本约束语法「只接受完整三段式」「不接受 `+build` 元数据」，范围表达式字符集限 `0-9A-Za-z.^~><=|*-`；D2 SemVer 2.0.0 优先级规则。
- **不变量 I-12**：平台相关代码只在 `src/platform/` 与 `src/backend/`。
- **改进计划**：SL-09、SL-10、SL-11、SL-12 目标与验收判据。
- **用户 2026-12-25 决策**：SL-08 暂缓，其余 11 项按 Phase 分三张卡执行。

## 变更级别与理由

**L2**：跨 `lockfile` / `semver` / `platform` 模块，新增平台抽象接口 `platform_file_sync()`（不变量 I-12 的封装调整）并强化持久化与边界处理；不改公开 CLI 契约、不改锁格式、不改不变量本身。按「判不准取高一级」定为 L2，依据为 Accepted ADR-0045 / ADR-0042 与改进计划。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/03-requirements.md（FR-29）、docs/01-charter.md（I-12）
- [x] docs/adr/0045-lock-writing-and-locked-frozen.md、docs/adr/0042-version-solving-semver-range.md
- [x] docs/plan/semver-lock-improvement-plan.md、docs/process/task-card.md
- [x] src/lockfile.c/h、src/semver.c/h、src/platform/platform.h、src/platform/windows/platform_win.c、src/platform/linux/platform_linux.c
- [x] tests/depspec/test.ps1、tests/resolve/test.ps1、tests/lockwrite/test.ps1

## 允许改动的文件（白名单）

- `src/lockfile.c`、`src/lockfile.h`
- `src/semver.c`、`src/semver.h`
- `src/platform/platform.h`、`src/platform/windows/platform_win.c`、`src/platform/linux/platform_linux.c`
- `tests/depspec/**`、`tests/resolve/**`、`tests/lockwrite/**`（仅补用例/断言，保留原断言）
- `docs/plan/semver-lock-improvement-plan.md`（实现进度）
- `.ai/task-cards/TC-0144-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 不得改动 `semver_range_matches` 的预发布匹配作用域（SL-08 暂缓）。
- 不得改 `matum.lock` v1 格式、字段集、排序规则；不得引入第三方依赖。
- 不得在非 `src/platform/` 处写 `#ifdef _WIN32` 或平台专属系统调用（I-12）。
- 不得改自举前端、IR、后端；未获许可不得提交。

## 实现要点

1. SL-09：`lockfile_write` 的 `tmp_path` 缓冲与 `resolve.c` / `depverify.c` 统一为 2048（抽公共常量 `MATUM_LOCK_PATH_MAX` 或在 `lockfile.h` 定义常量，避免散落魔数）。
2. SL-10：`compare_ident` / `compare_prerelease` 改为 `(const char *ptr, size_t len)` 切片直接比较，去掉 `abuf[256]/bbuf[256]` 与长标识退化分支。
3. SL-11：平台层新增 `int platform_file_sync(FILE *f)`（Windows `_fileno` + `FlushFileBuffers((HANDLE)_get_osfhandle(fd))`；Linux `fileno` + `fsync`），`lockfile_write` 在 `fwrite` 后 `fflush` + `platform_file_sync` 再 `fclose`；失败仍删 tmp、不改原锁。
4. SL-12：在 `semver.h` 注释中明确不支持的运算符与语法（`!=`、部分版本、`+build`、空格、逗号，对齐 ADR-0042 D1），并补边界用例矩阵。

## 测试计划（先于实现填写）

- 新增用例：`tests/depspec/` 与 `tests/resolve/`（`^0.0.0`、`^0.0.x`、`~0.0.x`、`=`、`||` 多分句、`!=`/空格/逗号拒绝边界）、`tests/lockwrite/`（长路径写入、原子写失败清理回归）。
- 红阶段：`.\test.ps1 -Category <相关套件> -NoReport` → 新增用例失败；绿阶段：全量 `.\test.ps1 -NoReport` 通过。

## 验收

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）：`.\test.ps1 -Category resolve -NoReport` 用基线 `semver.c` 复跑 30/32，`resolve/sl10_long_prerelease_reject` FAIL（同时基线复现 SL-01 `sl01_diff_digit_alnum` FAIL）；`depspec` 红阶段旧实现的 `sl12_*` / `sl02_*` 用例按设计先红后绿（见 TC-0142）
- [x] 绿阶段：实现后 `.\test.ps1` 全绿（记录命令 + 通过数）：`.\build.ps1 -SkipTest` + `.\test.ps1 -NoReport` → **606/606**，exit 0；`resolve` 32/32、`depspec` 44/44、`lockwrite` 16/16、`lockfile` 19/19
- [x] `.\verify.ps1` 通过（`VERIFY OK`，文档三项 0 error，606/606）
- [x] 受控文档已 `--bump` 且本卡只升一轮（`docs/plan/semver-lock-improvement-plan.md` 0.1→0.2，三阶段共用一次升版）
- [x] 提示音：done（三阶段完成后统一发）
- [x] DoD 任务级清单全部勾选（门禁/升版/提示音见上）

## 需要同步的文档

- [x] `docs/plan/semver-lock-improvement-plan.md`（SL-09～12 落地状态，§5 执行状态）
- [x] `.ai/task-cards/README.md`（TC-0144 登记）

## 实际改动 / 偏离项（完成后填写）

1. SL-09：`src/lockfile.h` 定义 `MATUM_LOCK_PATH_MAX 2048`，`lockfile_write` 的 `tmp_path` 改用该常量，与 `resolve.c` 的 `RESOLVE_PATH_MAX 2048` 及 `depverify.c` 对齐。
2. SL-10：`src/semver.c` 的 `compare_ident_n(a, la, b, lb)` 改为切片直接比较（`strncmp`），`compare_prerelease` 按 `.` 定位子串长度传参；删除 `abuf[256]/bbuf[256]` 与整串 `strcmp` 退化分支。`semver.h` 注释明确不支持的语法（`!=`、部分版本、`+build`、空格、逗号）。
3. SL-11：`platform.h` 新增 `int platform_file_sync(FILE *f)`（`#include <stdio.h>`），Windows 实现 `_get_osfhandle(_fileno(f))` + `FlushFileBuffers`，Linux 实现 `fsync(fileno(f))`；`lockfile_write` 在 `fwrite` 后执行 `fflush` + `platform_file_sync` 再 `fclose`，任一步失败仍删 tmp、不改原锁。
4. SL-12：`tests/depspec/` 新增 `sl12_tilde_zero_zero`、`sl12_explicit_eq`、`sl12_multi_union`、`sl12_reject_neq`、`sl12_reject_comma`、`sl12_reject_range_space`（及 Phase 1 的 `sl02_*`）边界矩阵；`tests/lockwrite/` 增加确定性用例；`semver.h` 注释对齐 ADR-0042 D1。
5. 测试设计修正（偏离初稿）：初版 `sl10_long_prerelease` 走锁版本回显路径，暴露的是 `depclosure.c` 的 `CL_VER_MAX=128` 截断而非 SL-10 比较语义；改为范围上界含 300 位纯数字标识（`>=1.0.0-1<299 个 0>`）触发 `compare_prerelease`，并配 `resolve/sl10_long_prerelease_accept`（`<=` 选 `1.0.0-10`）正例。截断问题按红线 §0.4 记入 `.ai/bug-log.md` BUG-046（Open），未越白名单改 `depclosure.c`。
6. **覆盖局限**：跨平台 `fsync`/`FlushFileBuffers` 的掉电场景无法在测试中真实模拟，仅验证正常写入与失败清理不回归；单进程崩溃注入未覆盖，风险登记于本卡说明。
