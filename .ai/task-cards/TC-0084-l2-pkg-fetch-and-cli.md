---
card_id: TC-0084
title: L2 自举编译器移植 fetch (path/registry/git) 与 CLI 收尾
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [T-16, T-17]
related_adr: [ADR-0020]
related_task: [T-17]
---

# TC-0084 L2 自举编译器移植 fetch (path/registry/git) 与 CLI 收尾

## 目标
在 `compiler/` 中新增 `pkg_fetch` 模块并接入 `driver`，实现 `--fetch`（`path:`、`registry:`、`git:`）、`--registry <dir>`、`MATUM_REGISTRY` 与 `--config` `registry_root` 解析，以及 `--help`/`-h`、`--verbose` 等 CLI 参数对齐，使 `l2_stage3.exe` 通过 `fetch`（10/10）、`registry`（12/12）、`git`（8/8）全部用例，同时保持 L2 自举固定点一致与既有测试零回归。

## 依据（原文引用）
- `ADR-0020` D1~D5：`path:` 原地摘要、`registry:` 本地镜像复制 + `.matum/deps/<key>/` 原子落盘、`git:` 外部 `git.exe` 无浅克隆获取 + `rev-parse` + `checkout` + `SOURCE` 缓存命中、锁校验与摘要复算。
- `T-17`：用现代 Matum 重写并自举取代 C 版 `matumc`。

## 变更级别与理由
L2：新增 `compiler/src/pkg_fetch.mtm` 模块并修改 `compiler/matum.toml`、`compiler/src/pkg_meta.mtm`、`compiler/src/main.mtm`、`tests/compiler_pkg/test.ps1`。

## 加载的上下文
- [x] `AGENTS.md`
- [x] `src/fetch.c`
- [x] `src/platform/windows/platform_win.c`
- [x] `src/main.c`

## 允许改动的文件（白名单）
- `compiler/src/pkg_fetch.mtm`（新建）
- `compiler/src/pkg_meta.mtm`
- `compiler/src/main.mtm`
- `compiler/matum.toml`
- `tests/compiler_pkg/test.ps1`
- `documents/plan/status.md`

## 明确禁止
- 不得修改 `src/` 下 C 版编译器代码或 `tests/fetch/`、`tests/registry/`、`tests/git/` 测试期望。
- 不得破坏 `compiler/` 自举固定点。

## 实现要点
1. 在 `compiler/src/pkg_fetch.mtm` 实现 Win32 文件/目录树原语（`mkdir_p`、`copy_tree`、`remove_tree`、`find_git`、`run_capture`）以及 `fetch_deps`（`path:`、`registry:`、`git:` 三分支 + `tmp-<pid>` → `MoveFileA` 重试原子落盘 + `SOURCE` 读写）。
2. 在 `compiler/src/main.mtm` 新增 `--fetch`、`--registry <dir>`、`--help`/`-h`、`--verbose` 及 `--config` `registry_root` 读取，按 ADR-0020 D6 顺序执行（`manifest → check-specs → verify-lock → fetch`）。

## 测试计划（先于实现填写）
- 红阶段基线（已实测 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport`）：
  - `fetch`: 0/10（10 failed）
  - `registry`: 0/12（12 failed）
  - `git`: 0/8（8 failed）
- 绿阶段目标：
  - `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致
  - `fetch` 10/10、`registry` 12/12、`git` 8/8、`compiler_pkg` 17/17

## 验收
- [ ] 红阶段：基线已记录
- [ ] 绿阶段：`fetch` 10/10、`registry` 12/12、`git` 8/8、`compiler_pkg` 17/17
- [ ] L2 自举固定点一致

## 实际改动 / 偏离项（完成后填写）
- 新增 `compiler/src/pkg_fetch.mtm`（实现 Win32 文件/目录树原语、`CreateProcessA` 管道捕获、`fetch_deps` 三分支与原子落盘），并在 `compiler/matum.toml` 登记为 `pkg_fetch` 模块（共 11 模块）。
- 更新 `compiler/src/pkg_meta.mtm`（导出 `pm_strchr`/`pm_read_file`）、`compiler/src/main.mtm`（支持 `--fetch`/`--registry`/`--help`/`-h`/`--verbose` 及 `--config` `registry_root` 读取）、`tests/compiler_pkg/test.ps1`。
- 实测：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 11 模块固定点一致；`fetch` 10/10、`registry` 12/12、`git` 8/8、`compiler_pkg` 17/17 全绿。
