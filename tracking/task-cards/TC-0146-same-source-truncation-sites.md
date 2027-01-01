---
card_id: TC-0146
title: 收口 BUG-046 同源截断点（depclosure / resolve / fetch 标识、源键与路径拼接）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0019, ADR-0020, ADR-0042, ADR-0043, ADR-0045, ADR-0046]
related_task: [T-16]
---

# TC-0146 收口 BUG-046 同源截断点

## 目标

TC-0145 修掉 `CL_VER_MAX` 后，同文件与同链路仍有一批**同源静默截断点**。本卡把它们统一改为
「超限走 `diag_error` 诊断，禁止 `snprintf` 静默截断」：

1. `src/depclosure.c`：`CL_ID_MAX`（package id / path 依赖 id / git url 依赖 id）、`CL_KEY_MAX`
   （`src_key` / `identity` / `key` / `lock_source` 等组合键）、`CL_PATH_MAX`（`pkg_dir` /
   git 缓存目录 / 清单路径拼接）。
2. `src/resolve.c`：`registry:<id>` 锁键、候选目录 `dir`、源树路径 `vdir`、`git:<url>` 锁键。
3. `src/fetch.c`：`src_dir`、`seed`（缓存键输入）、`deps_root` / `cache_dir` / `tmp_dir` /
   `scratch_dir` / `source_file` 等路径拼接、`regroot` 拷贝、`depspec_source_key` 失败诊断。

## 依据（原文引用）

- **TC-0145 实际改动 / 偏离项 4**：「同源但仍未修的固定缓冲：`CL_ID_MAX 256`、`CL_KEY_MAX 1024`
  （`src_key`/`lock_source`/`key` 等）与 `fetch.c` 的目录/路径拼接截断；不在本卡白名单，未动。」
- **红线 §0.1**「不伪造结果」与红线 §0.4「不扩大范围，顺手发现的问题记账」：TC-0145 已记账，
  本卡开卡收口。
- **用户 2026-12-25 决策**：「收口同类截断点（推荐）：开 TC-0146，把 depclosure.c 的
  CL_ID_MAX/CL_KEY_MAX、resolve.c、fetch.c 的 id/key/source/路径拼接静默截断改为检长诊断，
  补超长 id/source 回归用例」。
- **用户 2026-12-25 决策**：「先提交这次改动」→ 已提交 `58f87d5`；本卡为其后续。

## 变更级别与理由

**L2**：跨 `depclosure` / `resolve` / `fetch` 三个 C 前端驱动层模块，改变超长标识/路径的处理
行为（静默截断 → 显式诊断）；不改锁/清单格式、不改 CLI 参数、不改不变量。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md（I-12）、docs/03-requirements.md（FR-29）
- [x] docs/adr/0042-version-solving-semver-range.md、docs/adr/0043-dependency-closure.md
- [x] docs/adr/0019-mat…（checksum 口径）、docs/adr/0020（fetch 缓存）
- [x] src/depclosure.c、src/resolve.c、src/resolve.h、src/fetch.c、src/fetch.h
- [x] src/depspec.c（id 规则：`registry:` id 已限 <256；`git:` url 与 `path:` 无上限）
- [x] src/manifest.c（`manifest_valid_package_id` 只限 owner 段 <128，name 段无上限）
- [x] tests/resolve/test.ps1、tests/fetch/test.ps1、tests/scripts/test_runner.ps1

## 允许改动的文件（白名单）

- `src/depclosure.c`
- `src/resolve.c`
- `src/fetch.c`
- `tests/resolve/**`（仅新增夹具与断言，保留原断言）
- `tests/fetch/**`（仅新增夹具与断言，保留原断言）
- `.ai/task-cards/TC-0146-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.workbuddy/memory/**`

## 明确禁止

- 不得改 `matum.lock` / 清单格式、SemVer 语义、锁排序与唯一性规则。
- 不得改 `src/main.c` 的 `registry_root[1024]` CLI 缓冲（本次盘点发现其上限小于下游 2048，
  属另一簇问题；按红线只记账，见「已知遗留」）。
- 不得改自举前端、IR、后端；不得引入第三方依赖。
- 不得删改既有测试断言；未获许可不得 `git commit` / `git push`。

## 实现要点

1. **统一助手（每文件本地 static）**
   - `*_check_len(src, cap, what, label, path, line)`：超限 `diag_error` 报
     `<what> for '<label>' is too long (<n> bytes, limit <cap-1> bytes)`（`label == NULL` 时省略
     `for '...'`）；成功返回 1。
   - `*_copy_checked`、`*_format_checked`（`vsnprintf`，超限清空目标并同文案诊断）。
   - `depclosure.c` 现有 `cl_copy_version` 改为 `cl_copy_checked(..., "version string", ...)`，
     BUG-046 文案逐字节不变。
2. **depclosure.c**
   - 入口：`cl_pending_push` 先调 `cl_validate_spec`（依赖声明入口检长）：
     `registry` package id、`path` 的 `path`、`git` 的 `url` 均须 `< CL_ID_MAX`；
     `depspec_source_key` 失败补诊断（兜底，正常不可达）。
     超限文案：`package id for '<alias>' is too long` / `dependency path for '<alias>' ...` /
     `git url for '<alias>' ...`，锚声明行。
   - `pm.id`（`path` / `git` 分支有清单时）：`package id` 检长，锚 `<pkg>/matum.toml:<id_line>`。
   - 组合键：`path` / `git` 的 `identity` / `key` 用 `*_format_checked`（`package identity` /
     `package key`），含 `pkg_dir`/缓存目录时保持有界。
   - 路径：registry `pkg_dir` 统一走 `cl_format_checked`（`package path`，带字节数）；
     git `cache_dir` 检长；`cl_load_manifest` 的 `<pkg_dir>/matum.toml` 与入口 `base` /
     `regroot` 拷贝检长。
   - registry 分支的 `id`/`key`/`identity`：id 经入口 `< 256`，组合串上界可证（注释说明）。
3. **resolve.c**
   - `resolve_solve_registry`：`registry:<id>` 源键、`vdir`（`package path`）检长。
   - `enumerate_candidates`：`<regroot>/<id>` 检长（新增 `const DepOrigin *origin` 形参用于锚点）。
   - `resolve_lock_find_git`：键超限返回 `-1`（不截断）；`resolve_lock_find_git_checked`：
     先将 `git:<url>` 检长格式化，超限 `diag_error(lock_path, 0, 0, "source key for '<url>' ...")`
     返回 0。
4. **fetch.c**
   - `fetch_one_registry`：`src_dir`（`registry source path`）、`seed`（`cache key`）、
     `deps_root`/`cache_dir`/`source_file`/`tmp_dir`（`cache path`）。
   - `fetch_one_git`：`deps_root`/`scratch_dir`/`cache_dir`/`source_file`/`tmp_dir` 检长。
   - `fetch_deps` / `fetch_closure_item`：`regroot` 拷贝、`manifest_dir` 入口、`path:` 的
     `raw` 拼接与 `depspec_source_key` 失败补诊断。

## 验收

- [x] 红阶段：先写用例并看到失败（`resolve` 35/39，4 条 tc0146 FAIL；`fetch` 15/16，1 条 tc0146 FAIL）
- [x] 绿阶段：实现后单测 `resolve` 39/39、`fetch` 16/16；全量见下方「验证记录」
- [~] `.\verify.ps1`：文档三项 0 error、构建通过；全量测试在沙箱内因 `build\matumc.exe` 被降为 Low IL（环境限制，非本卡改动）致 `git` 7 条失败 → exit 1；改用 `%TEMP%` 副本 + `MATUM_LIB_PATH` 实跑全量 **614/614 PASS，exit 0**
- [x] 受控文档未改（本卡未触碰 `docs/`，无需 `--bump`）
- [x] 提示音：done（已触发）
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `.ai/task-cards/README.md`（TC-0146 登记 → Done）
- [x] `.ai/sessions/SESSION-20261225-11.md`（交接记录）
- [x] `.ai/bug-log.md`（BUG-047 登记为 Open）

## 回归用例设计（新增，不改原断言）

`tests/resolve/test.ps1`：

1. `resolve/tc0146_path_too_long`：`path:<300 个 x>` → `dependency path for 'lib' is too long (300 bytes, limit 255 bytes)`。
2. `resolve/tc0146_git_url_too_long`：`git:https://<300 个 a>` → `git url for 'lib' is too long (308 bytes, limit 255 bytes)`。
3. `resolve/tc0146_manifest_id_too_long`：path 依赖包清单 `id = "acme.<300 个 a>"` →
   `<pkg>/matum.toml:3: error: package id for 'lib' is too long (305 bytes, limit 255 bytes)`。
4. `resolve/tc0146_package_path_too_long`：registry id 255 字节 + 锁版本 1023 字节 + `--registry`
   810 字节 → `package path for '<id255>' is too long (2090 bytes, limit 2047 bytes)`。

`tests/fetch/test.ps1`：

5. `fetch/tc0146_registry_source_path_too_long`：同上夹具经 `--fetch --lock` →
   `registry source path for 'm' is too long (2090 bytes, limit 2047 bytes)`。

## 已知遗留（只记账，不在本卡改）

- `src/main.c` 五处 `registry_root[1024]` / `guard_registry[1024]` / `verify_registry[1024]`
  （以及 `read_config_registry_root` 的 `base_dir[1024]`/`value[1024]`）拷贝 `--registry` /
  `MATUM_REGISTRY` / 配置项时 `snprintf` 静默截断；上限 1023 与下游 `CL_PATH_MAX 2048` 不一致。
  待记 BUG-047。
- `src/depclosure.c` 诊断文本缓冲（`cl_cycle_text` / `constraints` / `text`）按缓冲截断属
  「诊断文本截短」，不影响选定结果与落盘，暂不纳入。

## 实际改动 / 偏离项（完成后填写）

**实际改动**（均在本卡白名单内）：

- `src/depclosure.c`：
  - 新增 `cl_check_len` / `cl_copy_checked` / `cl_format_checked`，`cl_copy_version` 改为
    `cl_copy_checked(..., "version string", ...)`（BUG-046 文案逐字节不变）。
  - 新增 `cl_validate_spec`，在 `cl_pending_push` 入口校验 `package id` / `dependency path` /
    `git url` 长度（`CL_ID_MAX`），超限锚依赖声明行并返回 0；`depspec_source_key` 失败补诊断。
  - `cl_load_manifest` 增 `path_cap` 形参，清单路径拼接走 `cl_format_checked`（`manifest path`）；
    registry 分支 `src_key`（`source key`）、`pkg_dir`（`package path`）、`pm.id`（`package id`
    + 锚 `matum.toml:<id_line>`）检长；path / git 分支 manifest 身份与 key 检长；git 缓存目录
    `package path` 检长；`depclosure_run` 的 base 清单路径与 `regroot` 拷贝检长。
- `src/resolve.c`：
  - 新增 `resolve_format_checked`；锁键拆为 `git_lock_key` / `lock_find_git_key`，
    `resolve_lock_find_git` 超限返回 -1，`resolve_lock_find_git_checked` 报
    `source key for '<url>' is too long ...`；
  - `enumerate_candidates` 增 `const DepOrigin *origin` 形参，`<regroot>/<id>` 路径检长并锚
    `origin->path:origin->line`；`resolve_solve_registry` 的锁 `src_key`、`vdir`（`package path`）检长。
- `src/fetch.c`：
  - 新增 `fetch_check_len` / `fetch_format_checked`；`fetch_one_registry` 的 `src_dir`
    （`registry source path`）、`seed`（`cache key`）、`deps_root`/`cache_dir`/`source_file`/
    `tmp_dir`（`cache path`）检长；`fetch_one_git` 的各缓存路径与 SDK 目录检长；
    `fetch_deps` 的 base 清单路径、`regroot` 拷贝、`depspec_source_key` 失败诊断；
    `fetch_closure_item` 的 base/regroot/`raw` 路径检长；`read_cached_checksum` 路径检长。
- 测试（`tests/resolve/test.ps1` 新增 4 条，`tests/fetch/test.ps1` 新增 1 条，不改既有断言）：
  `resolve/tc0146_path_too_long`、`resolve/tc0146_git_url_too_long`、
  `resolve/tc0146_manifest_id_too_long`、`resolve/tc0146_package_path_too_long`、
  `fetch/tc0146_registry_source_path_too_long`，以及对应夹具/锁文件。

**验证记录（实跑）**：

- 红阶段：`.\test.ps1 -Category resolve -NoReport` → 35/39（4 条新增 tc0146 FAIL）；
  `.\test.ps1 -Category fetch -NoReport` → 15/16（1 条新增 tc0146 FAIL）。
- 绿阶段：`resolve` 39/39、`fetch` 16/16。
- 全量（沙箱内工作区 exe）：`.\test.ps1 -NoReport` → 607/614，失败 7 条全为 `git` 套件
  `sh.exe ... NtCreateDirectoryObject(...): 0xC0000022`；`verify.ps1` 文档三项 0 error、构建成功，
  仅因 `git` 7 条 exit 1。
- 环境定位（非本卡改动）：`build\matumc.exe` 被沙箱以 **Low 完整性级别**启动，子进程继承 Low IL
  后无法写 `%TEMP%`（`CreateFile err=5`）与创建 `\BaseNamedObjects\msys-2.0*`（`0xC0000022`）；
  同一二进制复制到 `%TEMP%` 运行则为 Medium IL，`git` 套件 8/8 PASS。
- 全量复核：`Copy-Item .\build\matumc.exe "$env:TEMP\matumc_git_probe.exe"` +
  `$env:MATUM_LIB_PATH='<repo>\src\lib'` + `.\test.ps1 -Compiler "$env:TEMP\matumc_git_probe.exe" -NoReport`
  → **614/614 PASS，exit 0**。

**偏离项 / 遗留**：

- 未改 `src/main.c` 的 `registry_root[1024]` 等静默截断点，已按「已知遗留」记入 `.ai/bug-log.md` BUG-047（Open）。
- `verify.ps1` 尚未在不受沙箱降权的环境中以工作区 exe 复跑（本次以等价副本验证全量 614/614）；
  待用户确认是否把「工作区路径降为 Low IL」记入 `docs/09-operations.md` 已知坑（需另开卡并升版）。
- 未 `git commit`（本卡未获提交许可，改动保留在工作区）。
