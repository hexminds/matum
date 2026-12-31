---
title: matum 开发协议（AI 与人类协作者入口）
doc_id: AGENTS
version: 0.23
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: true
---

# AGENTS.md — matum 开发协议

> 本文件是 AI 与人类协作者进入本仓库的唯一入口协议。
> 它**不重复**受控文档的正文，只规定「怎么做」和「去哪里查」。
> 事实以 `docs/` 下的受控文档为唯一来源（见 §7）；本文件与它们冲突时，以受控文档为准并立即修正本文件。
> 若本机存在 `.local/AGENTS.local.md`（已 `.gitignore`，不入库），启动时先读它。

---

## 0. 十一条红线（TL;DR）

违反任意一条即视为本次任务失败，无论功能是否跑通。

1. **不伪造结果**。未执行的测试不许说「已通过」；没看到的数字不许写进文档；失败要原样报出命令和报错。
2. **不削弱测试**。不许为了变绿删用例、放宽断言、跳过套件、注释掉校验。测试是契约，不是障碍。
3. **不改不变量**。`docs/01-charter.md` 的 I-01～I-12 是架构宪法。要动其中任何一条，必须先有 Accepted 状态的 ADR，否则停手问人。
4. **不扩大范围**。只做任务卡（`.ai/task-cards/`）写明的改动。顺手发现的问题记账（`.ai/bug-log.md`），不当场改。
5. **不越级升版**。受控文档正文改动必须 `version` +0.1 且与本次提交同批；一次提交不许连升两级；只改正文不升版 = 门禁失败。
6. **不让 IR 泄漏方言**。`src/ir/` 只产平台无关三地址码，出现 `rax` / `xmm0` / `dword ptr` / `.intel_syntax` 等即架构破损。`tools/check_docs.py` 会扫。
7. **不跳过门禁**。不用 `--no-verify`，不手改 `results.json`，不绕过 `tools/verify.py`。门禁报错就修根因。
8. **不按进程名杀进程**。停自己启动的东西用 PID / 任务 id，禁止 `taskkill /IM`、`pkill -f` 这类批量终止（会误杀用户正在用的程序）。
9. **不在未授权时提交**。`git commit` / `git push` / 建分支 / 建仓库，动手前必须有用户的明确许可。默认只改工作区。
10. **不留悬空引用**。新增文档要登记进 `docs/00-index.md`；新增 ID（FR/NFR/RISK/T/ADR）要能被追踪矩阵找到；删除或改名要同步全部引用。
11. **不改它库，跨仓需求走交接单**。本仓之外的一切仓（`platform`、`website`、`identity`、`lucia`、`fourpillars`、`admin`、`tatum` 等）对本会话**只读**：可读文件、可跑只读命令，**不得**编辑、新建、删除、改名，也不得 `git add` / `git commit` 把它们卷进提交。**唯一例外：允许在对方 `.ai/inbox/` 下新建交接单**（用户 2026-12-15 明确许可，替代原 `.workbuddy/inbox/`），约束是只增不删、不改对方已有文件、不动该目录之外任何路径。交接单内容按「事实 → 依据（路径/行号/提交号）→ 请求事项 → 验收建议 → 回执方式」五段写；对方处理完删除来单。并发场景（同一仓另一条工作线）同样适用：先发 inbox，不要伸手改。

---

## 1. 优先级链

冲突时按此顺序取上者：

```
用户当前明确指令
  > 受控文档（01-charter 的不变量 > 03-requirements > 05/06 设计契约 > 其余）
    > 流程文档（docs/process/）
      > 本文件
        > 既有代码的现状习惯
```

「代码现在就是这么写的」**不是**理由。现状与文档冲突时，按 §12 处理。

---

## 2. 每次任务前必做（DoR）

对应 `docs/process/definition-of-ready.md`，L0/L1 可裁剪，L2/L3 必须全过。

1. **读上下文**：`docs/00-index.md` → 与本任务相关的编号文档 → 相关 ADR → 相关模块源码与测试。
2. **定级别**：按 §6 判定 L0/L1/L2/L3。判不准就按高一级处理。
3. **拿任务卡与设计前置**：黄区及以上（含 L2/L3）必须先有 `.ai/task-cards/TC-XXXX-*.md` 且**在写实现代码前写清五要素设计方案**（改动点与文件、技术取向、兼容性与影响面、至少一条被否决方案及理由、验证方式与期望值来源），缺一项即视为没有方案，不得写实现代码（模板见 `docs/process/task-card.md`）。
4. **列影响面**：要改的源文件、测试文件、文档文件；要新增/失效的 ID。
5. **定验收**：每条验收标准必须是可判定的——能映射到具体用例、具体命令输出或具体文档条目。写不出可判定标准 = 需求没想清楚，回去问。
6. **查歧义**：影响架构、不变量、公开契约的歧义，先问用户，不猜。
7. **确认基线**：动手前先跑一次相关套件，知道「改之前是什么状态」。基线红的时候改代码，等于把旧 bug 记到自己账上。

---

## 3. 需求分析

- 先复述需求再动手：一句话说清「谁、在什么场景、要什么行为、怎么算完成」。
- 边界条件显式列举：空输入、超长输入、非法字节、缺文件、权限不足、平台差异（MSVC / GAS）。
- 与现有 FR/NFR 对齐：新需求要么归入已有编号，要么新增编号并登记进 `docs/03-requirements.md` 与 `docs/07-traceability.md`。
- 不改需求范围。用户说的是 A，实现 B 就是错，哪怕 B 更好——把 B 写进建议里。
- 需求与不变量冲突时，冲突本身就是结论：停下来说明「这条需求要求破坏 I-xx」，让人决策。
- **1.0 前不保兼容**：正式版 1.0 发布前，处于开发态，不考虑历史兼容性与实现过程中的特性一致性维护。

---

## 4. 代码实现

- **跟随现状**：命名、缩进、错误处理、诊断格式，一律跟随同目录现有代码。不引入新的风格。
- **管线单向**：lexer → parser → module → irgen → x64_ir → platform，不许反向依赖，不许跨层回调。新增阶段要 ADR。
- **语义只解析一次**：类型检查、符号解析在 AST 阶段完成；IR 之后不再做语义判断。
- **平台无关性**：`src/ir/` 与 `src/backend/` 的接口不得出现寄存器名、汇编助记符、目标文件格式。平台差异只允许存在于 `src/platform/`。
- **确定性**：同样的输入必须产出逐字节相同的输出。禁止依赖哈希遍历顺序、时间戳、绝对路径、未初始化内存。
- **内存**：`String` 是 `{ptr, len}` 胖指针，不是 C 字符串。分配失败必须走诊断路径，不许静默返回 NULL 继续跑。
- **错误处理**：编译错误走统一诊断出口（带文件、行列、错误码），不许 `printf` 到 stdout 混进产物通道（自举走 stdin/stdout，stdout 只放产物）。
- **不引入依赖**：新依赖需要 `docs/04-tech-selection.md` 的评估矩阵过一遍 + ADR。能用标准库解决的不引第三方。
- **不做无关重构**：看见烂代码先记账。除非任务卡明确包含，否则不碰。
- **保持可编译**：每个逻辑改动点后至少编译一次。不要攒一大坨再编译。
- **L2 自举前端额外护栏**（BUG-043 / TC-0135，契约见 `docs/06-low-level-design.md` §12）：
  - 写入全局状态（如 `diag`）的字节切片必须值拷贝，禁止保存 `cg.src` 等临时源缓冲指针；
  - 往共享表新增枚举值/标志位（如 `sym_kind`）必须全仓 `grep` 全部读取点并显式过滤；
  - 跨模块合并的模板表禁止裸按名字返回首个命中，查找须带可见性谓词；
  - 改动 `compiler/src/*.mtm` 后收口必跑 `python tools/verify.py --bootstrap`（一键完成文档/协作门禁 + C11 全量 + L2 12 模块固定点 + L2 全量 0 Failed 复验；`python tools/verify.py` 默认只跑 C11）。

---

## 5. 测试要求

对应 `docs/process/tdd-policy.md`。默认 TDD：先写会红的用例，再让它绿，再重构。

- 每次代码改动必须配套测试改动，除非任务卡显式豁免并写明理由。
- 用例三型：`run`（跑通比对输出）、`run_input`（喂 stdin）、`compile_error`（必须编译失败且诊断匹配）。选型见目标套件的 `meta.json`。
- 覆盖三条路径：正常路径、边界条件、错误路径。只测 happy path 不算测过。
- **升级失效用例处置**：语言或语义规则升级导致存量正例失效时，不许静默删除或弱化断言；若旧写法代表被新规则明确禁止的模式，必要时保留/迁入对应负例（改为 `compile_error` 并逐字断言新诊断文案），同时将原正例按最小面迁移至合法写法以保持原测试意图，并在任务卡记录依据。
- 断言必须校验**具体值**，不许 `assert not null` 式空断言。
- 例外：`asm { ... }` 原文透传块、GAS 后端在无 Linux 环境时——允许跳过，但必须在任务卡里写明「哪条用例未运行时验证、原因、剩余风险」，并登记进 `docs/plan/risks.md`。
- 无法执行测试时，明确说出：哪条命令、什么报错、覆盖不到的范围。不许用「应该没问题」结案。

---

## 6. 权限三级与变更分级

### 6.1 权限（绿 / 黄 / 红三区）

| 级别 | 可自主 | 必须先获得确认 |
| --- | --- | --- |
| 🟢 **绿区** | 读文件、跑体检与测试、补测试、改文档措辞与格式 | — |
| 🟡 **黄区** | 在已批准任务卡白名单内改 `src/` `compiler/` `tests/` `docs/` `.ai/` `tools/` 并构建测试 | **事前确认任务卡与五要素设计方案**；任务范围或验收标准变更 |
| 🔴 **红区** | 仅可起草草稿 | 改不变量或本文件红线、改公开契约/CLI/IR、删除受控文档、`git add/commit/branch/push` 等版本控制写操作 |

判断不清按高一级处理。红区动作无论是否已在计划中，都要先获用户明确许可。工作区写权限不包含删目录、改 `platform/` 下的许可文件。

### 6.2 变更分级

| 级别 | 判据 | 必需产物 |
| --- | --- | --- |
| **L0** | 注释、错别字、格式、文档措辞 | 无卡；文档改动仍需升版 |
| **L1** | 单文件内实现改动，不改公开契约、不改行为 | 可无卡；必须有测试或说明为何无需 |
| **L2** | 跨模块、改公开契约/IR 契约/CLI、新增阶段、改不变量实现方式 | **任务卡 + ADR（若触及架构决策）+ 追踪矩阵更新** |
| **L3** | 改不变量本身、换工具链、换语言、改许可、破坏性 CLI 变更 | **任务卡 + Accepted ADR + 用户显式批准 + 迁移方案** |

判不准 → 取高一级。L2/L3 无卡动手 = 违规。

---

## 7. 单一事实源速查

要查某个事实，只去这里，别去别处，也别凭记忆：

| 想知道 | 唯一来源 |
| --- | --- |
| 文档总目录、该读哪几篇 | `docs/00-index.md` |
| 项目是什么、不做什么、不变量、原则 | `docs/01-charter.md` |
| 某个术语的准确定义 | `docs/02-glossary.md` |
| 有哪些功能需求 / 非功能需求 | `docs/03-requirements.md` |
| 为什么用这个工具链/依赖版本 | `docs/04-tech-selection.md` |
| 分层、模块边界、数据流、双前端关系 | `docs/05-high-level-design.md` |
| 阶段契约、IR 契约、调用约定、类型布局、命名、诊断、CLI | `docs/06-low-level-design.md` |
| 需求 ↔ 设计 ↔ 测试的对应关系 | `docs/07-traceability.md` |
| 安全边界、已知风险面 | `docs/08-security-privacy.md` |
| 环境怎么配、命令怎么跑、踩过哪些坑 | `docs/09-operations.md` |
| 某个架构决策为什么这么定 | `docs/adr/README.md` + 对应 ADR |
| 接下来做什么、做到哪了 | `docs/plan/roadmap.md`、`docs/plan/status.md` |
| 有哪些风险、缓解到哪一步 | `docs/plan/risks.md` |
| 流程怎么走（工作流/门禁/分层测试/交接…） | `docs/process/dev-test-playbook.md`、`docs/process/*.md` |
| 本次任务的授权边界与五要素方案 | `.ai/task-cards/TC-XXXX-*.md`（索引 `.ai/task-cards/INDEX.md`） |
| 历史 Bug 与结论 | `.ai/bug-log.md` |
| 跨 AI 排障速查索引 | `.ai/handoff-practices.md` |
| 上次干到哪、下次从哪接 | `.ai/sessions/` 最新一篇（索引 `.ai/sessions/INDEX.md`） |
| 外部资料出处 | `docs/reference/sources.md` |

**运行数字不在文档里。** 用例数、通过率、行数、耗时一律现跑现取；文档只写「怎么跑」和「判定标准」。

---

## 8. 构建与验证（纯 Python 跨平台入口）

### 8.1 环境

无需手动初始化终端环境变量：`python tools/build.py`、`python tools/bootstrap.py`、`python tools/verify.py` 均通过 `vswhere.exe` + `Launch-VsDevShell.ps1` 自动加载 MSVC 与 Windows SDK，并经 `tools/env_config.py` 自动探测兄弟仓 `tatum` / `tatum-link` 与 `MATUM_LIB_PATH`。首次克隆建议先跑一次体检与钩子初始化：

```sh
python tools/setup_hooks.py
python tools/doctor.py
```

要求：MSVC 14.51（VS 18）、Windows SDK 10.0.26100、CMake 4.3.1、Ninja、Python ≥ 3.10（本机实测 Win 3.13 / macOS 3.10.0；各平台编译环境最低版本详见 `docs/process/build-environment-requirements.md`）。版本表与坑见 `docs/09-operations.md`。

### 8.2 构建与自举

```sh
python tools/build.py                  # Debug 增量构建（build/debug/matumc）
python tools/build.py -c release       # Release 增量构建（build/release/matumc）
python tools/build.py --clean          # 清空目标构建目录后重建
python tools/bootstrap.py --mode l2    # L2 12 模块自举固定点验证
python tools/bootstrap.py --mode all   # L1 + L2 自举固定点验证
```

### 8.3 测试

```sh
python tools/test.py -c arrays         # T1：单套件快测
python tools/test.py --fast            # T2：快速回归（跳过 compiler_pkg/limits/rom8086/x64_os）
python tools/test.py                   # T3：并发全量（不含 compiler_pkg，6 路）
python tools/test.py --include-bootstrap # T3+：含 compiler_pkg
python tools/test.py --report          # 全量并生成报告
```

退出码：全部通过 `0`，有失败 `1`——不要用「输出里有 PASS 字样」代替退出码判断。套件契约与四档分层策略见 `docs/process/tdd-policy.md` 与 `docs/process/dev-test-playbook.md`。

### 8.4 统一验证入口（`tools/verify.py`）

```sh
python tools/verify.py --docs-only            # T0：纯文档任务卡门禁（检测到代码改动会中止）
python tools/verify.py --gates-only           # T0+：纯文档/索引/预算/站点门禁（不拦截代码改动，供 Handoff 补文档后秒级复验）
python tools/verify.py --category arrays      # T1：文档门禁 + 构建 + 单套件 TDD 快测
python tools/verify.py --fast                 # T2：文档门禁 + 构建 + 快速回归
python tools/verify.py                        # T3：门禁+构建+C11并发（不含 compiler_pkg；写 .verify_stamp.json）
python tools/verify.py --bootstrap            # T4：T3(含 compiler_pkg)+L2固定点+L2全量(含 compiler_pkg)
python tools/verify.py --force                # 忽略 .verify_stamp.json 指纹缓存，强制重跑构建与全量测试
python tools/verify.py --report               # 全量验证并额外生成 results.json + report.html
python tools/verify.py --no-tests             # 文档门禁 + 构建，不跑测试
python tools/verify.py --staged               # 只校验已暂存内容
```

它是交付前的**唯一**判定标准（两段式收口：代码冻结后跑 **1 次** T3/T4，拿到实测数字写入 `status.md`/任务卡/`.ai/sessions/` 并刷新索引后，只要代码与测试零改动，只跑 `--gates-only` 或复用 `.verify_stamp.json` 的显式 `[SKIP]`，**禁止**重复跑全量测试）：

```
check_docs.py → doc_version.py --check → gen_ai_index.py --check → check_context_budget.py → gen_docs_site.py --check → format.py --check (changed src/*.{c,h}) → build + test [→ bootstrap]
```

### 8.5 工具脚本

| 脚本 | 作用 |
| --- | --- |
| `python tools/doctor.py` | 零副作用环境体检与上游 `tatum` 能力探针 |
| `python tools/check_docs.py` | 文档规则校验；`--selftest` 验证规则有效性 |
| `python tools/doc_version.py --check` | 版本锁：正文改动必须 `+0.1`、禁连升两级、新文档必须 `0.1` |
| `python tools/doc_version.py --bump <files>` | 批量升版（`+0.1`） |
| `python tools/gen_ai_index.py [--check]` | 生成/校验 `.ai/sessions/INDEX.md`、`.ai/task-cards/INDEX.md` 与 `.ai/STATUS.md`（自动状态看板） |
| `python tools/check_context_budget.py` | AI 启动与记录体积预算门禁 |
| `python tools/gen_docs_site.py [--check]` | Markdown → `docs/site/`（不入库） |
| `python tools/format.py [--check] [files]` | C11 源码 `.clang-format` 格式化/检查（改动 `src/**/*.{c,h}` 时收口前必跑） |
| `python tools/notify.py --type <done\|attention\|fail>` | 提示音；`--dry-run` 只看不发 |

---

## 9. 文档规范

### 9.1 受控文档

受控范围：`docs/01-`～`09-`、`docs/adr/*.md`、`docs/plan/*.md`、`docs/process/*.md`、`docs/reference/*.md`、`docs/design/*.md`、`docs/implementation/*.md`。

frontmatter 必备六个键：

```yaml
---
title: 文档标题
doc_id: DOC-05
version: 0.1
status: Accepted        # Draft | Accepted | Deprecated
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: 是      # 是 | 否（否 = 派生/参考）
---
```

ADR 用 `adr_id: ADR-0001` 替代 `doc_id`，`status` 另含 `Proposed | Superseded | Rejected`。

规则：
- 正文实质改动 → `version` +0.1，且与改动**同一次提交**。禁止连升两级。
- 只改格式/错别字 → 也升版（L0 不豁免版本锁）。
- 新增文档 → 从 `0.1` 起步，且必须登记进 `docs/00-index.md`。
- 状态变更（Draft→Accepted 等）走 `docs/process/document-versioning.md` 的状态机。
- **双语文档口径（2026-12-26 起）**：存量历史中文文档暂时不动；即日起新增双语文档采用中英文双文档，**`docs/` 下的英文文档为唯一事实源**，`docs/zh-Hans/` 为其中文译文镜像。中英文文档编号（`doc_id` / `adr_id`）统一以英文为准；**只修改 `docs/zh-Hans/` 中文镜像文档不用升级版本号**（直接同步英文源的 `version` / `last_reviewed`，`tools/doc_version.py` 已豁免 `docs/zh-Hans/`）。
- 详细 SOP 与报错修法见 `docs/process/document-versioning.md`。
- **选型与 ADR 四要素**：写技术选型或 ADR 必按 `docs/04-tech-selection.md` 顶部要求包含「背景与问题、备选方案对比、结论与取舍理由、完整正/反代码示例」，禁以一行摘要代替代码块。

### 9.2 非受控文档

- 本文件（`AGENTS.md`）特殊：**带 frontmatter、参与版本锁**（与 `docs/` 同规则），但不登记进 `docs/00-index.md`（它是入口不是被索引对象）。
- `README.md`、`.ai/**`（任务卡、会话交接、缺陷台账）、`docs/index.html`：不进版本锁，不要求 frontmatter。
- Markdown 是唯一事实源；HTML 是派生产物。新写内容一律写 `.md`，不为 `.md` 手写 HTML 副本（`docs/design/*.html`、`docs/implementation/*.html` 为历史遗留，已标 `Deprecated`，见 ADR-0011）。
- 中文文档用中文标点；代码、路径、命令、标识符用半角。

---

## 10. 提交规范

格式（由 `.githooks/commit-msg` 自动校验，三仓统一英文与前置锚点）：

```
<type>(<scope>): <ANCHOR> <subject>

- detail 1
- detail 2
```

- `type`：`feat` `fix` `perf` `refactor` `test` `docs` `build` `ci` `chore` `style` `revert`
- `scope`：`ir` `backend` `parser` `lexer` `cli` `platform` `tests` `docs` `tools` `build` `plan`
- **锚点**：冒号后首位无方括号（`TC-xxxx`/`ADR-xxxx`/`FR-xx`/`NFR-xx`/`RISK-xx`/`BUG-xxx`/`ENV-REPRO`/`TRI-REPO`）。`fix(...)` 须单独提交并引用已在 `.ai/bug-log.md` 登记的 `BUG-xxx`（`check_commit_msg.py` 硬门禁）。
- 默认使用英文撰写提交信息（与双语英文事实源口径一致）。
- 一次提交只做一件事。文档升版与代码改动可以同批（版本锁要求），但无关改动不许混进来。
- 提交前必须已完成 1 次 `python tools/verify.py`（改 L2 时加 `--bootstrap`）全绿并把实际输出贴进交付说明。**授权提交直通规则**：用户回复「提交」时，若代码/测试自本轮全绿后零改动（含 Handoff 补文档），**直接 `git add` + `git commit`**（依赖 `.githooks/pre-commit` 秒级校验），**严禁**再次运行 `verify.py` / `test.py` / `bootstrap.py`。
- 主分支固定 `master`。本仓库无远端、无 CI，分支策略见 `docs/process/branching-strategy.md`。

---

## 11. 绝对禁止

- 伪造、推测、编造任何测试结果、用例数量、构建输出、错误信息。
- 删除或弱化测试以换取通过；修改 `tests/results.json` 或 `report.html` 掩盖失败。
- 用 `--no-verify` 跳过钩子；临时改 `tools/check_docs.py` 的规则让门禁过（要改规则就按 L2 走 ADR）。
- 在 `src/ir/` 引入平台方言；在非 `src/platform/` 处判 `#ifdef _WIN32`。
- 向 `stdout` 输出非产物内容（会污染自举管道）。
- `taskkill /IM` / `pkill -f` 批量杀进程；`rm -rf` 作用在未确认的路径上。
- 未经授权 `git commit` / `push` / 建分支 / 建仓库 / 删分支。
- 把 `platform/` 下的许可与声明文件当普通代码改。
- 在文档里写会过期的运行数字（用例数、耗时、覆盖率百分比）——写判定标准，不写快照。

---

## 12. 发现不一致时

代码与文档打架是常态，处理方式固定：

1. **停手**，别顺手改。先判定谁是对的：对照 `01-charter.md` 的不变量 → 相关 ADR 的决策理由 → 现有测试的断言。
2. **记账**：写进 `.ai/bug-log.md`（编号 `BUG-xxx`），含现象、位置、判定、建议修法。
3. **分级**：
   - 文档写错了 → L0/L1，直接修文档 + 升版（若在本次任务白名单内）。
   - 代码违背了不变量 → L2，需要 ADR 或修复任务卡。
   - 不变量本身该改 → L3，必须用户批准。
4. **报告**：在交付说明里单列「发现的不一致」，写清是否已修、是否待办，不许静默吞掉。
5. **不扩大本次范围**：除非不一致直接阻塞当前任务，否则只记账不动手。

---

## 13. 交付前检查

逐项打勾，任何一项打不上就别说「完成」：

- [ ] 改动过 `src/**/*.{c,h}` 时，已在终验前运行 `python tools/format.py <files>`（`tools/verify.py` 门禁已内置 `format.py --check`）
- [ ] 代码冻结后已完成 1 次 `python tools/verify.py`（改动 L2 时加 `--bootstrap`）全绿（贴实际输出，不贴「预期」）；Handoff 补文档后已跑通 `python tools/verify.py --gates-only`（禁止因仅改文档重跑全量测试）
- [ ] 新增/修改用例与需求编号一一对应
- [ ] 受控文档已按 §9.1 升版，`doc_version.py --check` 通过
- [ ] `.ai/sessions/INDEX.md`、`.ai/task-cards/INDEX.md` 与 `.ai/STATUS.md` 已通过 `python tools/gen_ai_index.py` 更新（日常 L0/L1/L2 任务无需手工改写 `docs/plan/status.md` 或 `development-log.md`，仅里程碑大阶段切换时更新）
- [ ] 新学到的可复用排障要点已补入 `.ai/handoff-practices.md`（无则写明）
- [ ] 新文档已登记进 `docs/00-index.md`
- [ ] 触及架构决策的，有对应 ADR 且状态正确
- [ ] `docs/07-traceability.md` 已同步（若需求/用例变化）
- [ ] `.ai/bug-log.md` 已登记本次发现的所有**已入库代码的真实缺陷**（未修标 `Open`，当场修复标 `Fixed` 并附提交号/任务卡；本次开发中尚未入库的在改代码问题直接修复，无需登记 `BUG-xxx`）
- [ ] `.ai/sessions/` 写了本次交接（干了什么、验证结果、下次从哪接）
- [ ] `git diff` 里没有无关改动
- [ ] 交付说明含：改动清单、验证证据、剩余风险、未完成项、发现的不一致
- [ ] 需要提交的，已获得用户许可

---

## 14. 提示音

阶段结束按信号发提示音（协议见 `docs/process/notification-protocol.md`）：

```powershell
python tools/notify.py --type done        # 任务完成、门禁全绿
python tools/notify.py --type attention   # 需要用户决策
python tools/notify.py --type fail        # 失败、阻塞
```

只在真正的阶段边界发声，别每一步都响。播放后**不要**把提示音结果写入任务卡、交接记录或其他文件。