---
card_id: TC-0083
title: L2 自举编译器移植 sha256、checksum 与 depverify
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [T-16, T-17]
related_adr: [ADR-0019]
related_task: [T-17]
---

# TC-0083 L2 自举编译器移植 sha256、checksum 与 depverify

## 目标
在 `compiler/` 中新增 `pkg_verify` 模块并接入 `driver`，实现 FIPS 180-4 `sha256`、源文件树规范化摘要（`--checksum <dir>`）以及清单与锁文件一致性校验（`--verify-lock <lock>`），使 `l2_stage3.exe` 通过 `checksum`（6/6）与 `depverify`（9/9）全部用例，同时保持 L2 自举固定点一致与既有测试零回归。

## 依据（原文引用）
- `ADR-0019` D3/D4：源树规范化 SHA-256 摘要口径（排除 `.` 段与 `matum.lock`、禁止符号链接）与清单/锁一致性校验（缺条目、多余条目、重复 source、版本不匹配）。
- `T-17`：用现代 Matum 重写并自举取代 C 版 `matumc`。

## 变更级别与理由
L2：新增 `compiler/src/pkg_verify.mtm` 模块并修改 `compiler/matum.toml`、`compiler/src/pkg_meta.mtm`（导出 helper）、`compiler/src/main.mtm`、`tests/compiler_pkg/test.ps1`。

## 加载的上下文
- [x] `AGENTS.md`
- [x] `src/sha256.c`
- [x] `src/checksum.c`
- [x] `src/depverify.c`
- [x] `src/main.c`

## 允许改动的文件（白名单）
- `compiler/src/pkg_verify.mtm`（新建）
- `compiler/src/pkg_meta.mtm`
- `compiler/src/main.mtm`
- `compiler/matum.toml`
- `tests/compiler_pkg/test.ps1`
- `documents/plan/status.md`

## 明确禁止
- 不得修改 `src/` 下 C 版编译器代码或 `tests/checksum/`、`tests/depverify/` 测试期望。
- 不得破坏 `compiler/` 自举固定点。

## 实现要点
1. 在 `compiler/src/pkg_meta.mtm` 导出 `pm_write_lit`/`pm_write_cstr`/`pm_write_int`/`pm_diag_1`/`pm_diag_q1`/`pm_diag_q2`/`dep_at`/`lock_pkg_at`/`depspec_source_key`。
2. 在 `compiler/src/pkg_verify.mtm` 实现 `sha256`（`u32`/`u64` 位运算）、`checksum_tree`（`GetFileAttributesA`/`FindFirstFileA`/`FindNextFileA`/`FindClose` 遍历 + `CreateFileA`/`ReadFile` 二进制读入 + 排序与双层 SHA-256）以及 `depverify_check`。
3. 在 `compiler/src/main.mtm` 新增 `--checksum <dir>` 与 `--verify-lock <file>` 分支，补齐 `--verify-lock requires --manifest <file>` 诊断。

## 测试计划（先于实现填写）
- 红阶段基线（已实测 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport`）：
  - `checksum`: 0/6（6 failed）
  - `depverify`: 0/9（9 failed）
- 绿阶段目标：
  - `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致
  - `checksum` 6/6、`depverify` 9/9、`compiler_pkg` 17/17

## 验收
- [ ] 红阶段：基线已记录
- [ ] 绿阶段：`checksum` 6/6、`depverify` 9/9、`compiler_pkg` 17/17
- [ ] L2 自举固定点一致

## 实际改动 / 偏离项（完成后填写）
- 新增 `compiler/src/pkg_verify.mtm`（实现 `sha256`、`checksum_tree`、`depverify_check`），并在 `compiler/matum.toml` 登记为 `pkg_verify` 模块（共 10 模块）。
- 更新 `compiler/src/pkg_meta.mtm` 导出辅助函数与 `depspec_source_key`，更新 `compiler/src/main.mtm` 支持 `--checksum <dir>` 与 `--verify-lock <file>`，更新 `tests/compiler_pkg/test.ps1` 固定点列表。
- 实测：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 10 模块固定点一致；`checksum` 6/6、`depverify` 9/9、`compiler_pkg` 17/17 全绿。
