---
card_id: TC-0145
title: 修复 BUG-046 depclosure/resolve 版本串静默截断
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0042, ADR-0043, ADR-0045, ADR-0046]
related_task: [T-16]
---

# TC-0145 修复 BUG-046 版本串静默截断

## 目标

修复 `.ai/bug-log.md` BUG-046：`src/depclosure.c` 的 `CL_VER_MAX=128` 对超长版本（如 309 字节的
`1.0.0-0a<300 个 0>`）用 `snprintf` 静默截断，导致 `--resolve --lock` 输出与锁内容不一致，并且
截断后的版本还会传给目录定位与写锁路径。按 Bug 记录的修法：把版本缓冲与 `CL_KEY_MAX` 对齐并
**在截断前走诊断**（`diag_error`），同步修 `src/resolve.c` 的 `out_version` 静默截断，补回归用例。

## 依据（原文引用）

- **BUG-046**（`.ai/bug-log.md`）：「位置：`src/depclosure.c:38`（`#define CL_VER_MAX 128`）及行 460
  `resolve_solve_registry(..., version, sizeof(version), ...)`」「修法：把 `CL_VER_MAX` 与 SemVer
  合法长度上限对齐（或改为按长度动态分配），并在截断前走诊断而非 `snprintf` 静默截断；补
  `tests/resolve/` 超长版本回显用例。」
- **ADR-0043 D1/D4/D7**：闭包输出 `resolved=<alias> id=<id> version=<v> ...` 取清单/锁的版本真值，
  不得伪造结果；**ADR-0042 D1**：SemVer 解析器不设长度上限，超长预发布标识合法。
- **红线 §0.1**「不伪造结果」：截断后的版本被当作选定版本输出/写锁属静默造假。
- **用户 2026-12-25 指令**：「修复 bug」（针对 BUG-046）。

## 变更级别与理由

**L2**：跨 `depclosure` / `resolve` 两个 C 前端驱动层模块，改变超长版本的处理行为（由静默截断改为
显式诊断）；不改 CLI 契约、不改锁格式、不改不变量，故按「判不准取高一级」定为 L2。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/03-requirements.md（FR-29）、docs/01-charter.md（I-12）
- [x] docs/adr/0042-version-solving-semver-range.md、docs/adr/0043-dependency-closure.md
- [x] src/depclosure.c、src/resolve.c、src/resolve.h、src/semver.h、src/fetch.c
- [x] tests/resolve/test.ps1、tests/resolve/ 夹具

## 允许改动的文件（白名单）

- `src/depclosure.c`
- `src/resolve.c`
- `tests/resolve/**`（仅新增夹具与断言，保留原断言）
- `.ai/task-cards/TC-0145-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`、`.ai/sessions/**`

## 明确禁止

- 不得改 `matum.lock` v1 格式、锁/清单字段语义、排序规则；不得改 SemVer 比较/解析语义。
- 不得改自举前端、IR、后端；不得引入第三方依赖。
- 不得顺手改 `CL_ID_MAX` / `CL_KEY_MAX` / 路径缓冲等白名单外截断点（发现就记账）。
- 未获许可不得 `git commit` / `git push`。

## 实现要点

1. `src/depclosure.c`：`CL_VER_MAX` 128 → 1024（与 `CL_KEY_MAX` 同量级，覆盖文件系统目录名上限与
   长预发布标识）；新增 `cl_copy_version()` 检长拷贝，超限经 `diag_error` 报
   `version string for '<id>' is too long (<n> bytes, limit <cap-1> bytes)` 并返回 0。
2. 所有版本入口改用检长拷贝：registry 精确版本直通分支、`cl_handle_path` 的清单版本、
   `cl_handle_git` 的 `spec.rev` / 锁版本 / 清单版本；`pkg_dir` 拼接后检查截断并报
   `package path for '<id>' is too long`。
3. `src/resolve.c`：新增 `write_version_out()`，锁优先与无锁求解两条 `out_version` 写入路径
   超限时 `diag_error` 同样文案并返回 0，不再静默 `snprintf` 截断。

## 测试计划（先于实现填写）

- `tests/resolve/bug046_long_lock_version.{toml,lock}`：308 字节锁版本（`1.0.0-0a` + 300 个 `0`，原 BUG-046 复现形态）经
  `--resolve --lock` 必须 308 字节完整回显。
- `tests/resolve/bug046_overlong_lock_version.{toml,lock}`：1108 字节锁版本（> 1023）必须
  `compile_error` 报 `version string for 'acme.json' is too long`。
- `tests/resolve/bug046_long_manifest_root.toml` + `bug046_longver_pkg/matum.toml`：path 依赖清单
  版本 1108 字节（> 1023）必须 `compile_error` 报同名诊断（锚在包清单版本行）。
- 红阶段：当前构建（`CL_VER_MAX=128`）下第 1 条 FAIL、第 2 条不报错 FAIL、第 3 条输出截断后
  版本错配诊断而非长度诊断 FAIL。

## 验收

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）：修复前构建跑 `.\test.ps1 -Category resolve -NoReport` → 32/35，`bug046_overlong_lock_version`、`bug046_long_manifest_version`、`bug046_long_lock_version` 三条 FAIL（回归用例实测截断为 127 字节）
- [x] 绿阶段：实现后 `.\test.ps1` 全绿（记录命令 + 通过数）：`\build.ps1 -SkipTest` 后 `\test.ps1 -Category resolve -NoReport` → resolve **35/35**；全量 609 总计 602 通过，7 条失败全在 `git` 套件（沙箱 `sh.exe` `0xC0000022`，见偏离项）
- [ ] `.\\verify.ps1` 通过：**未全绿** —— 文档三项 0 error、构建成功、602/609 通过；仅 `git` 7 条环境性失败（同基线，与本卡无关），exit 1
- [x] 受控文档已 `--bump` 且本卡只升一轮：本卡未改任何受控文档（无正文变化，无需升版；`check_docs` / `doc_version --check` 0 error）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选（verify 例外见上）

## 需要同步的文档

- [x] `.ai/bug-log.md`（BUG-046 → Fixed）
- [x] `.ai/task-cards/README.md`（TC-0145 登记 → Done）

## 实际改动 / 偏离项（完成后填写）

1. `src/depclosure.c`
   - `CL_VER_MAX` 128 → 1024（与 `CL_KEY_MAX` 同量级），附 BUG-046 注释。
   - 新增 `cl_copy_version(dst, cap, src, label, path, line)`：超限 `diag_error` 报
     `version string for '<label>' is too long (<n> bytes, limit <cap-1> bytes)` 并返回 0。
   - 版本入口全部换用检长拷贝：registry 精确版本直通分支（锚 origin）、`cl_handle_path`
     清单版本（锚包清单版本行）、`cl_handle_git` 的 `spec.rev` / 锁版本 / 清单版本。
   - registry `pkg_dir` 拼接改用 `snprintf` 返回值检长，超限报
     `package path for '<id>' is too long`（避免长版本把截断转移到路径上）。
2. `src/resolve.c`
   - 新增 `write_version_out()`；锁优先写 `out_version`（原 L334）与无锁选定写
     `out_version`（原 L403）均改检长，超限同一文案诊断并返回 0。
3. 测试夹具/用例（`tests/resolve/`，只增不改原断言）
   - `bug046_long_lock_version.{toml,lock}`：308 字节锁版本 `1.0.0-0a` + 300 个 `0`，
     `--resolve --lock` 完整回显（`$longLockVer` 变量生成期望）。
   - `bug046_overlong_lock_version.{toml,lock}`：1108 字节锁版本 → `compile_error`
     断言 `tests/resolve/bug046_overlong_lock_version.toml:5: error: version string for 'acme.json' is too long (1108 bytes, limit 1023 bytes)`。
   - `bug046_long_manifest_root.toml` + `bug046_longver_pkg/matum.toml`：path 依赖清单
     1108 字节版本 → `compile_error` 断言 `tests/resolve/bug046_longver_pkg/matum.toml:4: error: version string for 'acme.longver' is too long (1108 bytes, limit 1023 bytes)`。
4. 偏离/局限
   - **`verify.ps1` 未达全绿**：`git` 套件 7 条在沙箱内以 `sh.exe: *** fatal error - NtCreateDirectoryObject(...): 0xC0000022` 失败（单独复测 `.\test.ps1 -Category git -NoReport` 也复现 1/8；修复前基线同样 573→580/580 时期曾记录同现象）。本卡只改 `depclosure.c`/`resolve.c`，未触 git/fetch 路径；属环境限制，如实记录不勾验证项。
   - 版本上限固定为 **1023 字节**（`CL_VER_MAX=1024`）：来自锁/清单解析器接受任意长度输入，无法用无界缓冲；超限按 BUG-046 修法走诊断而非静默截断。若未来需要 >1023 字节版本，需要 ADR 修订缓冲契约或改动态分配。
   - 同源但仍未修的固定缓冲：`CL_ID_MAX 256`、`CL_KEY_MAX 1024`（`src_key`/`lock_source`/`key` 等）与 `fetch.c` 的目录/路径拼接截断；不在本卡白名单，未动。
