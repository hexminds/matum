---
title: 三仓统一架构、开发模式与工程治理基线（tatum / matum / atalanta）
doc_id: TRI_REPO_GOV
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 三仓统一架构、开发模式与工程治理基线（tatum / matum / atalanta）

> 本文档固化 `funnyddq` 于 2026-12-26 逐项拍板的 8 项跨仓治理策略，明确 `tatum`、`matum`、`atalanta` 三个紧密关联仓库的**统一工程底座**、**领域特色边界**、**分阶段落地清单**，以及拟发往 `tatum` 与 `atalanta` 的跨仓交接单草稿。
>
> **维护模式**：三仓独立维护、零外部仓库依赖、契约对齐；跨仓规范演进通过 `.ai/inbox/` 五段式交接单同步。

---

## 1. 三仓系统定位与依赖拓扑

三仓构成一条单向系统软件工具链栈：

```
tatum（底层汇编/链接/目标文件工具链）
  └──▶ matum（中层语言编译器/自举双前端/包管理）
         └──▶ atalanta（顶层 16→32→64 位引导链/Freestanding 内核/KEX 用户态 OS）
```

| 仓库 | 领域角色 | 主力实现语言 | 核心外部契约 |
| --- | --- | --- | --- |
| **`tatum`** | 汇编器、链接器、归档与反汇编器 | C11 + `.dat` 数据表 + Python 生成器 | Intel/NASM/MASM 语法兼容、COFF/ELF/Mach-O/OMF/bin 字节级正确性 |
| **`matum`** | 语言编译器、双前端自举（C11 L1 + Matum L2）、包管理 | C11（L1）+ Matum（L2） | 平台无关 IR、Win64/Linux/8086-ROM/x64-OS 后端、12 模块自举固定点、SemVer/lockfile |
| **`atalanta`** | 操作系统内核、引导链与用户态可执行格式 | Matum + Tatum 汇编 + 少量 Python 工具 | Bootloader→Kernel 寄存器/ABI 契约、Panic 格式、KEX 格式、镜像字节确定性 |

---

## 2. 已拍板的八项统一策略（总纲）

| # | 策略域 | 拍板决策 |
| --- | --- | --- |
| **S-01** | **文档语言与命名** | **存量不动，即日起双语增量对齐**：既有中文历史文档暂时保留不动；从 2026-12-26 起新增/双语文档采用中英文双文档，**英文文档为唯一事实源**（`docs/`），中文译文放 `docs/zh-Hans/` 镜像；中英文编号（`doc_id`/`adr_id`）统一以英文为准；**只修改中文镜像文档不用升级版本号**。 |
| **S-02** | **跨仓维护方式** | **三仓独立维护 + 契约对齐**：不建共享子模块仓，每仓保持单仓可独立克隆；公共规范演进经 `.ai/inbox/` 五段单同步。 |
| **S-03** | **开发者/AI 入口** | **纯 Python 一等入口**：彻底移除三仓根目录 `.ps1` / `.bat` / `.sh` 壳脚本，统一使用 `python tools/*.py`（`matum` 须先沉淀 `tools/bootstrap.py` 再移除根脚本）。 |
| **S-04** | **门禁脚本落位** | **统一收口到 `tools/`**：`check_docs.py`、`doc_version.py`、`gen_test_docs.py`、`gen_ai_index.py`、`check_context_budget.py` 全部放入 `tools/`，消除 `tests/` 与 `tools/` 混放。 |
| **S-05** | **AI 协作与门禁** | **三仓全套对齐高标准**：统一五要素设计前置、绿/黄/红三区权限、L0–L3 变更分级、`.ai/handoff-practices.md`、`.ai/*/INDEX.md`、上下文预算门禁与跨仓 `.ai/inbox/` 红线。 |
| **S-06** | **跨仓工具链联动** | **`doctor.py` 能力探针 + `env_config.py` 统一探测 + `.ai/inbox/` 闭环**：统一 `build/debug|release/bin` 输出布局，下游 `doctor.py` 对上游二进制做最小能力探针。 |
| **S-07** | **格式/提示音/CI** | **按语言务实对齐**：`tatum` 与 `matum`（C11 `src/`）共享 `.clang-format` + `tools/format.py`；三仓统一引入 `tools/notify.py` 与基础 `.github/workflows/ci.yml`。 |
| **S-08** | **推进方式** | **先定基线再分批落地**：先形成本基线文档与跨仓 inbox 草稿供审阅，确认后分阶段在三仓各自闭环实施。 |

### 2.1 生态定位：一套治理宪法 + 双技术栈 Profile（2026-12-26 定案）

结合 `hexminds/platform`（当前 `GOVERNANCE_VERSION = 0.16.0`，面向 B/S Web 仓的 Node 22+ 治理源）与本地系统软件三仓的客观差异，明确采用**双 Profile 架构，不新建第 4 个治理仓**：

1. **全生态统一层（治理宪法）**：B/S 与系统软件共享同一套工程纪律——`AGENTS.md` 入口、五要素设计前置、绿/黄/红三区权限、L0–L3 变更分级、任务卡/交接/缺陷台账/排障索引、受控文档 `+0.1` 修订锁、产品 SemVer + `CHANGELOG.md`、统一 `commit-msg` 格式、跨仓 `.ai/inbox/` 协议，以及「能机器判定的不靠自觉 / 跳过必须可见 `[SKIP]` / 零第三方运行时依赖」三原则。
2. **双实现 Profile**：
   - **B/S Profile（`hexminds/platform`，Node 22+）**：服务 `admin`、`identity`、`website`、`fourpillars` 等 B/S 仓，沿用 `governance.manifest.json` + vendored `.mjs` 分发。
   - **Native/Systems Profile（`tatum` / `matum` / `atalanta`，纯 Python 3 标准库）**：保持三仓零 Node 依赖、独立维护与 `tools/*.py` 同构契约。
3. **未来收口阈值**：仅当 Native/Python 系独立仓库增长至 **≥5～6 个** 时，再在 `platform` 仓内扩展 `profiles/python/` 子目录统一分发，仍不另建独立治理仓。

---

## 3. 统一工程底座（三仓强制一致）

### 3.1 统一 CLI 入口（`tools/*.py`）

三仓全部采用纯 Python 3 标准库工具链（Windows 自动经 `vswhere.exe` + `Launch-VsDevShell.ps1` 加载 MSVC，Linux 直接用系统工具链），禁止新增根目录 `.ps1` / `.bat` / `.sh` 壳脚本：

| 标准命令 | 统一职责 | 三仓通用参数 |
| --- | --- | --- |
| `python tools/doctor.py` | 只读环境体检 + 上游工具链能力探针 | `--json`、`--strict` |
| `python tools/build.py` | 跨平台构建（`CMakePresets.json`：`base` / `debug` / `release`） | `-c debug\|release\|both`、`--clean` |
| `python tools/verify.py` | **唯一交付判定入口**（退出码 `0` = 通过） | `--docs-only`（T0）、`--fast`（T2）、无参全量（T3）、各仓 T1/T4 扩展开关 |
| `python tools/setup_hooks.py` | 一次执行配置 `core.hooksPath` 并检查本机配置模板 | `--check` |
| `python tools/notify.py` | 阶段边界提示音（跨平台优雅降级） | `--type done\|attention\|fail`、`--dry-run` |

工具与路径解析统一经 `tools/env_config.py`，优先级固定为：
`CLI 显式参数 > 环境变量 > .<repo>.local.json > 兄弟目录自动探测（../<upstream>/build/release|debug/bin） > PATH`。

### 3.2 统一 AI 协作治理与 `.ai/` 目录

三仓 `AGENTS.md` 采用统一骨架（差异仅限于各仓宪法不变量、单一事实源表与验证矩阵）：

1. **硬性设计前置（五要素）**：黄区及以上任务卡写实现代码前，必须齐备：① 改动点与文件、② 技术取向、③ 兼容性与影响面、④ 至少一条被否决方案及理由、⑤ 验证方式与期望值来源。
2. **统一权限与变更分级**：🟢 绿区 / 🟡 黄区 / 🔴 红区 + L0 / L1 / L2 / L3，以及 12 篇同名 `docs/process/*.md` 流程规范。
3. **统一 `.ai/` 布局**：
   - `tracking/task-cards/` + 生成物 `INDEX.md`
   - `.ai/sessions/` + 生成物 `INDEX.md`
   - `tracking/bug-log.md`
   - `.ai/handoff-practices.md`（跨 AI 排障速查索引）
   - `.ai/inbox/`（跨仓五段式交接单：事实 → 依据 → 请求事项 → 验收建议 → 回执方式）
4. **统一跨仓红线**：本仓外一切仓只读，唯一写例外是在对方 `.ai/inbox/` 下新建交接单（只增不删、不改对方已有文件）；处理方闭环后删除来单。

### 3.3 统一 `pre-commit` 与门禁脚本落位

全部文档与协作门禁脚本收口至 `tools/`，由 `.githooks/pre-commit` 统一调用：

| 脚本 | 职责 | 适用仓库 |
| --- | --- | --- |
| `tools/check_docs.py` | 文档索引、frontmatter、交叉引用与架构规则校验 | 三仓 |
| `tools/doc_version.py --check` | 受控文档版本锁（实质改动恰好 `+0.1`，禁连升两级；豁免 `docs/zh-Hans/`） | 三仓 |
| `tools/gen_ai_index.py --check` | `tracking/task-cards/INDEX.md` 与 `.ai/sessions/INDEX.md` 同步校验 | 三仓 |
| `tools/check_context_budget.py` | AI 启动上下文预算门禁（防入口文档无限膨胀） | 三仓（`atalanta` 附加 `--boot`） |
| `tools/gen_test_docs.py --check` | 测试清单文档与套件注册一致性校验 | `tatum`、`atalanta`（`matum` 可按需接入） |
| `tools/format.py --check` | 暂存 C11 源码 `.clang-format` 增量校验 | `tatum`、`matum`（C11 `src/`） |

### 3.4 统一文档体系（英文事实源 + `zh-Hans` 镜像）

- `docs/` 根为**英文事实源**，主干文件采用无数字前缀命名（`index.md`、`charter.md`、`glossary.md`、`requirements.md`、`technology-selection.md`、`high-level-design.md`、`traceability.md`、`security-privacy.md`、`operations.md`、`testing.md`、`development-status.md`、`development-log.md` 等）。
- `docs/zh-Hans/` 为中文译文镜像，版本与英文事实源对齐，豁免独立升版检查。
- 新增的代码注释、ADR、任务卡、交接记录与 Git 提交信息统一采用英文。
- 仓库根 `README.md`（英文）与 `README.zh-Hans.md`（中文）为双语入口。

---

## 4. 必须保留的领域特色差异（防一刀切红线）

统一的是工程底座与协作契约；以下领域内核与验证手段由各仓独立守护，**禁止为追求表面一致而削弱**：

### 4.1 架构内核与宪法不变量

| 仓库 | 专属架构范式 | 不可妥协的专属不变量 |
| --- | --- | --- |
| **`tatum`** | 数据表驱动（`.dat` → Python 生成器 → C 表）+ 多语法前端 + 多目标格式 | 禁手改生成物；指令行序即语义；Win/Linux/macOS 同源码逐字节一致 |
| **`matum`** | 单向编译管线 + 平台无关 IR + **C11 (L1) / Matum (L2) 双前端自举** | `src/ir/` 零方言泄漏；stdout 纯净（自举通道）；12 模块自举固定点与双前端语义一致 |
| **`atalanta`** | 分层引导链 + 零第三方运行时 Freestanding 内核 + KEX 用户态 | Bootloader→Kernel ABI/寄存器契约；Panic 机器可读格式；重复构建镜像 SHA-256 逐字节一致 |

### 4.2 分层验证金字塔（`tools/verify.py` 的专属档位）

T0（`--docs-only`）、T2（`--fast`）、T3（默认全量）三仓命名与语义完全一致；T1（定向 TDD）与 T4（深度发布/架构门禁）保留各自领域特化：

| 档位 | `tatum` | `matum` | `atalanta` |
| --- | --- | --- | --- |
| **T0 `--docs-only`** | 文档/索引/预算门禁 | 文档/索引/预算/站点门禁 | 文档/索引/预算（含 `--boot`）门禁 |
| **T1 定向迭代** | `--only <ctest_regex>` + 生成物 `--check` | `--category <suite>`（单套件快测） | `--only <boot_round>`（单路 Bochs） |
| **T2 `--fast`** | 文档门禁 + Debug 核心 ctest | 文档门禁 + 跳过重型套件的并发回归 | 文档门禁 + 6 路核心 Bochs 冒烟 |
| **T3 默认全量** | 文档门禁 + Debug/Release ctest + `nasm_diff`/`iced-x86` 对拍 | 文档门禁 + C11 全量并发套件 | 文档门禁 + CTest + 全量并发 Bochs + Golden |
| **T4 深度门禁** | `--full-matrix`（多前端/大语料/跨平台核对） | `--bootstrap`（C11 全量 + L2 12 模块固定点 + L2 全量 0-Fail） | `--determinism`（T3 + 双次构建镜像 SHA-256 逐字节核对） |

---

## 5. 分阶段实施路线图

为避免一次性大爆炸重构打断主线功能开发，按 **Wave A → Wave B → Wave C → Wave D** 渐进落地：

### Wave A：入口与门禁底座对齐（✅ 三仓均已闭环）

- **`matum`**：已完成（`ffb8f39`），`tools/bootstrap.py`、`tools/verify.py` T0–T4、`tools/gen_ai_index.py`、`tools/check_context_budget.py`、`.ai/handoff-practices.md`、五要素设计前置、移除根部 `.ps1`/`.sh` 均已落地并通过 `--bootstrap` 全绿。
- **`tatum`**：已完成（`TC-430`，`707a7112` / `d07d32d5`，已回执）。
- **`atalanta`**：已完成（`TC-050`，`2be1293` / `07288d2` / `53ab962`，已回执）。

### Wave B：跨仓工具链协同闭环（✅ 三仓均已闭环）

- `tatum` 已重编 `build/release|debug/bin/tatum.exe`（含 `BUG-064` COFF64 修复）；`matum/tools/doctor.py` 实测 `14 OK, 0 WARN, 0 FAIL`；`atalanta/tools/doctor.py --strict` 新增 `tatum_capabilities` 与 `matumc_freestanding` 探针并实测 `12 ok, 0 warning, 0 failure`。

### Wave C：代码规范与 CI 对齐（✅ 已完成）

- **`matum`**：已完成（`9053079`），新增 `.clang-format`、`tools/format.py`、`pre-commit` 暂存 C11 增量校验与 `.github/workflows/ci.yml`。

### Wave D：`matum` 双语文档增量落地（✅ D1 已完成，D2 长期执行）

- **D1（已完成，`4276f18`）**：`tools/doc_version.py` 豁免 `docs/zh-Hans/`，`tools/check_docs.py` 新增 `check_zh_mirrors()` 校验编号统一与链接有效；`AGENTS.md`（v0.10）与 `docs/process/document-versioning.md`（v0.3）已同步。
- **D2（即日起长期执行）**：新增文档/ADR/设计规范一律以英文为 `docs/` 唯一事实源，中文镜像置 `docs/zh-Hans/`，编号以英文为准，只改中文镜像免升版；存量历史中文文档不动。

---

## 6. Wave E：三仓深度统一收口实施计划（直推三仓，标准全流程）

> 经 `funnyddq` 授权，Wave E 由单一协作者按 **每仓完整标准流程（建任务卡 + 五要素方案 → 实施 → `verify.py` 全绿 → 写交接记录 + 刷新索引 → 提交）** 依次在 `matum` → `tatum` → `atalanta` 三仓直接闭环落地，不再经 inbox 往返。

### 6.1 四大收口子项（E1～E4）

| 子项 | 统一目标 | `matum` 动作 | `tatum` 动作 | `atalanta` 动作 |
| --- | --- | --- | --- | --- |
| **E1 · Git 提交规范与 `commit-msg` 钩子** | 统一格式 `<type>(<scope>): <ANCHOR> <subject>`（英文，锚点置冒号后首位，无方括号），机器自动拦截 | 新增 `tools/check_commit_msg.py` 与 `.githooks/commit-msg`；同步 `AGENTS.md` §10 提交规范为英文与前置锚点 | 新增同构 `tools/check_commit_msg.py` 与 `.githooks/commit-msg` | 新增同构 `tools/check_commit_msg.py` 与 `.githooks/commit-msg` |
| **E2 · 代码 SemVer 与 `CHANGELOG.md`** | 明确区分「文档修订锁（`+0.1`）」与「代码 SemVer（`0.x.y` + Tag + `CHANGELOG.md`）」 | `CMakeLists.txt` 补 `project(matumc VERSION 0.1.0 LANGUAGES C)` 并注入 `MATUM_VERSION` 供 `matumc --version` 输出；新增 `CHANGELOG.md`；在 `docs/process/document-versioning.md` 写明双版本区分 | 新增 `CHANGELOG.md`（基于 `0.1.0`）；在 `docs/process/document-versioning.md` 同步双版本区分说明 | 新增 `CHANGELOG.md`（基于 `0.1.0`）；在 `docs/process/document-versioning.md` 同步双版本区分说明 |
| **E3 · 目录/状态快照/收件箱与探针流程** | 消除 `status.md` 体积爆炸、统一 `.ai/inbox/` 命名与占位、固化「上游修复 → 下游探针」流程 | 拆分 `docs/development-status.md` 历史至 `docs/development-log.md`（`status.md` 压至 ≤24 KB），`check_context_budget.py` 收紧 `status.md` 上限至 `24 KB` 并在 `pre-commit` 启用 `--boot`；删除 `.ai/inbox/` 2 份已读回执并补 `.gitkeep`；清理根部残留 `.matum_masm_*`/`.build_tmp` 并补 `.gitignore`；在 `docs/process/environment-reproducibility.md` 写入上游探针规范与 `YYYYMMDD-<from>-<topic>.md` 命名 | 在 `docs/process/environment-reproducibility.md` 同步上游探针与 `YYYYMMDD-<from>-<topic>.md` 收件箱命名规范 | 在 `docs/process/environment-reproducibility.md` 同步上游探针与 `YYYYMMDD-<from>-<topic>.md` 收件箱命名规范 |
| **E4 · 开源/治理根文件对齐** | 三仓对外根文件一致 | 补齐 `README.zh-Hans.md`、`SECURITY.md`、`CODE_OF_CONDUCT.md`、`SUPPORT.md`（保持简洁且英文/双语与另两仓同构） | 已齐备（仅核对无缺失） | 补齐 `README.zh-Hans.md`（与 `tatum` / `matum` 对齐） |

### 6.2 执行顺序与每仓可判定验收标准

按 **`matum`（批次 1）→ `tatum`（批次 2）→ `atalanta`（批次 3）** 串行闭环，每仓完成并全绿提交后再进入下一仓：

1. **批次 1（`matum`）**：
   - 新建任务卡 `tracking/task-cards/TC-0166-tri-repo-wave-e-alignment.md`（含五要素设计方案）。
   - 验收：`python tools/check_commit_msg.py --selftest` 退出码 `0`；`matumc --version` 输出含 `0.1.0`；`docs/development-status.md` ≤ `24 KB` 且 `python tools/check_context_budget.py --boot` 退出码 `0`；`python tools/verify.py` 全绿（`VERIFY OK`）；`.githooks/pre-commit` 与 `.githooks/commit-msg` 均在提交时通过。
2. **批次 2（`tatum`）**：
   - 新建任务卡 `tracking/task-cards/TC-431-tri-repo-wave-e-alignment.md`（英文，含五要素设计方案）。
   - 验收：`python tools/check_commit_msg.py --selftest` 退出码 `0`；`python tools/verify.py --docs-only` 与 `python tools/verify.py --fast` 全绿；`.githooks/pre-commit` 与 `.githooks/commit-msg` 均在提交时通过。
3. **批次 3（`atalanta`）**：
   - 新建任务卡 `tracking/task-cards/TC-051-tri-repo-wave-e-alignment.md`（英文，含五要素设计方案）。
   - 验收：`python tools/check_commit_msg.py --selftest` 退出码 `0`；`python tools/doctor.py --strict` 0 WARN / 0 FAIL；`python tools/verify.py --docs-only` 与 `python tools/verify.py --fast` 全绿；`.githooks/pre-commit` 与 `.githooks/commit-msg` 均在提交时通过。

---

## 附录 A：拟发往 `tatum` 的 `.ai/inbox/` 交接单草稿

> 建议目标路径：`../tatum/.ai/inbox/MATUM-TRI-REPO-GOVERNANCE-20261226.md`（待 `funnyddq` 审阅后投递）。

```markdown
# 跨仓交接单：三仓（tatum / matum / atalanta）工程治理底座统一对齐

## 1. 事实
owner（funnyddq）于 2026-12-26 拍板了 tatum / matum / atalanta 三仓统一架构、开发模式与工程治理的 8 项策略：
1. 三仓独立维护、契约对齐，不建共享子模块仓；
2. 命令行入口统一为 `python tools/*.py`，彻底移除根部 `.ps1`/`.bat`/`.sh` 壳脚本；
3. 门禁脚本（`check_docs.py`、`doc_version.py`、`gen_test_docs.py`、`gen_ai_index.py`、`check_context_budget.py`）统一收口到 `tools/`；
4. 三仓统一引入 `tools/verify.py`（T0 `--docs-only` / T1 `--only` / T2 `--fast` / T3 默认全量 / T4 扩展档位）与 `tools/notify.py`；
5. AI 协作高标准（五要素设计前置、绿/黄/红区、`handoff-practices.md`、`.ai/*/INDEX.md`、上下文预算、跨仓 inbox 红线）三仓拉齐；
6. `doctor.py` 上游能力探针 + `env_config.py` 统一兄弟仓探测。

## 2. 依据
- 基线文档：`matum/docs/plan/tri-repo-governance-baseline.md`（v0.1）
- 当前 `tatum` 仓库现状核查（2026-12-26）：
  - `tatum/tools/` 尚无 `verify.py`（验证入口仍在 `tools/build.py` 中）与 `notify.py`；
  - `tatum/tests/check_docs.py`、`tatum/tests/doc_version.py`、`tatum/tests/gen_test_docs.py` 位于 `tests/` 而非 `tools/`（见 `tatum/.githooks/pre-commit`）；
  - `tatum` 在英文事实源 + `zh-Hans` 镜像、`.clang-format`、`gen_ai_index.py`、`check_context_budget.py`、`handoff-practices.md` 上已作为三仓标杆。

## 3. 请求事项
请在 `tatum` 仓库按自身任务卡流程分批落地以下对齐项（保留 `tatum` 专属数据表驱动与 `nasm_diff`/`iced-x86` 对拍特色）：
1. 新增 `tools/verify.py`：提供与其他两仓一致的顶层开关 `--docs-only`（T0）、`--only <regex>`（T1）、`--fast`（T2）、无参默认全量（T3：含 Debug/Release ctest + 对拍），底层可委托 `tools/build.py` 与门禁脚本。
2. 将 `tests/check_docs.py`、`tests/doc_version.py`、`tests/gen_test_docs.py` 迁移至 `tools/`，并同步更新 `.githooks/pre-commit`、`.github/workflows/*` 及相关文档引用。
3. 引入轻量跨平台 `tools/notify.py`（`--type done|attention|fail` / `--dry-run`，参考 `matum/tools/notify.py`）。
4. 核对 `tools/env_config.py` 与 `.tatum.local.example.json` 字段约定，确保与 `matum` / `atalanta` 保持一致；另顺手确认 `build/release/bin/tatum.exe` 重新构建至包含 COFF64 长符号修复的最新提交（供 `matum/tools/doctor.py` 探针全绿）。

## 4. 验收建议
- `python tools/verify.py --docs-only` 返回退出码 `0`；
- `python tools/verify.py --fast` 与 `python tools/verify.py` 返回退出码 `0`；
- `.githooks/pre-commit` 全项指向 `tools/*.py` 且全绿；
- `python tools/notify.py --type done --dry-run` 返回退出码 `0`。

## 5. 回执方式
处理完成后请删除本交接单，并在 `matum/.ai/inbox/` 投递简短回执（含完成提交号与任何接口约定微调）。
```

---

## 附录 B：拟发往 `atalanta` 的 `.ai/inbox/` 交接单草稿

> 建议目标路径：`../atalanta/.ai/inbox/MATUM-TRI-REPO-GOVERNANCE-20261226.md`（待 `funnyddq` 审阅后投递）。

```markdown
# 跨仓交接单：三仓（tatum / matum / atalanta）工程治理底座统一对齐

## 1. 事实
owner（funnyddq）于 2026-12-26 拍板了 tatum / matum / atalanta 三仓统一架构、开发模式与工程治理的 8 项策略：
1. 三仓独立维护、契约对齐，不建共享子模块仓；
2. 命令行入口统一为 `python tools/*.py`，彻底移除根部 `.ps1`/`.bat`/`.sh` 壳脚本；
3. 门禁脚本（`check_docs.py`、`doc_version.py`、`gen_test_docs.py`、`gen_ai_index.py`、`check_context_budget.py`）统一收口到 `tools/`；
4. 三仓统一 `tools/verify.py`（T0–T4）、`tools/doctor.py`、`tools/env_config.py`、`tools/notify.py`；
5. AI 协作高标准三仓拉齐（含跨仓 `.ai/inbox/` 只读它仓红线）；
6. 下游 `doctor.py` 增加对上游工具链（`matumc` / `tatum`）的最小能力探针。

## 2. 依据
- 基线文档：`matum/docs/plan/tri-repo-governance-baseline.md`（v0.1）
- 当前 `atalanta` 仓库现状核查（2026-12-26）：
  - `atalanta/tools/verify.py`（T0–T4）与英文事实源 + `zh-Hans` 镜像已是三仓标杆；
  - 根目录仍保留 `run.bat`；
  - `atalanta/tests/check_docs.py`、`atalanta/tests/doc_version.py`、`atalanta/tests/gen_test_docs.py` 位于 `tests/` 而非 `tools/`（见 `atalanta/.githooks/pre-commit`）；
  - `atalanta/AGENTS.md` 尚未显式写入「不改它仓、跨仓需求走 `.ai/inbox/` 五段式交接单」红线；
  - `atalanta/tools/` 尚无 `notify.py`。

## 3. 请求事项
请在 `atalanta` 仓库按自身任务卡流程分批落地以下对齐项（保留 `atalanta` 专属 Bochs 并发启动链、`--boot` 预算与 `--determinism` 确定性门禁特色）：
1. 将 `tests/check_docs.py`、`tests/doc_version.py`、`tests/gen_test_docs.py` 迁移至 `tools/`，并同步更新 `.githooks/pre-commit`、`.github/workflows/ci.yml`、`tools/verify.py` 及相关文档引用。
2. 移除根目录 `run.bat`（若其交互启动功能仍需保留，请沉淀进 `tools/` 的 Python 脚本中）。
3. 在 `AGENTS.md` 补齐跨仓只读与 `.ai/inbox/` 五段式交接单红线（与 `tatum`/`matum` 口径一致）。
4. 引入轻量跨平台 `tools/notify.py`（`--type done|attention|fail` / `--dry-run`，参考 `matum/tools/notify.py`）。
5. 在 `tools/doctor.py` 中补充对上游 `matumc` 与 `tatum` 二进制的最小能力探针（仿照 `matum/tools/doctor.py` 的 `tatum_coff64_long_names` 探针），并核对 `tools/env_config.py` 与兄弟仓 `build/release|debug/bin` 探测顺序。

## 4. 验收建议
- `python tools/verify.py --docs-only`、`--fast` 与默认全量均返回退出码 `0`；
- `.githooks/pre-commit` 全项指向 `tools/*.py` 且全绿；
- 仓库根目录无 `.bat`/`.ps1`/`.sh` 壳脚本；
- `python tools/doctor.py` 能清晰报告上游 `matumc` / `tatum` 的定位与能力检查结果。

## 5. 回执方式
处理完成后请删除本交接单，并在 `matum/.ai/inbox/` 投递简短回执（含完成提交号与探针检查项说明）。
```
