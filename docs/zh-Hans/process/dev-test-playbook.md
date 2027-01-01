---
title: Matum 设计、评审、开发与测试一体化流程手册
doc_id: DEV-TEST-PLAYBOOK
version: 0.9
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum 设计、评审、开发与测试一体化流程手册

本手册汇总并固化 Matum 经过工程实测与优化后的**设计 → 评审 → 开发 → 分层测试 → 收口提交**端到端工作流，以及跨工具/跨 PowerShell 版本的环境与性能约束，供人类与 AI 协作者直接对照执行。

> 定位：`source_of_truth: false`（操作手册）。架构不变量以 [charter.md](../../charter.md) 为准，TDD 规则以 [tdd-policy.md](./tdd-policy.md) 为准，AI 协作与 DoD 以 [ai-workflow.md](./ai-workflow.md) / [definition-of-done.md](./definition-of-done.md) 为准，实测数字以 [development-status.md](../../development-status.md) 为准。

---

## 1. 端到端流程总览

```mermaid
flowchart LR
    S1["1. Design<br/>定级 / ADR / 五要素任务卡"] --> S2["2. Pre-Review<br/>ADR 批准 / 白名单确认"]
    S2 --> S3["3. Implement (TDD)<br/>红 -> 实现 -> --category/--fast"]
    S3 --> S4["4. Verify<br/>python tools/verify.py [--bootstrap]"]
    S4 --> S5["5. Code Review<br/>质量/不变量/diff 自查"]
    S5 --> S6["6. Handoff & Gates<br/>status/sessions/INDEX + --gates-only"]
    S6 --> S7["7. Commit<br/>授权 + pre-commit & commit-msg"]
    S7 --> S8["8. Push<br/>授权推送（tatum->matum->atalanta）"]
```

核心优化原则：
- **先契约、后编码**：黄区及以上必须先有任务卡与五要素设计方案（L2/L3 须先有 `Accepted` ADR），禁止边改边猜。
- **分层测试、严禁重复全量**：迭代期只跑 `--category` 或 `--fast`，**禁止**手跑全量 `test.py` 后再跑 `verify.py`；代码冻结后统一跑 **1 次** `python tools/verify.py`（改自举/L2 时跑 `--bootstrap`），通过后自动写入 `.verify_stamp.json`；Handoff 补写文档与交接记录后只跑 `--gates-only`（或再调 `verify.py` 时命中代码指纹自动 `[SKIP]`，传 `--force` 可强制重跑）。
- **冷环境开箱即用**：构建与测试入口自动探测 MSVC、Windows SDK、最新 `matumc`、兄弟仓 `tatum`/`tatum-link` 与 `MATUM_LIB_PATH`，不依赖人工预配置终端。
- **0 Failed 硬门禁**：C11 与 L2 均以退出码 `0`（0 Failed）作为客观判定，不依赖人工正则比对“允许失败列表”。

---

## 2. 阶段一：规划与设计（Design）

1. **需求复述与定级**（`AGENTS.md` §3 / §6）：
   - 用一句话说清「谁、在什么场景、要什么行为、可判定验收是什么」，显式列举边界与错误路径。
   - 按 `L0`（措辞/格式）/ `L1`（单文件内部实现）/ `L2`（跨模块、公开契约、IR/CLI）/ `L3`（不变量、语言/ABI/架构重构）判级；判不准取高一级。
2. **上下文按需加载**（[ai-workflow.md](./ai-workflow.md) §4）：
   - 必读：`AGENTS.md`、`.ai/STATUS.md`（自动状态看板，≤ 6 KB）、最新 `.ai/sessions/` 及相关 ADR/设计章节（单次建议 ≤ 6 份；`docs/development-status.md` 为里程碑快照，按需读取而非每次整读）。
3. **ADR 先行（L2/L3 强制）**：
   - 复制 [docs/adr/0000-template.md](../../adr/0000-template.md) 起草 `Proposed` 状态 ADR，必须包含：≥2 个备选与否决理由、负面后果、可观测复审触发条件、不变量 `I-01`～`I-12` 合规检查。
   - AI 不得自行将自己起草的 ADR 改为 `Accepted`。
4. **任务卡与白名单（L2/L3 强制）**：
   - 按 [task-card.md](./task-card.md) 在 `tracking/task-cards/TC-XXXX-<slug>.md` 建卡，明确：允许改动文件白名单、明确禁止项、关联 FR/ADR/BUG、可判定验收命令。

---

## 3. 阶段二：评审门禁（Review）

### 3.1 开工前评审（人类确认）
- **L2/L3 阻塞项**：ADR 已获人工批准转为 `Accepted`；任务卡白名单与验收标准已确认。
- **跨仓边界确认**：若涉及 `tatum` / `atalanta` 等外部仓库，仅允许在对方 `.ai/inbox/` 新建五段式交接单（事实 → 依据 → 请求事项 → 验收建议 → 回执方式），严禁修改对方源码。

### 3.2 代码与交付审查清单（Code Review Checklist）
| # | 核查项 | 判定依据 |
| --- | --- | --- |
| 1 | 白名单与最小改动 | `git diff --name-only` 无越界改动与无关重构；顺手发现的旧问题仅记入 `tracking/bug-log.md` |
| 2 | 架构不变量 | `src/ir/` 零平台寄存器/方言（`I-02`）；语义检查只在前端/IR 阶段做一次（`I-03`） |
| 3 | 内存与边界安全 | 分配失败走统一诊断路径（禁止静默 `NULL`）；路径/缓冲区有显式长度上限校验 |
| 4 | 确定性与诊断格式 | 同输入逐字节同输出；错误走统一诊断出口（带文件/行/列），`stdout` 纯净无污染 |
| 5 | 双前端一致 | 语言/布局/裸机行为变更在 `src/` 与 `compiler/src/` 同步落地且 L2 固定点一致（`I-05`） |
| 6 | 测试契约未削弱 | 未删用例、未放宽断言；覆盖正常/边界/错误三条路径，存在真实红/绿证据 |
| 7 | 文档与版本锁 | 受控文档正文改动恰好升版 `+0.1` 且与代码同批（`docs/zh-Hans/` 豁免）；`check_docs` 0 error |
| 8 | 格式与提交规范 | 暂存 C11 文件通过 `tools/format.py --check --staged`；提交信息符合 `tools/check_commit_msg.py` |

---

## 4. 阶段三：开发实现（Develop）

1. **TDD 红 → 绿 → 重构**：
   - 先在对应套件新增覆盖**正常路径、边界条件、错误路径**的用例；
   - 跑定向套件确认红阶段失败原因符合预期并记录；
   - 实现代码保持小步可编译，跑通定向套件转绿，再做必要清理。
2. **L2 自举前端额外护栏**（[low-level-design.md](../../low-level-design.md) §12）：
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
| **T0 纯文档豁免** | `python tools/verify.py --docs-only` | 仅跑 `check_docs`、`doc_version`、`gen_ai_index`、`check_context_budget`、`docs_site`（检测到代码改动会报错中止） | 仅改 `docs/**`、`AGENTS.md`、`.ai/**` 的纯文档任务卡 |
| **T0+ 门禁复验** | `python tools/verify.py --gates-only` | 同 T0 全部秒级文档/版本锁/索引/预算/站点门禁，**不拦截**混合工作区的代码改动 | 代码已通过 T3/T4、Handoff 补完文档与交接记录后的最终复验 |
| **T1 定向快测** | `python tools/verify.py --category <suite>` | 构建 + 单套件直跑，跳过二次 IR dump | TDD 红/绿迭代 |
| **T2 迭代快测** | `python tools/verify.py --fast` | 文档门禁 + 构建 + 并发快测（跳过 `compiler_pkg`/`limits`/`rom8086`/`x64_os`） | 跨模块改动中途自测 |
| **T3 收口全量** | `python tools/verify.py` | 文档门禁 + 构建 + **全部套件并发执行**（通过后写 `.verify_stamp.json`，代码未变时自动 `[SKIP]`；加 `--force` 强制重跑） | 普通 C11 / 工具链任务代码冻结时（单卡只跑一次） |
| **T4 双前端自举收口** | `python tools/verify.py --bootstrap` | T3 全量 + `tools/bootstrap.py --mode l2` 12 模块固定点 + L2 全量 0-Fail 复验（通过后写 `.verify_stamp.json`） | 改动 `compiler/src/`、代码生成、语言特性或 ABI 时（单卡只跑一次） |
| **按需报告** | `python tools/verify.py --report` | 同 T3，额外采集 IR/AST/SSA dump 并生成 `results.json` + `report.html` | 排查前端/IR 详情或归档报告时 |

> 可选参数：`-j <N>` 控制并发度（默认 6 workers，`-j 1` 退回串行）；也可直接调用 `python tools/test.py`（支持 `-c a,b`、`--fast`、`--report`、`-j N`、`--compiler <path>`）。

### 5.2 并发与提速架构约束
- **跳过无用二次编译**：`python tools/test.py`（默认不带 `--report`）与 `python tools/verify.py` 默认路径透传 `MATUM_TEST_NO_REPORT=1`，使 `tests/scripts/test_runner.py` 跳过每条用例用于 HTML 报告的二次 `--tokens --ast --ir --ssa -S` 编译。
- **套件级纯 Python 3 独立进程并发**（TC-0182）：[tools/test.py](../../../tools/test.py) 使用 Python 3 标准库 `ThreadPoolExecutor` 按套件并发（LPT 慢套件优先调度），全部 46 个测试套件（`tests/<cat>/test.py`）直接以 `sys.executable` 在独立子进程运行，彻底去除 PowerShell 启动开销与跨平台依赖，天然以不同 `PID` 隔离 `tests/_test_tmp/<category>-<pid>`。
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

### 5.4 宿主能力与套件 `meta.json` 覆写约定（MAC-03 / TC-0190）

测试套件不再各自用 `sys.platform` / `os.name` 猜宿主参数，统一入口在 [tests/scripts/test_runner.py](../../../tests/scripts/test_runner.py)：

- `detect_host_caps([platform_name])`：按宿主返回能力字典（每次返回新字典；`platform_name` 形如 `sys.platform`，仅用于核查与合成验证）。
- `get_host_caps()`：在 `detect_host_caps()` 之上叠加进程环境变量 `MATUM_HOST_CAPS`（JSON 对象）中的**已知字段**；非法 JSON 回退到探测值，未知键忽略。
- `tools/test.py` 启动每个套件子进程前，把最终能力表序列化写入 `MATUM_HOST_CAPS`；若该套件 `meta.json` 声明 `"host_caps": { ... }`，先在基础表上应用该覆写（只接受下表字段，非对象忽略）。

| 字段 | 含义 | Windows | macOS（Darwin） | 其它 POSIX（Linux 等） |
| --- | --- | --- | --- | --- |
| `host_os` | 宿主类别 | `windows` | `darwin` | `linux` |
| `object_format` | 目标文件格式 | `coff64` | `macho64` | `elf64` |
| `asm_syntax` | 生成汇编方言 | `masm` | `tatum` | `tatum` |
| `obj_ext` | 目标文件后缀 | `.obj` | `.o` | `.o` |
| `asm_ext` | 汇编文本后缀 | `.asm` | `.s` | `.s` |
| `exe_ext` | 可执行后缀 | `.exe` | 空串 | 空串 |
| `default_abi` | 宿主默认调用约定 | `win64` | `sysv64` | `sysv64` |
| `arg_regs_int` | 整数参数寄存器顺序 | `rcx,rdx,r8,r9` | `rdi,rsi,rdx,rcx,r8,r9` | 同 macOS |
| `entry_symbol` | 入口符号 | `matum_start` | `_start` | `_start` |
| `path_list_sep` | 路径列表分隔符 | `;` | `:` | `:` |
| `shell_argv` | 宿主 shell 前缀 | `["cmd","/c"]` | `["/bin/sh","-c"]` | 同 macOS |
| `bochs_config_dialect` | Bochs 配置方言标记（探测结果由 `tests/scripts/bochs_caps.py` 在运行时提供） | `null` | `null` | `null` |

`meta.json` 覆写示例（把单个套件钉在指定取值，用于跨宿主合成验证；未声明时只用宿主检测值）：

```json
{
  "name": "example",
  "description": "...",
  "host_caps": { "host_os": "linux", "asm_syntax": "tatum" }
}
```

- Windows 取值与改造前的硬编码逐项一致（`EXE_EXT` 亦由能力表派生），Windows 侧行为不变。
- 汇编文本断言助手（[tests/scripts/test_runner.py](../../../tests/scripts/test_runner.py)）只识别各宿主语法的等价形态，不改变原断言的判定内容与强度：
  - `asm_has_public(asm, sym)`：`PUBLIC sym` / `global sym` / `matum_public(sym)`；
  - `asm_has_extern(asm, sym)` / `asm_has_extern_fn(asm, sym)`：`EXTERN sym:` / `EXTERN sym:PROC` 与 `extern sym`；
  - `asm_func_label(asm, sym)`：`sym PROC` 与 `sym:`；
  - `asm_func_body(asm, name)`：MASM `sym PROC … ENDP` 与 Tatum `sym:` 至空行（两者先试 `name` 再试 `matum_fn_name(name)`）；
  - `asm_mem(size, addr, syntax=None)`：MASM `qword ptr [rbp + 16]` 与 Tatum `qword [rbp + 16]`（`syntax` 缺省取 `get_host_caps()["asm_syntax"]`）。
- 各套件把既有断言迁移到上述助手归 `MAC-04`/后续任务卡；迁移不得放宽断言强度、不得借机新增 `skip`。

---

## 6. 阶段五：两段式收口、文档同步与提交（Deliver & Commit）

1. **第一段（代码冻结与唯一一次全量验证）**：
   - 代码与受控技术文档改动冻结后，跑 **1 次** `python tools/verify.py`（改 L2/双前端时加 `--bootstrap`），记录真实实测数字；通过后自动写入 gitignored `.verify_stamp.json`。
2. **第二段（Handoff 同步与秒级门禁复验，严禁重跑全量）**：
   - 更新任务卡验收段、补写 `.ai/sessions/SESSION-YYYYMMDD-XX.md` 并将未修问题记入 `tracking/bug-log.md`；**日常任务不再手工改写 [development-status.md](../../development-status.md) 或 `development-log.md`**（仅大阶段里程碑切换或发版时更新）；
   - 对改动的受控文档用 `python tools/doc_version.py --bump <files>` 升版 `+0.1`（同批提交，禁止连升两级）；
   - 运行 `python tools/gen_ai_index.py` 自动刷新 `.ai/*/INDEX.md` 与 `.ai/STATUS.md`；若存在本地 `docs/site/`，执行 `python tools/gen_docs_site.py`；
   - 运行 `python tools/verify.py --gates-only`（秒级复验全部文档/版本锁/索引/预算/站点门禁，退出码 `0`）；即使再次执行 `python tools/verify.py`，只要代码/测试与上游工具链指纹未变也会自动打印 `[SKIP]` 复用结果；
   - 播放完成提示音：`python tools/notify.py --type done`（仅播放，无需写入任务卡或交接记录）。
3. **授权提交与推送（Commit & Push）**：
   - 向用户汇报改动清单、实测证据、剩余风险与未验证面；
   - **仅在获得用户明确许可后**执行 `git add` / `git commit`（提交信息遵循 `<type>(<scope>): <ANCHOR> <subject>`，由 `.githooks/pre-commit` 与 `.githooks/commit-msg` 自动拦截，严禁使用 `--no-verify`）；
   - **推送远程（Push）**同样属红区动作，须获明确许可；涉及三仓联动改动时按 **`tatum → matum → atalanta`** 自底向上顺序推送，避免下游拉取到未发布的上游契约。
