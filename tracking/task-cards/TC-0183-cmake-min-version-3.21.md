---
card_id: TC-0183
title: 统一 CMake 最低版本为 3.21 并将 CMakePresets.json 降到可解析的 schema v3
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [NFR-04]
related_adr: [ADR-0002]
related_task: []
---

# TC-0183 统一 CMake 最低版本为 3.21 并将 CMakePresets.json 降到可解析的 schema v3

## 目标

把仓库的 CMake 最低版本统一为 **3.21**，并把 `CMakePresets.json` 的 schema `version` 从当前无法被本机 CMake 3.21.4 解析的 `6` 降为 `3`（`cmakeMinimumRequired` 同步 3.21.0）。目标是在 CMake 3.21.x 上 `cmake --list-presets`、`cmake --preset debug` 与 `python3 tools/build.py` 都能直接工作，且文档/提示中的最低版本口径与配置一致。

> 背景：此前该改动未经任务卡直接提交（提交 `ff42930`），已按用户指示从 `master` 撤回（未推送，历史已重写为 `7a0e8a7`）；本卡为重新实施的正规流程授权与方案记录。

## 依据（原文引用）

- NFR-04 验收标准：「`.\build.ps1` 与 `.\build.ps1 -Release` 均可成功」（对应现仓 `python3 tools/build.py` 与 `python3 tools/build.py -c release`）。
- 设计/运维依据：`docs/04-tech-selection.md` §2/§3（CMake 版本表）、`docs/09-operations.md` §1（环境要求）、`docs/getting-started.md`（必备工具）、`tools/doctor.py`（体检提示）。
- 决策依据：ADR-0002（宿主前端采用 C11 + CMake，零第三方依赖；Accepted）。本卡不改变该 ADR 的技术选型，只把文档中引用的 CMake 版本下限同步为 3.21。
- 现状事实：本机 CMake 3.21.4 对当前 `CMakePresets.json`（`"version": 6`）执行 `cmake --list-presets` 报 `CMake Error: Could not read presets ... Unrecognized "version" field`；schema v3 引入于 CMake 3.21，且本文件使用的字段（`configurePresets`/`buildPresets`/`hidden`/`inherits`/`generator`/`binaryDir`/`cacheVariables`）在 v3 中全部受支持。

## 变更级别与理由

**L2**：跨构建配置、工具脚本与多篇受控文档，改变开发者可见的构建工具最低版本（公开环境契约）；按「判不准取高一级」处理。引用既有 `Accepted` 的 ADR-0002 作为构建/工具链决策依据。

## 加载的上下文

- [x] `AGENTS.md`
- [x] `docs/01-charter.md`（不变量 I-08/I-10、红线）
- [x] `docs/04-tech-selection.md`（CMake 版本表）
- [x] `docs/09-operations.md` §1
- [x] `docs/process/task-card.md`、`docs/process/change-control.md`
- [x] `docs/adr/0002-host-frontend-c11-cmake.md`
- [x] `CMakeLists.txt`、`CMakePresets.json`、`tools/build.py`、`tools/doctor.py`

## 允许改动的文件（白名单）

- `CMakeLists.txt`
- `CMakePresets.json`
- `docs/04-tech-selection.md`
- `docs/09-operations.md`
- `docs/getting-started.md`
- `docs/zh-Hans/getting-started.md`
- `docs/adr/0002-host-frontend-c11-cmake.md`
- `tools/doctor.py`
- `.ai/task-cards/TC-0183-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/SESSION-20261227-11.md`、`.ai/sessions/INDEX.md`

## 明确禁止

- 不改 `src/**`、`compiler/**`、`tests/**` 的任何实现或断言；不改 `tools/build.py` 的路径与构建流程。
- 不修改 `tools/check_docs.py`（属此前 `7a0e8a7` 的另一提交）；不触碰既有的 `tests/scripts/banner.txt` 工作区改动。
- 不改受控文档的决策本身（ADR-0002 仍为 C11 + CMake + 零第三方依赖），只同步版本下限文字；不改任何不变量或门禁判定规则。
- 不引入新依赖、不新增预设方案；不删除既有 `debug`/`release` 预设与字段。
- 未获授权不执行 `git push`。

## 设计方案（五要素）

1. **改动点与文件**
   - `CMakeLists.txt`：第 1 行 `cmake_minimum_required(VERSION 3.16)` → `cmake_minimum_required(VERSION 3.21)`。
   - `CMakePresets.json`：顶层 `"version": 6` → `"version": 3`，`cmakeMinimumRequired.minor` `23` → `21`（`major: 3, patch: 0` 不变）；其余 preset 内容与字段保持不变。
   - `docs/04-tech-selection.md`：§2 评估矩阵「CMake ≥ 3.16」→「CMake ≥ 3.21」，§3 版本表「CMake | ≥ 3.16」→「≥ 3.21」；按规则 `--bump`。
   - `docs/09-operations.md`：§1 版本表「CMake | ≥ 3.16」→「≥ 3.21」；`--bump`。
   - `docs/getting-started.md` + `docs/zh-Hans/getting-started.md`：「CMake 3.16+」→「CMake 3.21+」；英文文档 `--bump`，中文镜像同步 `version`/`last_reviewed`。
   - `docs/adr/0002-host-frontend-c11-cmake.md`：约束/理由句中的「CMake ≥ 3.16」→「CMake ≥ 3.21」；`--bump`。
   - `tools/doctor.py`：CMake 缺失提示 `"Install CMake >= 3.16"` → `"Install CMake >= 3.21"`。
2. **技术取向**：最小改动直改版本常量与文档口径；不引入新变量/预设文件，不抽公共常量（仅一处配置源 `CMakeLists.txt` 与一个 preset 文件）。schema 回退到 v3 以匹配实际使用字段集合；保留 Ninja generator、`binaryDir` 与 `cacheVariables` 结构。
3. **兼容性与影响面**：
   - 正向：CMake 3.21.x（含本机 3.21.4）可直接解析 preset 并走 `tools/build.py`；Windows 侧 CMake 4.3.1 仍完全兼容 v3 与 min 3.21。
   - 影响面：仅构建入口要求与文档/提示文字；不改变编译器源码、生成物、测试用例与断言；`cmake --preset debug`/`release` 名称与产物目录不变。
   - 风险：旧于 3.21 的 CMake 将不再支持（按用户要求提升）；v3 与 v6 字段差异经逐项核对（所用字段均 v2/v3 支持）后用 `cmake --list-presets` + 构建实测确认。
4. **被否决方案与理由**：
   - **方案 B：把 `CMakePresets.json` 保留 `version: 6`，仅改 `cmakeMinimumRequired`**——本机 CMake 3.21.4 仍会在解析阶段报 `Unrecognized "version" field` 并拒绝整个文件，无法达到目标。
   - **方案 C：不改 CMake 最低版本，要求 macOS 开发者另装 CMake ≥ 3.25**——把环境门槛转嫁给每台开发机，且与用户明确要求「统一 3.21」不符，增加环境漂移风险。
   - **方案 D：为本机单独放一份 `CMakeUserPresets.json` 绕过**——不进入版本库、不能统一团队口径，且仍受 `CMakeLists.txt` 的 min 版本与 schema 解析门槛限制。
5. **验证方式与期望值来源**：
   - 红阶段（改前）：本机 `cmake --list-presets` 在 `CMakePresets.json` v6 上失败，报 `Unrecognized "version" field`（exit ≠ 0）；`python3 tools/build.py` 因 preset 解析失败退出非 0。
   - 绿阶段（改后）：`cmake --list-presets` 列出 `debug`/`release` 且 exit 0；`cmake --preset debug` 配置成功 exit 0；`python3 tools/build.py` 成功且产物 `build/debug/matumc` 可执行 `--help`；`python3 tools/build.py -c release` 成功。
   - 文档门禁：`python3 tools/check_docs.py`（0 error / 0 warning）、`python3 tools/doc_version.py --check`（0 error）；全仓 `grep -rn "3\.16" --exclude-dir=.git --exclude-dir=build` 无构建版本残留。
   - 未验证面（如实登记）：macOS 上 `python3 tools/verify.py` 的全量 C11 测试当前因平台层/运行时缺口无法全绿（已知问题，见 `docs/plan/macos-hosted-target-plan.md`），本卡只对配置解析、构建与文档门禁取证；待 Windows 宿主可执行时将补跑 `python3 tools/verify.py`（本卡不改测试与编译器行为，预期结果不变）。

## 测试计划（先于实现填写）

- 无新增测试用例（本卡不改语言/编译器行为，属构建配置与文档同步）；回归守卫为命令级红/绿证据：
  - 红：`cmake --list-presets`（v6）→ 失败；`python3 tools/build.py` → 失败。
  - 绿：`cmake --list-presets` → 列出 debug/release；`python3 tools/build.py` / `-c release` → 成功。
  - 门禁：`check_docs.py`、`doc_version.py --check` → 0 error；`grep -rn "3\.16"` 仅剩无或仅历史说明（目标：构建相关 0 处）。

## 验收

- [x] 红阶段：记录改前 `cmake --list-presets` / `build.py` 失败输出
- [x] 绿阶段：记录改后 `--list-presets`、`build.py`（debug/release）成功输出
- [x] `python3 tools/check_docs.py` 与 `python3 tools/doc_version.py --check` 通过
- [x] 受控文档已 `--bump`（本卡只升一轮），`zh-Hans` 镜像版本同步
- [x] `python3 tools/gen_ai_index.py` 已更新索引
- [x] 任务卡状态更新为 `Done` 并补「实际改动 / 偏离项」与提示音（done）
- [x] 未验证面已如实记录（`verify.py` 全量在 macOS 受限）

## 需要同步的文档

- [ ] `docs/04-tech-selection.md`、`docs/09-operations.md`、`docs/getting-started.md`、`docs/zh-Hans/getting-started.md`、`docs/adr/0002-host-frontend-c11-cmake.md`（本轮 bump 全部受控文档）
- [ ] `.ai/task-cards/INDEX.md`、`.ai/sessions/SESSION-20261227-11.md` 与 `.ai/sessions/INDEX.md`

## 实际改动 / 偏离项（完成后填写）

- **实际改动**：
  - `CMakeLists.txt`：`cmake_minimum_required(VERSION 3.16)` → `VERSION 3.21`。
  - `CMakePresets.json`：顶层 `version: 6` → `3`，`cmakeMinimumRequired` `3.23.0` → `3.21.0`；`debug`/`release` 预设及其字段未动。
  - `docs/04-tech-selection.md`（0.6→0.7）：评估矩阵与版本表两处 `CMake ≥ 3.16` → `CMake ≥ 3.21`。
  - `docs/09-operations.md`（0.18→0.19）：版本表 `≥ 3.16` → `≥ 3.21`。
  - `docs/getting-started.md`（0.1→0.2）与 `docs/zh-Hans/getting-started.md`：必备工具 `CMake 3.16+` → `3.21+`；中文镜像同步 `version: 0.2` / `last_reviewed: 2026-12-27`。
  - `docs/adr/0002-host-frontend-c11-cmake.md`（0.1→0.2）：正文 `CMake ≥ 3.16` → `≥ 3.21`（仅同步版本下限文字，决策本身未改）。
  - `tools/doctor.py`：缺失提示 `Install CMake >= 3.16` → `>= 3.21`。
- **红阶段证据（改前）**：`cmake --list-presets` → `CMake Error: Could not read presets from ...: Unrecognized "version" field`，exit 1；`python3 tools/build.py` → 同一报错，exit 1。
- **绿阶段证据（改后）**：
  - `cmake --list-presets` → 列出 `"debug"` / `"release"`，exit 0。
  - `python3 tools/build.py` → exit 0，`debug build finished in 0s: .../build/debug/matumc`；`python3 tools/build.py -c release` → exit 0，产物 `build/release/matumc`；`./build/debug/matumc --help` exit 0。
  - `python3 tools/check_docs.py` → `0 error / 0 warning`，exit 0；`python3 tools/doc_version.py --check` → `0 error（比对 105 份已纳入版本锁的文档）`，exit 0；`python3 tools/doctor.py` → 12 OK / 1 WARN / 0 FAIL，exit 0。
  - 全仓 `grep -rn "3\.16"`（排除 `.git`、`build`、`_test_tmp`、`.ai`、`.workbuddy`）→ 0 处残留。
- **偏离项**：无（白名单、方案与验收均按卡执行；实现过程中发现 `docs/04-tech-selection.md` 版本表一处 `| CMake | ≥ 3.16` 未含连续串 `CMake ≥ 3.16`，已在同一次文档改动内补齐，未额外升版）。
- **关联记录**：`7a0e8a7 fix(tools): ignore inline code spans in check_docs link scanning` 属此前未经卡的 L1 实现缺陷修复（非本卡白名单），本次仅补记 `BUG-074` 与交接说明，不回填为事前授权。
- **未验证面**：macOS 上 `python3 tools/verify.py` 全量 C11 测试因平台层/运行时缺口仍无法全绿（见 `docs/plan/macos-hosted-target-plan.md`），本卡未改 `src/**`/`tests/**`，不改变测试结果。
- **提示音**：done
