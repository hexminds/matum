---
title: Matum 设计、评审、开发与测试一体化流程手册
doc_id: DEV-TEST-PLAYBOOK
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-26
source_of_truth: false
---

# Matum 设计、评审、开发与测试一体化流程手册

本手册汇总并固化 Matum 经过工程实测与优化后的**设计 → 评审 → 开发 → 分层测试 → 收口提交**端到端工作流，以及跨工具/跨 PowerShell 版本的环境与性能约束，供人类与 AI 协作者直接对照执行。

> 定位：`source_of_truth: false`（操作手册）。架构不变量以 [01-charter.md](../01-charter.md) 为准，TDD 规则以 [tdd-policy.md](./tdd-policy.md) 为准，AI 协作与 DoD 以 [ai-workflow.md](./ai-workflow.md) / [definition-of-done.md](./definition-of-done.md) 为准，实测数字以 [plan/status.md](../plan/status.md) 为准。

---

## 1. 端到端流程总览

```mermaid
flowchart LR
    S1["1. 规划与设计<br/>定级 / ADR / 任务卡"] --> S2["2. 开工前评审<br/>ADR 批准 / 白名单确认"]
    S2 --> S3["3. TDD 开发迭代<br/>红阶段 -> 实现 -> -Category / -Fast"]
    S3 --> S4["4. 统一收口门禁<br/>verify.ps1 / verify.ps1 -Bootstrap"]
    S4 --> S5["5. 交付评审与提交<br/>文档同批升版 / 交接 / 授权 commit"]
```

核心优化原则：
- **先契约、后编码**：L2/L3 变更必须先有 `Accepted` ADR 与白名单任务卡，禁止边改边猜。
- **分层测试、不重复全量**：迭代期只跑定向单套件或 `-Fast`，收口统一跑一次 `.\verify.ps1`（改自举/L2 时跑 `.\verify.ps1 -Bootstrap`）。
- **冷环境开箱即用**：构建与测试入口自动探测 MSVC、Windows SDK、最新 `matumc`、兄弟仓 `tatum`/`tatum-link` 与 `MATUM_LIB_PATH`，不依赖人工预配置终端。
- **0 Failed 硬门禁**：C11 与 L2 均以退出码 `0`（0 Failed）作为客观判定，不依赖人工正则比对“允许失败列表”。

---

## 2. 阶段一：规划与设计（Design）

1. **需求复述与定级**（`AGENTS.md` §3 / §6）：
   - 用一句话说清「谁、在什么场景、要什么行为、可判定验收是什么」，显式列举边界与错误路径。
   - 按 `L0`（措辞/格式）/ `L1`（单文件内部实现）/ `L2`（跨模块、公开契约、IR/CLI）/ `L3`（不变量、语言/ABI/架构重构）判级；判不准取高一级。
2. **上下文按需加载**（[ai-workflow.md](./ai-workflow.md) §4）：
   - 必读：`AGENTS.md`、`docs/00-index.md`、`docs/plan/status.md`、最新 `.ai/sessions/` 及相关 ADR/设计章节（单次建议 ≤ 6 份）。
3. **ADR 先行（L2/L3 强制）**：
   - 复制 [docs/adr/0000-template.md](../adr/0000-template.md) 起草 `Proposed` 状态 ADR，必须包含：≥2 个备选与否决理由、负面后果、可观测复审触发条件、不变量 `I-01`～`I-12` 合规检查。
   - AI 不得自行将自己起草的 ADR 改为 `Accepted`。
4. **任务卡与白名单（L2/L3 强制）**：
   - 按 [task-card.md](./task-card.md) 在 `.ai/task-cards/TC-XXXX-<slug>.md` 建卡，明确：允许改动文件白名单、明确禁止项、关联 FR/ADR/BUG、可判定验收命令。

---

## 3. 阶段二：评审门禁（Review）

### 3.1 开工前评审（人类确认）
- **L2/L3 阻塞项**：ADR 已获人工批准转为 `Accepted`；任务卡白名单与验收标准已确认。
- **跨仓边界确认**：若涉及 `tatum` / `atalanta` 等外部仓库，仅允许在对方 `.ai/inbox/` 新建五段式交接单（事实 → 依据 → 请求事项 → 验收建议 → 回执方式），严禁修改对方源码。

### 3.2 交付前评审清单
| # | 核查项 | 判定依据 |
| --- | --- | --- |
| 1 | 白名单合规 | `git diff --name-only` 无越界改动；顺手发现的旧问题仅记入 `.ai/bug-log.md` |
| 2 | 架构不变量 | `src/ir/` 零平台寄存器/方言（`I-02`）；语义检查只在前端/IR 阶段做一次（`I-03`） |
| 3 | 双前端一致 | 语言/布局/裸机行为变更在 `src/` 与 `compiler/src/` 同步落地且固定点一致（`I-05`） |
| 4 | 测试契约未削弱 | 未删用例、未放宽断言；存在真实红阶段失败证据与绿阶段通过证据 |
| 5 | 文档与版本锁 | 受控文档正文改动恰好升版 `+0.1` 且与代码同批；无悬空引用、`check_docs` 0 error |

---

## 4. 阶段三：开发实现（Develop）

1. **TDD 红 → 绿 → 重构**：
   - 先在对应套件新增覆盖**正常路径、边界条件、错误路径**的用例；
   - 跑定向套件确认红阶段失败原因符合预期并记录；
   - 实现代码保持小步可编译，跑通定向套件转绿，再做必要清理。
2. **L2 自举前端额外护栏**（[06-low-level-design.md](../06-low-level-design.md) §12）：
   - 写入全局状态（如 `diag`）的字节切片必须值拷贝，禁止持有 `cg.src` 等临时源缓冲指针；
   - 共享表新增枚举值/标志位（如 `sym_kind`）必须全仓 `grep` 全部读取点并显式过滤；
   - 跨模块合并的泛型模板表禁止裸按名返回首个命中，查找必须带可见性谓词。
3. **错误处理与确定性**：
   - 编译诊断走统一错误出口（带 `文件:行:`），禁止向 `stdout` 打印非产物内容；
   - 相同输入必须产出逐字节相同的输出，禁止依赖时间戳、绝对路径、哈希遍历顺序。

---

## 5. 阶段四：分层测试与并发验证体系（Test & Verification）

### 5.1 四档验证策略（消除反复全量跑）

| 档位 | 命令 | 覆盖范围与用途 | 何时执行 |
| --- | --- | --- | --- |
| **T1 定向快测** | `.\test.ps1 -Category <suite> -NoReport` | 单套件直跑，跳过二次 IR dump | TDD 红/绿迭代 |
| **T2 迭代快测** | `.\verify.ps1 -Fast` | 文档门禁 + 构建 + 并发快测（跳过 `compiler_pkg`/`limits`/`rom8086`/`x64_os`） | 跨模块改动中途自测 |
| **T3 收口全量** | `.\verify.ps1` | 文档门禁 + 构建 + **全部套件并发执行**（默认 `-NoReport` 提速） | 普通 C11 / 工具链任务收口（单卡只跑一次） |
| **T4 双前端自举收口** | `.\verify.ps1 -Bootstrap` | T3 全量 + L2 12 模块固定点 + L2 全量并发复验（0 Failed 硬门禁） | 改动 `compiler/src/`、代码生成、语言特性或 ABI 时 |
| **纯文档豁免** | `.\verify.ps1 -DocsOnly` | 仅跑 `check_docs`、`doc_version`、`docs_site`（含代码改动自动中止） | 仅改 `docs/**`、`AGENTS.md`、`.ai/**` 时 |
| **按需报告** | `.\verify.ps1 -Report` | 同 T3，额外采集 IR/AST/SSA dump 并生成 `results.json` + `report.html` | 排查前端/IR 详情或归档报告时 |

> 可选参数：`-Jobs <N>` 控制并发度（默认 6 workers，`-Jobs 1` 退回串行）；也可直接跨平台调用 `python tools/test.py`（支持 `-c a,b`、`--fast`、`--report`、`-j N`、`--compiler <path>`）。

### 5.2 并发与提速架构约束
- **跳过无用二次编译**：`test.ps1 -NoReport`（以及 `verify.ps1` 默认路径）透传 `MATUM_TEST_NO_REPORT=1`，使 `tests/scripts/test_runner.ps1` 跳过每条用例用于 HTML 报告的二次 `--tokens --ast --ir --ssa -S` 编译。
- **套件级独立进程并发**：[tools/test.py](../../tools/test.py) 使用 Python 3 标准库 `ThreadPoolExecutor` 按套件并发（LPT 慢套件优先调度）；纯 Python 套件（`rom8086`/`x64_os`/`freestanding`/`os_primitives`/`extern_let`/`unsafe`/`checksum`）直接以 `sys.executable` 运行免除 PowerShell 跳转；PowerShell 套件各自在独立子进程运行，天然以不同 `PID` 隔离 `tests/_test_tmp/<category>-<pid>`。
- **Bochs 套件并发与流式早退**：
  - `tests/rom8086/test.py` 使用 `os.read` 按块流式匹配（避免无末尾 `\n` 用例在 `readline()` 上等满 20s 超时）+ 每用例独立子目录 + 多线程并发；
  - `tests/x64_os/test.py` 每组 5 次 Bochs 启动使用独立磁盘镜像、独立配置目录与随机本地 TCP 端口并发执行。
- **C11-only 驱动层用例显式归类**：仅测试 C11 专属 CLI/包管理/路径检长/Atalanta 驱动选项的用例，按既有机制标记 `SkipCompiler = "l2_stage3"`；C11 侧全量执行、断言零削弱，L2 侧以 **0 Failed** 为硬门禁。

### 5.3 环境自动探测与 PowerShell 5.1 / 7 兼容红线
为防止不同 AI 客户端（默认 `powershell.exe` 5.1 或 `pwsh` 7.x、未预热环境变量）踩坑，所有脚本与工具层遵守以下契约：

1. **统一工具发现**：
   - `matumc`：自动检索 `build/matumc.exe`、`build/debug/matumc.exe`、`build/release/matumc.exe`（及对应无扩展名产物），多份并存时按最近修改时间优先，避免静默测到旧构建。
   - `tatum` / `tatum-link`：`tools/env_config.py`、`tools/test.py`、`tests/x64_os/test.py` 与 `src/platform/windows/win_masm.c` 统一优先检索 `MATUM_TATUM` / `.matum.local.json` / `PATH` / `.tools/bin` / 兄弟仓 `../tatum/build/release|debug/bin`；`win_masm.c` 通过 `GetModuleFileNameA` 从可执行文件目录向上推导，彻底脱离当前工作目录 `cwd` 限制。
   - `MATUM_LIB_PATH`：自动去重包含 `src/lib`。
2. **PowerShell 5.1 强制兼容红线**：
   - 禁止使用 PS 7 专属的 3 参数 `Join-Path a b c`，一律嵌套两参数 `Join-Path (Join-Path a b) c`。
   - 脚本顶部设 `$ErrorActionPreference = "Stop"` 时，调用 `git` / `python` 等原生命令必须局部切 `$ErrorActionPreference = "Continue"`，防止 PS 5.1 将原生命令 stderr warning（如 git CRLF 提示）误判为 terminating error。
   - 使用 `Start-Process -PassThru` 后必须在 `WaitForExit` 前执行 `$null = $proc.Handle`，防止 .NET Framework 4.x 下 `ExitCode` 返回 `$null`。
   - 查找 Python 必须实跑 `-c "import sys"` 验证，跳过 Windows Store `python3.exe` 空壳别名；返回命令与参数用 hashtable，避免单元素数组自动解包为字符串。
   - 清理陈旧 `_test_tmp` 目录时对单个被占锁目录容错跳过，不得全局关闭本轮清理。

---

## 6. 阶段五：收口、文档同步与提交（Deliver & Commit）

1. **文档与台账同步**：
   - 代码改动涉及设计/需求/状态变化时，同步更新受控文档并用 `python tools/doc_version.py --bump <files>` 升版 `+0.1`（受控文档升版与本次代码改动**同批提交**，禁止只改正文不升版或单次连升两级）；
   - 将本次实测数字与时间写入 [plan/status.md](../plan/status.md)；
   - 若已生成本地 `docs/site/`，执行 `python tools/gen_docs_site.py` 保持站点一致；
   - 顺手发现未修的问题记入 `.ai/bug-log.md`；
   - 在 `.ai/sessions/SESSION-YYYYMMDD-XX.md` 写明改动、实测命令输出与下一步接手点。
2. **收口验证与通知**：
   - 按变更类型跑通对应门禁（`.\verify.ps1`、`.\verify.ps1 -Bootstrap` 或 `.\verify.ps1 -DocsOnly`），确保退出码 `0`；
   - 播放完成提示音：`python tools/notify.py --type done`。
3. **授权提交**：
   - 向用户汇报改动清单、实测证据、剩余风险与未验证面；
   - **仅在获得用户明确许可后**执行 `git add` / `git commit`（提交信息遵循 `<type>(<scope>): <描述> [TC/ADR/FR/BUG 锚点]`），严禁使用 `--no-verify`。
