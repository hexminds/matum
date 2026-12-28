---
card_id: TC-0198
title: MAC-13 CI 增加 macOS x86_64 job 与文档同步
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-20, NFR-03]
related_adr: [ADR-0054]
related_task: [T-10, T-06]
---

# TC-0198 MAC-13 CI 增加 macOS x86_64 job 与文档同步

## 目标

在既有 `.github/workflows/ci.yml` 中增加 macOS x86_64（Intel）构建与全量验证 job，并按 `docs/process/change-control.md` 同步受控文档的技术选型、平台契约、操作手册、追踪矩阵与计划状态；同时按 `AGENTS.md` §12 记账并修正「当前无远端/无 CI」的过时文档口径。本卡不新开 ADR、不抢 MAC-14 的 `verify.py --bootstrap` 收口复验。

## 依据（原文引用）

- `docs/03-requirements.md` FR-20：「目标后端：Windows x64 使用 MASM/COFF64 与既有调用约定；Linux x86-64 C11 前端使用 Tatum 原生 `#` 方言，普通目标生成 Linux 可执行文件，`x64-freestanding` 生成 ELF64 relocatable object 并遵守 SysV AMD64 ABI。Linux ABI 覆盖标量、浮点、String 与至多 16 字节可分类聚合值；较大/不可分类聚合值按内存传递，extern struct 按值返回仍不支持。macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受：Tatum `macho64` + Darwin 运行时），按 `plan/macos-hosted-target-plan.md` 的 `MAC` 切片实施中，未落地前不宣称可用」
- `docs/03-requirements.md` NFR-03：「跨平台：Windows x64 与 Linux x86_64；Linux C11 后端使用 Tatum 原生语法及 SysV AMD64 ABI，stage0 使用 GCC；Linux L1/L2 自举使用 Tatum 原生语法；macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受），实施中、未落地前不宣称可用」
- `docs/adr/0054-macos-x86-64-hosted-target.md`（Accepted）决策 7：「**测试契约**：测试运行器/夹具引入宿主能力描述（`host_os`、`object_format`、`asm_syntax`、`obj_ext`、`exe_ext`、入口符号、Bochs 配置方言），断言按宿主选目标格式但保持原判定强度；禁止新增 `skip`；新增 Mach-O 冒烟用例；CI 增加 macOS x86_64 job。」
- `docs/plan/macos-hosted-target-plan.md` §4 MAC-13 行：「`.github/workflows/ci.yml` 增加 macOS x86_64 job（准备 Ninja/Tatum/构建/全量）；文档同步（`04-tech-selection`、`06-low-level-design`、`09-operations`、`07-traceability`、`plan/status`、`plan/roadmap` 引用）」；验收判据：「CI 配置可被解析；文档门禁双绿；所有新增/变更 ID 可追踪、无悬空引用」
- `docs/adr/0054-macos-x86-64-hosted-target.md` 决策 8：「**文档**：`03-requirements.md`（FR-20 / NFR-03 增加 macOS x86_64 hosted 目标口径，移去「不在范围」）、`01-charter.md` 范围/Non-goals、`04-tech-selection.md`、`06-low-level-design.md`（平台契约、入口与系统调用抽象）、`09-operations.md` 支持矩阵与已知坑、`07-traceability.md`、`plan/status.md`、`plan/risks.md` 同步升版。」

## 发现的不一致（按 AGENTS.md §12 判定与记账）

- **现象**：`docs/09-operations.md` §5 写「当前无远端仓库、无 CI、无安装包」「启用 CI 的触发条件（满足任一即需新增 ADR）：出现远端仓库 / 出现第二名提交者 / 首次对外发布」；`docs/04-tech-selection.md` §5 写「CI 服务与远端（GitHub Actions 等） | 当前仓库无远端；引入后需同步 `09-operations.md` 与 ADR」；`docs/plan/roadmap.md` T-10 写「需 ADR；触发条件见 `09-operations.md` §5 | — | 未启动」。
- **事实**：`origin` 为 `https://github.com/hexminds/matum`；`.github/workflows/ci.yml` 已由 `9053079` 落地（`docs-and-governance` + `build-windows` + `build-linux`）；`docs/09-operations.md` §2 平台表第 21 行仍写「夹具平台化与 L2 固定点尚未打通」，与 MAC-11/MAC-12 已收口不符。
- **判定**：文档写错（过时口径），非代码违反不变量；CI 增加 macOS job 已由 Accepted 的 ADR-0054 决策 7 授权。按 §12 第 2 步记账 `BUG-082`，按第 3 步以 L0/L1 直接修文档 + 升版（在本卡白名单内），不新开 ADR、不扩大到既有三 job 的判定口径。

## 变更级别与理由

**L1**：按 `docs/plan/macos-hosted-target-plan.md` §4 MAC-13 定级。仅新增 CI job 与同步受控文档；不改编译器实现、CLI、IR、门禁判定口径或测试断言，公开契约不变；实施依据为已 Accepted 的 ADR-0054 决策 7/8。历史「启用 CI 需 ADR」条款的过时问题按 §12 作为文档纠偏处理并记账，不构成本卡新增 ADR 义务。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/00-index.md
- [x] docs/01-charter.md（经 ADR-0054 与 FR-20 核对，无需改动）
- [x] docs/03-requirements.md（FR-20 / NFR-03）
- [x] docs/04-tech-selection.md（§5）
- [x] docs/06-low-level-design.md（§7）
- [x] docs/07-traceability.md（FR-20 / NFR-03 行）
- [x] docs/09-operations.md（§2 / §5）
- [x] docs/adr/0054-macos-x86-64-hosted-target.md
- [x] docs/plan/macos-hosted-target-plan.md（§4 MAC-13、§5 P4）
- [x] docs/plan/roadmap.md（T-10 行）
- [x] docs/plan/status.md
- [x] docs/process/change-control.md
- [x] docs/process/task-card.md
- [x] docs/process/definition-of-ready.md、docs/process/tdd-policy.md
- [x] .github/workflows/ci.yml、tools/env_config.py、tools/build.py、tools/verify.py

## 允许改动的文件（白名单）

- `.github/workflows/ci.yml`
- `docs/04-tech-selection.md`（+0.1）
- `docs/06-low-level-design.md`（+0.1）
- `docs/07-traceability.md`（+0.1）
- `docs/09-operations.md`（+0.1）
- `docs/plan/status.md`（+0.1）
- `docs/plan/roadmap.md`（+0.1）
- `.ai/bug-log.md`（新增 BUG-082 及汇总行）
- `.ai/task-cards/TC-0198-mac13-ci-macos-job-and-docs.md`
- `.ai/sessions/SESSION-20261228-10.md`（及 `gen_ai_index.py` 重建的两个 INDEX.md）
- `docs/site/`（由 `gen_docs_site.py` 再生的生成物）

## 明确禁止

- 不得改动既有 `docs-and-governance` / `build-windows` / `build-linux` 三个 job 的步骤与判定口径。
- 不得修改 `src/`、`compiler/`、`tests/`、`tools/` 下任何代码，不得削弱或跳过任何测试断言。
- 不得新增 ADR 或修改 `docs/01-charter.md`、`docs/03-requirements.md`、ADR-0054 正文。
- 不得在文档中写会过期的运行数字（用例数、耗时、通过率）；实测数字仅可写入 `docs/plan/status.md`。
- 不得 `git commit` / `git push` / 建分支（版本控制写操作须用户单独授权）。
- 不得编辑 `tatum` 等兄弟仓（红线 11）；CI 中只做只读 checkout 与构建。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `.github/workflows/ci.yml`：新增 `build-macos` job（`runs-on: macos-15-intel`），步骤为 checkout `matum` 到 `matum/`、checkout `hexminds/tatum` 到 `tatum/`（形成与本机一致的兄弟仓布局）、setup-python `3.13`、`brew install ninja nasm bochs`（令 `rom8086`/`x64_os` 在 CI 真实执行而非因缺外部工具跳过；Homebrew bochs 3.1 有 Intel Sonoma bottle 且 `bochs_caps.py` 已支持 3.1 方言）、`python tools/build.py -c release`（在 `tatum/` 目录）、`python tools/build.py -c both` 与 `python tools/verify.py`（在 `matum/` 目录），通过 `MATUM_TATUM`/`MATUM_TATUM_LINK` 显式指向 `tatum/build/release/bin/{tatum,tatum-link}`。
   - `docs/04-tech-selection.md` §5：把「当前仓库无远端；引入后需同步 09-operations.md 与 ADR」改为既有远端与 GitHub Actions 现状，并注明 macOS job 依据 ADR-0054 决策 7、零新增第三方依赖（runner 预装 CMake/Ninja/Clang，Python 3.13）。
   - `docs/06-low-level-design.md` §7：新增 macOS x86_64 hosted 平台契约摘要（宿主默认 `tatum --syntax=tatum -f macho64` + `tatum-link`、Darwin 入口/系统调用约定与 `stdio_darwin.mtm`、Win32 surface 垫片、L2 `--target=darwin-x64` 与宿主默认、assert 不新增 skip），依据 ADR-0054 决策 3/4/5/6/7，不新增 CLI 契约。
   - `docs/09-operations.md` §2 平台表第 21 行与 §5：更新 macOS 实施进度口径（夹具平台化与 L2 固定点已收口，待 CI macOS job 与 `verify.py --bootstrap` 收口复验）；修正「无远端、无 CI」为实际远端与 CI 配置，并说明启用 CI 的 ADR 口径由 ADR-0054 决策 7 覆盖。
   - `docs/07-traceability.md`：FR-20 与 NFR-03 行补 `CI` 与 `.github/workflows/ci.yml` / `tests/hosted_smoke` 的映射，维持「实施中，未落地前不宣称可用」状态。
   - `docs/plan/status.md`：新增 MAC-13 实测快照与 CI 配置/未验证面说明（不写会过期的运行数字于其他文档）。
   - `docs/plan/roadmap.md`：T-10 行从「未启动」改为与既有 CI 及 MAC-13 一致的口径（去掉指向已过时 `09-operations.md` §5 触发条件的引用）。
   - `.ai/bug-log.md`：新增 `BUG-082`（文档「无远端/无 CI」与既有 CI/远端不一致）与汇总行。
2. **技术取向**：沿用仓库既有纯 Python 驱动（`tools/build.py`、`tools/verify.py`）与外部 Tatum 工具链（`I-04`），CI 只做「准备依赖 → 调用现有入口」，不新增测试编排或门禁判定代码。`MATUM_TATUM` / `MATUM_TATUM_LINK` 经 `tools/env_config.py` 的 `resolve_tatum` / `resolve_tatum_link` 最高优先级环境变量注入；产物名与中间文件由平台层管理（`ADR-0052`）。runner 标签 `macos-15-intel` 取自 GitHub 官方 runner 文档（Intel x86_64 标签；`macos-latest` 为 arm64，不可用）。
3. **兼容性与影响面**：既有三 job 字节不变；`src/` `compiler/` `tests/` `tools/` 零改动，编译器产物与 12 模块固定点不受影响；macOS 正式支持口径仍为「实施中」（FR-20/NFR-03 不变）；本卡不跑 `verify.py --bootstrap`，留给 MAC-14。CI 在 `macos-15-intel` 上的真实执行无法在本机 macOS 11.7.11 复现，云端首次运行可能暴露 runner 环境差异（Python 3.13 Intel wheel、Bochs 版本、代码签名策略），作为未验证面记录并由 MAC-14 复验。
4. **被否决方案与理由**：
   - **否决**：用 `macos-latest` 跑 macOS job。理由：`macos-latest` 为 arm64（M1），与 ADR-0054「首期只做 macOS x86_64」及 Mach-O x86_64 目标冲突，会引入未授权的 arm64 范围。
   - **否决**：在 CI 里下载预编译 tatum 二进制或新增第三方 CI 依赖/缓存服务。理由：违反 `04-tech-selection.md` §5 零第三方依赖与 `I-04` 复用外部工具链但不引入新依赖的约束；直接从 `hexminds/tatum` 只读 checkout 并 `python tools/build.py -c release` 可复现且改动面最小。
   - **否决**：在 CI 中追加 `skip` 或改写断言来适配 macOS 15 runner。理由：违反 ADR-0054 决策 7 与 `AGENTS.md` 红线 2。
5. **验证方式与期望值来源**：
   - 红→绿（CI 结构断言）：`ruby -ryaml -e 'd=YAML.safe_load(File.read(".github/workflows/ci.yml")); j=d.fetch("jobs").fetch("build-macos"); raise "bad runner" unless j["runs-on"]=="macos-15-intel"'`——当前 ci.yml 无该 job（红，KeyError）；加 job 后通过（绿）。期望值来源：`docs/plan/macos-hosted-target-plan.md` §4 MAC-13 与 GitHub 官方 runner 文档。
   - 文档门禁：`python3 tools/check_docs.py`、`python3 tools/doc_version.py --check`、`python3 tools/gen_ai_index.py --check`、`python3 tools/verify.py --docs-only`、`python3 tools/gen_docs_site.py`。期望值来源：`AGENTS.md` §8.4 与 `docs/process/change-control.md` §5。
   - 全量回归：`python3 tools/verify.py`（本机 macOS，验证文档/构建/C11 全量无回归）。期望值来源：`AGENTS.md` §13 与 MAC-12 基线（47 套件 0 FAIL）。
   - 未验证面（明示）：GitHub Actions `macos-15-intel` 云端实跑需 push 后由远端 CI 验证，本机命令无法覆盖；命令、原因与剩余风险写入 `docs/plan/status.md` 与 `SESSION-20261228-10.md`。

## 测试计划（先于实现填写）

- 新增 / 修改的用例：无新增 `tests/` 用例（本卡为 CI 与文档同步）；`tests/hosted_smoke/` 在 CI 的 `build-macos` job 内随 `python tools/verify.py` 自动执行。
- 红阶段命令与预期失败：`ruby -ryaml -e 'd=YAML.safe_load(File.read(".github/workflows/ci.yml")); d.fetch("jobs").fetch("build-macos")'` → `KeyError: 'build-macos'`（1 条失败）。
- 绿阶段命令与预期通过：同上命令 exit 0；`python3 tools/verify.py` → `VERIFY OK`。

## 验收

- [x] 红阶段：CI 结构断言失败（`ruby -ryaml -e '... d.fetch("jobs").fetch("build-macos")'` → `KeyError: "build-macos"`，exit 1）
- [x] 绿阶段：CI 结构断言通过（4 个 job、7 个 macOS 步骤）；`python3 tools/verify.py` → **VERIFY OK**（47 套件 760/0，Release Wall 134.3s）
- [x] 文档门禁双绿：`python3 tools/check_docs.py` 0 error、`python3 tools/doc_version.py --check` 0 error（106 份），`verify.py` 内置 `docs_site` 0 error、`gen_docs_site.py` 112 页面通过
- [x] `python3 tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `--bump` 且本卡只升一轮（6 篇各 +0.1）；BUG-082 已记账
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `docs/04-tech-selection.md` §5（+0.1）
- [ ] `docs/06-low-level-design.md` §7（+0.1）
- [ ] `docs/07-traceability.md` FR-20 / NFR-03（+0.1）
- [ ] `docs/09-operations.md` §2 / §5（+0.1）
- [ ] `docs/plan/status.md`（+0.1）
- [ ] `docs/plan/roadmap.md` T-10 行（+0.1）
- [ ] `.ai/bug-log.md`（BUG-082）
- [ ] `.ai/sessions/SESSION-20261228-10.md`

## 实际改动 / 偏离项（完成后填写）

- **改动文件**：`.github/workflows/ci.yml`（纯追加 `build-macos`）；`docs/04-tech-selection.md` 0.9、`docs/06-low-level-design.md` 0.65、`docs/07-traceability.md` 0.99、`docs/09-operations.md` 0.26、`docs/plan/status.md` 0.183、`docs/plan/roadmap.md` 0.66；`.ai/bug-log.md`（BUG-082）；本卡；`.ai/sessions/SESSION-20261228-10.md`；两个 `INDEX.md` 与 `docs/site/` 生成物。
- **红证据**：`ruby -ryaml` 取 `jobs.build-macos` → `KeyError: "build-macos"`（exit 1）。
- **绿证据**：CI 结构断言通过；`python3 tools/verify.py` → VERIFY OK（47 套件 760/0，Wall 134.3s；docs 门禁 0 error、索引一致、上下文预算 ok、docs_site 0 error）。
- **偏离项**：方案细化为 `brew install ninja nasm bochs`（原写「安装 Ninja，若未预装则 brew install」），依据 Homebrew bochs 3.1 Intel Sonoma bottle 与 `bochs_caps.py` 3.1 方言支持，使 `rom8086`/`x64_os` 在 CI 真实执行而非缺工具跳过；未新开 ADR（按 §12 判定为文档过时 + ADR-0054 已授权）。
- **未验证面**：GitHub `macos-15-intel` runner 云端实跑需 push 后验证；本机 macOS 11.7.11 仅完成结构解析与本地全量复验。已登记 `status.md` §2 与 `SESSION-20261228-10.md`。
- **提示音**：done。
