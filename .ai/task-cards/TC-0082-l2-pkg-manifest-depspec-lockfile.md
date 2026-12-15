---
card_id: TC-0082
title: L2 自举编译器移植 manifest、depspec 与 lockfile 解析校验
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [T-16, T-17]
related_adr: [ADR-0018, ADR-0019]
related_task: [T-17]
---

# TC-0082 L2 自举编译器移植 manifest、depspec 与 lockfile 解析校验

## 目标
在 `compiler/`（L2 多模块自举编译器）中新增 `pkg_meta` 模块并接入 `driver`，实现与 C 前端完全一致的 `--manifest`（独立校验与输出）、`--check-specs`（依赖 spec 语法校验）与 `--lock`（`matum.lock` v1 解析校验），使 `l2_stage3.exe` 通过 `manifest`（15/15）、`depspec`（24/24）、`lockfile`（17/17）全部用例，同时保持 L2 自举固定点一致与既有测试零回归。

## 依据（原文引用）
- `ADR-0018`：`matum.toml` 受限 TOML 只读解析、字段/标识符/包 ID/SemVer 校验与规范输出契约（`name=`/`id=`/`version=`/`deps=`）。
- `ADR-0019`：`matum.lock` v1 只读解析与 `depspec` 三型（`path:`、`registry:`、`git:`）语法校验。
- `T-17`：用现代 Matum 重写并自举取代 C 版 `matumc`，补齐外围模块对齐。

## 变更级别与理由
L2：新增 `compiler/src/pkg_meta.mtm` 模块并修改 `compiler/matum.toml`、`compiler/src/main.mtm`、`bootstrap.ps1` 与 `tests/compiler_pkg/test.ps1`。

## 加载的上下文
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `documents/plan/status.md`
- [x] `src/manifest.h` / `src/manifest.c`
- [x] `src/depspec.c`
- [x] `src/lockfile.h` / `src/lockfile.c`
- [x] `src/main.c`
- [x] `compiler/src/main.mtm`

## 允许改动的文件（白名单）
- `compiler/src/pkg_meta.mtm`（新建）
- `compiler/matum.toml`
- `compiler/src/main.mtm`
- `bootstrap.ps1`
- `tests/compiler_pkg/test.ps1`
- `documents/plan/status.md`

## 明确禁止
- 不得修改 `src/` 下 C 版编译器代码或 `tests/manifest/`、`tests/depspec/`、`tests/lockfile/` 测试期望。
- 不得破坏 `compiler/` 自举固定点（`l2_stage2` 与 `l2_stage3` 各模块 `.asm` 必须逐字节一致）。

## 实现要点
1. 在 `compiler/src/pkg_meta.mtm` 实现 `Manifest`、`DepSpec`、`LockFile` 数据结构与全部校验逻辑，对齐 C 版诊断文案（`file:line: error: ...`）与 stdout 规范输出。
2. 在 `compiler/src/main.mtm` 新增 `--check-specs` 与 `--lock <file>` 参数解析及单独 `--manifest`（无源文件时）校验输出分支，同时保留 `--manifest <file> -o <exe>` 驱动构建分支。
3. 在 `compiler/matum.toml` 登记 `pkg_meta` 模块，并更新 `bootstrap.ps1` 与 `tests/compiler_pkg/test.ps1` 中对 L2 模块数的遍历。

## 测试计划（先于实现填写）
- 红阶段基线（已实测 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport`）：
  - `manifest`: 1/15（14 failed）
  - `depspec`: 0/24（24 failed）
  - `lockfile`: 0/17（17 failed）
- 绿阶段目标：
  - `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致
  - `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category manifest` 15/15
  - `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category depspec` 24/24
  - `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category lockfile` 17/17
  - `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category compiler_pkg` 17/17

## 验收
- [ ] 红阶段：基线已记录
- [ ] 绿阶段：`manifest` 15/15、`depspec` 24/24、`lockfile` 17/17、`compiler_pkg` 17/17
- [ ] L2 自举固定点一致
- [ ] `.\verify.ps1 -DocsOnly` 通过

## 实际改动 / 偏离项（完成后填写）
- 新增 `compiler/src/pkg_meta.mtm`（实现 `Manifest`/`DepSpec`/`LockFile` 解析、校验与输出），并在 `compiler/matum.toml` 登记为 `pkg_meta` 模块（共 9 模块）。
- 更新 `compiler/src/main.mtm` 支持 `--manifest`（独立校验打印与多模块驱动共存）、`--check-specs`、`--lock <file>`。
- 更新 `bootstrap.ps1`（动态检测 L2 模块数）与 `tests/compiler_pkg/test.ps1`（9 模块固定点）。
- 实测：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 9 模块固定点一致；`manifest` 15/15、`depspec` 24/24、`lockfile` 17/17、`compiler_pkg` 17/17 全绿。
