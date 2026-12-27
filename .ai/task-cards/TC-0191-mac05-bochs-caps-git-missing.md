---
card_id: TC-0191
title: MAC-05 Bochs 配置方言探测与 git 工具缺失错误映射
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-20, FR-28, NFR-03]
related_adr: [ADR-0054]
related_task: [TC-0184, TC-0190]
---

# TC-0191 MAC-05 Bochs 配置方言探测与 git 工具缺失错误映射

## 目标

按 `docs/plan/macos-hosted-target-plan.md` 的 `MAC-05` 切片修复两类宿主相关失败：① `tests/rom8086/`（以及共用 Bochs 默认配置的 `tests/x64_os/`）把 Bochs 3.1 方言写死——`port_e9_hack: enabled=1, all_rings=1` 在 Bochs 2.7 报 `wrong # args`，且 macOS Homebrew Bochs 2.7 为调试器构建（`-q` 仍停在 `<bochs:1>` 提示符，不喂继续命令即退出），导致所有 Bochs 执行类用例无输出；改为运行时能力探测生成最小可解析配置并自动继续执行。② POSIX 平台层 `platform_run_capture()` 把 `execvp` 失败折叠成子进程 `_exit(127)`，`fetch.c` 的 `git_err(rc>0)` 误报 `git command failed` 而非断言期望的 `git is not available`；改为经 CLOEXEC 错误管道上报 exec 失败并返回 `-1`，两平台同判。

> 授权依据：用户 2026-12-28 指令「继续」；`TC-0190`（MAC-03）同日完成；`ADR-0054` 已 `Accepted`。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-05`：「`tests/rom8086/` Bochs 配置生成与能力探测；`git` 工具发现错误映射实现 + `tests/git/`」；验收判据：「Bochs 配置探测失败时回退到本机可解析的最小配置（禁用 `port_e9_hack` 的等价路径或跳过仅该项而用例仍有真实执行验证）；`MATUM_GIT` 不存在时错误文案与断言一致，两平台同判」。
- 同文件 §2.2 失败归因表：`rom8086` 8 条 Bochs 执行用例根因「本机 Bochs 2.7 不识别 `port_e9_hack: enabled=1, all_rings=1`（`wrong # args`），配置生成不探测能力」；`git` 1 条根因「`MATUM_GIT` 指向不存在路径时实际报 `git command failed`，期望 `git is not available`」。
- 本机探针（2026-12-28，Bochs 2.7 Homebrew）：
  - `tests/rom8086/test.py` 生成的配置第 3 行 `port_e9_hack: enabled=1, all_rings=1` → `PANIC<< ...:3: port_e9_hack directive: wrong # args.`（`strings bochs` 仅见 `port_e9_hack: enabled=%d`）。
  - 改为 `port_e9_hack: enabled=1` 后配置通过；但 `bochs -q -f cfg` 打印 `Next at t=0` 与 `<bochs:1>` 调试器提示符后因 stdin EOF 退出，E9 无输出；追加 `-rc <file含 c>` 后 ROM 正常执行，`MATUM-SMOKE` 从管道可读（`bochs --help` 含 `-rc filename execute debugger commands stored in file`）。
  - `src/platform/macos/platform_macos.c`、`platform_linux.c` 的 `platform_run_capture()`：子进程 `execvp` 失败 `_exit(127)`；`src/fetch.c:475` `git_err()` 仅在 `rc < 0` 返回 `git is not available`。
- `tests/git/test.py` `git/matum_git_missing`：`MATUM_GIT` 指向不存在路径，期望输出含 `git is not available`。

## 变更级别与理由

**L1**：① 只改测试驱动脚本与新增 `tests/scripts/bochs_caps.py`（不改断言与期望值，不新增 skip）；② 平台层 `platform_run_capture()` 单函数内部错误上报语义修正（不改公开契约/CLI/IR），两 POSIX 平台文件对称修改。`docs/09-operations.md` 与 `docs/plan/status.md` 文档同步。

## 加载的上下文

- [x] `AGENTS.md`、`docs/plan/macos-hosted-target-plan.md` §2.2、§4、§5
- [x] `tests/rom8086/test.py`、`tests/x64_os/test.py`、`tests/git/test.py`
- [x] `src/platform/macos/platform_macos.c`、`src/platform/linux/platform_linux.c`、`src/fetch.c`（`git_err`/`find_git`）
- [x] `.ai/handoff-practices.md`、`docs/09-operations.md` §已知坑表

## 允许改动的文件（白名单）

- `tests/scripts/bochs_caps.py`（新增）
- `tests/rom8086/test.py`、`tests/x64_os/test.py`（仅 Bochs 配置生成与启动参数）
- `src/platform/macos/platform_macos.c`、`src/platform/linux/platform_linux.c`（仅 `platform_run_capture()`）
- `docs/09-operations.md`（Bochs 2.7 方言/调试器继续执行坑位一行，升版）
- `docs/plan/status.md`
- `.ai/task-cards/TC-0191-mac05-bochs-caps-git-missing.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-03.md`、`.ai/sessions/INDEX.md`
- `.ai/handoff-practices.md`、`.ai/bug-log.md`
- `docs/site/`（生成物）

## 明确禁止

- 不改 `src/backend/**`、`src/ir/**`、`src/main.c`、`src/fetch.c`、`src/platform/windows/**`。
- 不改任何测试的期望值、断言强度或跳过条件（验收明确「用例仍有真实执行验证」）。
- 不改 `tests/rom8086/*.mtm`、`tests/x64_os/kernel/**`、`tests/x64_os/boot/**` 夹具。
- 不触碰兄弟仓 `tatum`/`atalanta`。
- 未获授权不执行 `git add` / `git commit` / `git push`。

## 设计方案（五要素）

1. **改动点与文件**
   - `tests/scripts/bochs_caps.py`（新增，纯 stdlib）：
     - `probe_bochs(bochs_path, cache_dir)` / `get_bochs_caps(bochs_path, cache_dir)`（进程内缓存）：返回 `{"e9_line": <str|None>, "needs_continue_rc": bool, "dialect": "all_rings"|"minimal"|"none"}`。
     - `e9_line` 探测：候选依次为 `port_e9_hack: enabled=1, all_rings=1`、`port_e9_hack: enabled=1`；用临时 bochsrc（含 `memory:`、`romimage: file=<不存在路径>` 与候选行）以 `bochs -q -f <cfg>` + `stdin=DEVNULL`、`timeout=3s` 运行；输出含 `port_e9_hack directive`（`wrong # args`/`malformed`）即判该候选不被接受，继续下一候选；首个不报该错误的候选记为 `e9_line`。全部被拒 → `e9_line=None`（回退最小配置，不写该行）。
     - `needs_continue_rc`：解析 `bochs --help` 输出是否含 `-rc ` 选项行（调试器构建）；需要时调用方以 `-rc <file 含 "c\n">` 启动（Bochs 2.7 调试器构建停在 `<bochs:1>`，非调试构建不接受 `-rc`，故按探测结果决定是否追加）。
     - 探针临时目录用 `tempfile.TemporaryDirectory`，不落仓库。
   - `tests/rom8086/test.py`：`run_rom()` 的 `lines` 中 e9 行改为 `caps["e9_line"]`（None 则省略该行）；`bochs` 启动参数在 `caps["needs_continue_rc"]` 为真时追加 `["-rc", <workdir>/<tag>.rc]`（写入 `c\n`）。`run_rom` 增加 `caps` 参数或模块级缓存（`get_bochs_caps` 自带缓存，调用点零改动即可）。其余判定/超时/过滤逻辑不变。
   - `tests/x64_os/test.py`：`boot_and_drive()` 的 `port_e9_hack` 行同样取自 `bochs_caps.get_bochs_caps(BOCHS, tmp)`，启动参数按需追加 `-rc`（每 `boot_dir` 独立 rc 文件，避免 5 路并发互写）。串口 socket 驱动与断言不变。（本卡只修 Bochs 启动方言/继续执行；`x64_os` 的构建步骤在 macOS 仍受 `--object-format=win64` 缺失阻塞，归 `MAC-04`，本卡不宣称 `x64_os` 转绿。）
   - `src/platform/macos/platform_macos.c` + `src/platform/linux/platform_linux.c`：`platform_run_capture()` 增 `pipe(errpipe)` + `fcntl(errpipe[1], F_SETFD, FD_CLOEXEC)`；子进程 `execvp` 失败时 `write(errpipe[1], &err, sizeof(err))` 后 `_exit(127)`；父进程先读 `errpipe[0]`：读到完整 `int` 即 `waitpid` 收割后返回 `-1`（exec 失败 = 工具不可用）；读到 EOF 才进入原有 stdout/stderr 读取循环；所有返回路径关闭 `errpipe` 两端。
   - `docs/09-operations.md`：坑表新增一行（Bochs 2.7 `port_e9_hack` 方言与调试器 `-rc` 继续执行）。
   - `.ai/handoff-practices.md`：速查索引新增一行（症状→判据→处理）。
   - `docs/plan/status.md`：§1 记录本卡实测与 `rom8086`/`git` 转绿；§2 登记 Linux 平台层未实跑。
2. **技术取向**：Bochs 差异用**运行时能力探测**（配置探测 + `--help` 选项探测）而非版本号字符串匹配，兼容 Windows Bochs 3.1 与本机 2.7；探测失败自动回退到不含 e9 行的最小可解析配置（调用方仍真实启动 Bochs）。git 错误映射修在平台原语 `platform_run_capture` 的「进程未能启动」语义，`fetch.c` 零改动，两 POSIX 平台同构。
3. **兼容性与影响面**：
   - 不变：Windows 上 Bochs 3.1 接受首个候选 `enabled=1, all_rings=1`，配置文本与启动参数与改前逐字节一致（`--help` 无 `-rc` 时不追加）；`tests/git` 其余 7 条断言与期望不变；`fetch.c`/`git_err` 不改；`platform_run_capture` 成功路径返回值与输出缓冲语义不变。
   - 改变：POSIX 上工具无法 exec 时 `platform_run_capture` 返回 `-1`（原为子进程退出码 `127`）；`rom8086`/`x64_os` 在 Bochs 2.7 上生成 `port_e9_hack: enabled=1` 并按需追加 `-rc`。
   - 未验证面：Linux 平台层 `platform_run_capture` 改动本机无法实跑（与 macOS 同构、仅编译审查）；Bochs 3.1 的 `--help` 不含 `-rc` 的假设按现有 3.1 行为与 Windows 基线（`rom8086` 8/16→预期 16/16 由 Windows 侧复核）记录；`x64_os` 真正转绿待 `MAC-04`。
   - 风险：调试器构建下 `-rc` 的 `c` 命令在 `Next at t=0` 后立即继续；若 Bochs 非调试构建但 `--help` 含 `-rc` 文本会误判——按本次 `bochs --help` 原文（仅调试构建列出 `-rc`）与选项语义判断概率极低，误判时 bochs 会报未知选项而非静默错判。
4. **被否决方案与理由**
   - **否决 B：按 Bochs 版本号硬编码方言（`< 3.0` 用 `enabled=1`）。** 版本字符串解析脆弱（Homebrew 2.7 与发行版 2.7 构建选项不同、3.x 也可能回退方言）；计划要求「能力探测」。
   - **否决 C：在 `run_rom` 里遇到配置错误再重试整轮（先跑失败再换配置重跑）。** 每用例多一倍 Bochs 启动耗时且掩盖错误；改为一次性探测 + 进程内缓存。
   - **否决 D：改 `fetch.c` 的 `git_err()` 把 `127` 也判成 `git is not available`。** git 自己也可能以 127 退出，语义混淆；应按「工具能否启动」在平台层区分，`git_err(rc<0)` 契约不动。
   - **否决 E：在 `platform_find_git()` 里预检 `MATUM_GIT` 路径存在性并返回空串。** 只覆盖 `find_git` 一处且 `find_git` 空返回值没有既定语义（`execvp("")` 仍失败），不如在原语上报 exec 失败，对所有工具一致。
   - **否决 F：删掉 `port_e9_hack` 行并在 2.7 上改用调试器日志/串口取证据。** 改动面涉及全部 ROM 夹具输出路径；`enabled=1` 实测可用，禁用仅作探测全失败时的最小配置回退。
5. **验证方式与期望值来源**
   - 红阶段（改前）：`python3 tools/test.py --compiler build/debug/matumc -c rom8086,git` → `rom8086` 8/16、`git` 7/8（`git/matum_git_missing` 实际输出 `git command failed`）；手工 `bochs -q -f <rom8086配置>` 含 `port_e9_hack directive: wrong # args`。
   - 绿阶段（改后）：同上命令 → `rom8086` **16/16 PASS**、`git` **8/8 PASS**；`python3 -c` 打印 `bochs_caps.get_bochs_caps(<bochs>)` 得 `e9_line='port_e9_hack: enabled=1'`、`needs_continue_rc=True`；`git/matum_git_missing` 输出含 `git is not available`。
   - Debug/Release 构建通过（平台层改动后 `python3 tools/build.py`、`python3 tools/build.py -c release`）。
   - 回归：`basics`/`outpath`/`panic`/`fetch` 等既有全绿套件不变；全量口径见 `status.md`。
   - 文档门禁五项全绿。

## 测试计划（先于实现填写）

- **豁免新增用例的理由**：本卡修复既有失败用例（`rom8086` 8 条、`git` 1 条），不新增用例；Bochs 能力探测由 `rom8086` 真实 Bochs 执行用例（smoke 等）与 `x64_os` 启动路径覆盖；POSIX `platform_run_capture` exec 失败分支由 `git/matum_git_missing` 覆盖（macOS 实跑，Linux 登记未验证面）。
- 红命令：`python3 tools/test.py --compiler build/debug/matumc -c rom8086,git`。
- 绿命令：同红命令 + 全量 `python3 tools/test.py --compiler build/debug/matumc`（口径入 `status.md`）。
- 不可本机验证：Linux 宿主 `platform_run_capture()` 与 Bochs 3.1 方言分支（Windows 基线由既有 16/16 回归保证，改动在首个候选取值上与改前逐字节一致）。

## 验收

- [x] 红阶段证据记录
- [x] `rom8086` 16/16、`git` 8/8（macOS 实测）
- [x] Debug/Release 构建通过
- [x] 既有全绿套件无回归；全量口径入 `status.md`
- [x] 文档同步（09-operations 升版、handoff-practices、status、本卡、会话、索引）

## 需要同步的文档

- [x] `docs/09-operations.md`
- [x] `docs/plan/status.md`
- [x] `.ai/handoff-practices.md`
- [x] `.ai/task-cards/TC-0191-mac05-bochs-caps-git-missing.md`、`.ai/task-cards/INDEX.md`
- [x] `.ai/sessions/SESSION-20261228-03.md`、`.ai/sessions/INDEX.md`
- [x] `docs/site/`

## 实际改动 / 偏离项（完成后填写）

- `tests/scripts/bochs_caps.py`（新增）：`_run_capture` 以 `rc=None` 表示进程无法启动（区别于配置被拒与超时），`_probe_e9_dialect` 用 `cwd=tmp` 运行探针（不污染仓库）且启动失败返回 `(None, "unavailable")`；`_probe_needs_continue_rc` 用 `bochs --help` 匹配 `-rc`；`get_bochs_caps` 按 `realpath` 进程内缓存。
- `tests/rom8086/test.py`、`tests/x64_os/test.py`：配置 e9 行与 `-rc` 继续脚本按探测结果生成（`x64_os` 每 `boot_dir` 独立 rc；`rom8086` 每用例独立 rc，`main()` 预探一次防线程并发重复探测）。
- `src/platform/macos/platform_macos.c`、`src/platform/linux/platform_linux.c`：`platform_run_capture()` 增加 `FD_CLOEXEC` `errpipe`，`chdir`/`execvp` 失败写 `int` 标记并 `_exit(127)`，父进程读到标记即收割返回 `-1`；新增 `#include <errno.h>`（读端 `EINTR` 重试）。
- 文档：`docs/09-operations.md` 0.20→0.21；`.ai/handoff-practices.md` 新增 2 行；`docs/plan/status.md` 0.176→0.177（MAC-05/MAC-03 条、§2、§2.1，MAC-01/02/TC-0182 归档到 `development-log.md` 0.6）。
- 偏离项：无（白名单内）。注意：探针初版在「bochs 路径不存在」时把启动失败当配置通过误报 `all_rings`，已改为 `rc is None → unavailable` 并记录实测（`/usr/local/bin/bochs` → `minimal`/`needs_continue_rc=True`；不存在路径 → `e9_line=None`）。红/绿/全量实测见 `SESSION-20261228-03.md` 与 `docs/plan/status.md` §2.1。
