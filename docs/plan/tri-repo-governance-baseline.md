---
title: 三仓统一架构、开发模式与工程治理基线（tatum / matum / atalanta）
doc_id: TRI_REPO_GOV
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-26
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
| **S-01** | **文档语言与命名** | **全面对齐**：分批将 `matum` 迁移为英文事实源 + 无编号命名（如 `docs/charter.md`）+ `docs/zh-Hans/` 中文镜像，与 `tatum` / `atalanta` 完全同构。 |
| **S-02** | **跨仓维护方式** | **三仓独立维护 + 契约对齐**：不建共享子模块仓，每仓保持单仓可独立克隆；公共规范演进经 `.ai/inbox/` 五段单同步。 |
| **S-03** | **开发者/AI 入口** | **纯 Python 一等入口**：彻底移除三仓根目录 `.ps1` / `.bat` / `.sh` 壳脚本，统一使用 `python tools/*.py`（`matum` 须先沉淀 `tools/bootstrap.py` 再移除根脚本）。 |
| **S-04** | **门禁脚本落位** | **统一收口到 `tools/`**：`check_docs.py`、`doc_version.py`、`gen_test_docs.py`、`gen_ai_index.py`、`check_context_budget.py` 全部放入 `tools/`，消除 `tests/` 与 `tools/` 混放。 |
| **S-05** | **AI 协作与门禁** | **三仓全套对齐高标准**：统一五要素设计前置、绿/黄/红三区权限、L0–L3 变更分级、`.ai/handoff-practices.md`、`.ai/*/INDEX.md`、上下文预算门禁与跨仓 `.ai/inbox/` 红线。 |
| **S-06** | **跨仓工具链联动** | **`doctor.py` 能力探针 + `env_config.py` 统一探测 + `.ai/inbox/` 闭环**：统一 `build/debug|release/bin` 输出布局，下游 `doctor.py` 对上游二进制做最小能力探针。 |
| **S-07** | **格式/提示音/CI** | **按语言务实对齐**：`tatum` 与 `matum`（C11 `src/`）共享 `.clang-format` + `tools/format.py`；三仓统一引入 `tools/notify.py` 与基础 `.github/workflows/ci.yml`。 |
| **S-08** | **推进方式** | **先定基线再分批落地**：先形成本基线文档与跨仓 inbox 草稿供审阅，确认后分阶段在三仓各自闭环实施。 |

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
   - `.ai/task-cards/` + 生成物 `INDEX.md`
   - `.ai/sessions/` + 生成物 `INDEX.md`
   - `.ai/bug-log.md`
   - `.ai/handoff-practices.md`（跨 AI 排障速查索引）
   - `.ai/inbox/`（跨仓五段式交接单：事实 → 依据 → 请求事项 → 验收建议 → 回执方式）
4. **统一跨仓红线**：本仓外一切仓只读，唯一写例外是在对方 `.ai/inbox/` 下新建交接单（只增不删、不改对方已有文件）；处理方闭环后删除来单。

### 3.3 统一 `pre-commit` 与门禁脚本落位

全部文档与协作门禁脚本收口至 `tools/`，由 `.githooks/pre-commit` 统一调用：

| 脚本 | 职责 | 适用仓库 |
| --- | --- | --- |
| `tools/check_docs.py` | 文档索引、frontmatter、交叉引用与架构规则校验 | 三仓 |
| `tools/doc_version.py --check` | 受控文档版本锁（实质改动恰好 `+0.1`，禁连升两级；豁免 `docs/zh-Hans/`） | 三仓 |
| `tools/gen_ai_index.py --check` | `.ai/task-cards/INDEX.md` 与 `.ai/sessions/INDEX.md` 同步校验 | 三仓 |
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

### Wave A：入口与门禁底座对齐（高收益、低风险）

- **`matum`**：
  1. 新建 `tools/bootstrap.py`（接管 `bootstrap.ps1` / `bootstrap.sh` 全部能力），更新 `tools/verify.py --bootstrap` 调用它。
  2. 彻底移除根目录 `build.ps1`、`test.ps1`、`verify.ps1`、`bootstrap.ps1`、`bootstrap.sh` 及遗留临时产物（`.tmp_libpath_test.*`、`cmp.exe`、`sz.exe` 等）。
  3. 补齐 `.ai/handoff-practices.md`、`tools/gen_ai_index.py`、`tools/check_context_budget.py`，接入 `.githooks/pre-commit`。
  4. 更新 `AGENTS.md` 与 `docs/process/task-card.md`：落地五要素设计前置、绿/黄/红三区权限。
- **`tatum`**（经 inbox 交接）：
  1. 新增 `tools/verify.py`（统一 `--docs-only` / `--only` / `--fast` / 默认全量 / `--full-matrix`）。
  2. 将 `tests/check_docs.py`、`tests/doc_version.py`、`tests/gen_test_docs.py` 收口到 `tools/` 并同步 `.githooks/pre-commit` 与 CI。
  3. 引入 `tools/notify.py`（对齐提示音协议）。
- **`atalanta`**（经 inbox 交接）：
  1. 移除根目录 `run.bat`（迁入 `tools/` 或由 `tools/build_os.py` / `tools/verify.py` 承接）。
  2. 将 `tests/check_docs.py`、`tests/doc_version.py`、`tests/gen_test_docs.py` 收口到 `tools/` 并同步 `.githooks/pre-commit` 与 CI。
  3. 在 `AGENTS.md` 补齐跨仓 `.ai/inbox/` 红线条款；引入 `tools/notify.py`。

### Wave B：跨仓工具链协同闭环

- 三仓统一 `tools/env_config.py` 字段命名与探测顺序。
- **`atalanta`** 在 `tools/doctor.py` 中新增对 `matumc` 与 `tatum` 的最小能力探针（仿照 `matum/tools/doctor.py` 的 `tatum_coff64_long_names` 探针）。
- **`tatum`** 确保 `release` 与 `debug` 产物版本同步并在文档明确向下游交付契约。

### Wave C：代码规范与 CI 对齐

- **`matum`**：从 `tatum` 复刻 `.clang-format` 与 `tools/format.py`，以**仅校验暂存 C11 文件**方式接入 `.githooks/pre-commit`（不对历史代码做大范围无意义重排）。
- **`matum`**：新增 `.github/workflows/ci.yml`（覆盖文档门禁 + `tools/verify.py`）。

### Wave D：`matum` 文档全面双语与无编号迁移（分批执行，严禁一把梭）

由于 `matum` 现有受控中文文档与交叉引用体量较大，按 **4 个原子批次**迁移，每批独立过门禁：

1. **D1（基础设施前置）**：在 `tools/doc_version.py` 和 `tools/check_docs.py` 中支持 `docs/zh-Hans/` 豁免与英文事实源校验规则；同步 ADR 记录本次文档框架升级（L3 需批准）。
2. **D2（框架与流程层迁移）**：迁移 `AGENTS.md`、`README.md` / `README.zh-Hans.md`、`docs/index.md`、`docs/process/*`，原中文归位至 `docs/zh-Hans/`。
3. **D3（主干架构文档去编号与翻译）**：按顺序迁移 `01-charter.md`～`09-operations.md` → `charter.md`、`glossary.md`、`requirements.md`、`technology-selection.md`、`high-level-design.md`、`low-level-design.md`、`traceability.md`、`security-privacy.md`、`operations.md`，同步全仓引用与 `tools/check_docs.py`。
4. **D4（计划/ADR/设计文档收口）**：新建 ADR/任务卡/交接立即切换英文；存量 `docs/adr/*`、`docs/design/*`、`docs/plan/*` 分批翻译或归档至 `docs/zh-Hans/`。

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
