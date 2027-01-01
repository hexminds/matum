---
title: Matum 构建与运维
doc_id: OPERATIONS
version: 0.32
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 构建与运维

本文件是"怎么把东西跑起来"的唯一出处：环境、命令、产物、已知限制、回滚。流程规则见 `process/`，不在此重复。

## 1. 环境要求

| 组件 | 要求 | 验证命令 |
| --- | --- | --- |
| Windows 10/11 x64 | Windows 构建、自举与运行测试平台 | — |
| Linux x86_64 | GCC/CMake 构建 C11 stage0；Tatum 原生语法生成普通目标与 freestanding ELF64；Tatum 与 `tatum-link` 用于 L1/L2 自举 | `gcc --version`、`cmake --version`、`tatum --help` |
| macOS x86_64（Darwin） | 已立项为一等 hosted 目标（ADR-0054，2026-12-27 接受；Tatum `macho64` + Darwin 运行时），按 `docs/plan/macos-hosted-target-plan.md` 的 `MAC` 切片实施中：可构建 `matumc` 并运行全量套件（含 Bochs 执行的 `rom8086`），夹具平台化与 L2 固定点已打通，CI 已加 macOS x86_64 job；`verify.py --bootstrap` 收口复验待 MAC-14，**未落地前不得宣称可用**；实测基线见 `development-status.md` §1、§2.1 | `uname -m`、`sw_vers` |
| Visual Studio 2022+（含 C++ 工作负载） | 需要 `cl`、`ml64`、`link`；本机实测 VS 18 Enterprise / MSVC **14.52.37025**（2026-12-10；此前为 14.51.36231，VS 自身更新后已升版） | `python tools/doctor.py` |
| Windows SDK | 提供 `rc`、`mt` 与链接库；本机实测 10.0.26100 | `where rc` |
| CMake | ≥ 3.21（本机 4.3.1-msvc1） | `cmake --version` |
| Ninja | 构建默认生成器；缺失时回退 VS 生成器（可能触发 MSBuild 的环境变量重复键问题） | `ninja --version` |
| PowerShell | Windows 端仅 `tools/build.py` 探测 VS 环境时经 `Launch-VsDevShell.ps1` 使用；测试框架与全部 46 套件已纯 Python 3 化（TC-0182），不再依赖 `pwsh` | — |
| Python | ≥ 3.10（Win/Linux/macOS 三平台一致；构建、测试、自举与文档门禁统一使用纯 Python 3 标准库；各平台编译环境最低版本详见 [process/build-environment-requirements.md](../process/build-environment-requirements.md)） | `python --version` |
| Node.js | ≥ 18（仅测试报告需要） | `node --version` |

Windows 端 `tools/build.py`、`tools/doctor.py`、`tools/test.py`、`tools/bootstrap.py` 与 `tools/verify.py` 均通过 `vswhere.exe` + `Launch-VsDevShell.ps1` 原生跨 shell 自动加载 MSVC 与 Windows SDK，并自动把 `<repo>/src/lib` 追加到 `MATUM_LIB_PATH`（历史 `.ps1` 脚本已全部移除，对齐 `tatum`）。

## 2. 常用命令

| 目的 | 命令 |
| --- | --- |
| **环境体检（推荐首次运行，1 秒排雷）** | `python tools/doctor.py`（支持 `--json` / `--strict`） |
| **跨平台统一验证（全量 / L2 自举 / 快测 / 纯文档）** | `python tools/verify.py`、`python tools/verify.py --bootstrap`、`python tools/verify.py --fast`、`python tools/verify.py --docs-only` |
| **跨平台并发测试（默认 6 workers）** | `python tools/test.py`、`python tools/test.py --fast`、`python tools/test.py -c basics,arrays` |
| **自举与固定点验证（L2 / 全量）** | `python tools/bootstrap.py --mode l2`、`python tools/bootstrap.py --mode all` |
| 跨平台构建 Debug（推荐，自动加载 MSVC 环境 + Ninja preset） | `python tools/build.py` |
| 跨平台构建 Release | `python tools/build.py -c release` |
| 跨平台构建 Debug + Release | `python tools/build.py -c both` |
| 跨平台构建并跑测试（Windows） | `python tools/build.py -c release --test` |
| 清理指定 preset 目录并重建 | `python tools/build.py -c debug --clean` |
| Linux native 与 NASM 兼容路径集成回归 | `python3 tests/bootstrap_linux/test.py` |
| 构建 Linux C11 stage0 | `cmake --build build/debug` |
| Linux 普通目标、freestanding ELF64 与 SysV C ABI 互操作回归 | `PATH="<Tatum bin>:$PATH" MATUM_COMPILER=build/debug/matumc python3 tests/freestanding/test_linux.py` |
| 文档一致性 | `python tools/check_docs.py`（`--selftest` 自检） |
| 文档版本锁 | `python tools/doc_version.py --check` |
| 文档站点生成 | `python tools/gen_docs_site.py`（产物在 `docs/site/`，不入库） |
| 提示音 | `python tools/notify.py --type done`（`attention` / `fail`） |
| 获取与校验依赖闭包 | `matumc --manifest <manifest.toml> --fetch` 获取并校验源树，缓存位于根项目；`matumc --manifest <manifest.toml> --verify-lock <matum.lock>` 只读检查已有源树清单和锁，不获取依赖。两者均可用 `--registry <dir>` 指定镜像 |
| 依赖版本求解（只读，不写 `matum.lock`） | `matumc --manifest <manifest.toml> --resolve`（ADR-0042 三层求解与 ADR-0043 声明序 BFS 闭包；跨层冲突报错且不回溯，逐行 `resolved=<alias> id=... version=... source=... checksum=...`，见 `low-level-design.md` §7） |

构建产物：`python tools/build.py`（`CMakePresets.json`）固定在 `build/debug/matumc[.exe]` 与 `build/release/matumc[.exe]`（Windows/Linux/macOS 统一 Ninja 单配置扁平布局）。测试报告写在 `tests/test_reports/{results.json,report.html}`（gitignore）。

Atalanta 用户对象可用 `matumc --target=x64-freestanding --user-program -c user.asm -o user.obj user.mtm`。
静态镜像请求使用 `--format=kex --static --pie=no --no-relocations --entry=_start`。
需要支持静态 KEX 的 Tatum 链接器。Matum 使用 `--target=kex --image-base=0x8000000000 -e _start`，基址符合 Atalanta 加载范围。

### 2.1 构建与测试配置绑定策略（Debug vs Release）

核心原则：**构建与测试显式绑定（Build–Test Pairing），杜绝隐式猜测。**

| 入口 / 场景 | 构建配置 | 测试使用的编译器 | 说明与目的 |
| --- | --- | --- | --- |
| `python tools/verify.py --bootstrap`（T4） | `release`（MSVC `/O2`） | 显式 `--compiler build/release/matumc[.exe]`，并用同一份构建 L2 `stage1` | **性能基线与双前端对比唯一口径**；即使本地存在 `build/debug/matumc[.exe]` 也不会混用 |
| `python tools/verify.py`（T3）/ `--fast`（T2）/ `--category`（T1） | `debug` | 显式 `--compiler build/debug/matumc[.exe]` | 日常开发增量构建最快、保留断言与完整调试符号，杜绝误测到旧的 `build/release/matumc[.exe]` |
| 独立运行 `python tools/test.py` | 不触发构建 | 默认自动探测（`--compiler` > `MATUM_COMPILER` > `.matum.local.json` > `build/` 产物） | 调试 C11 时用；做跨前端耗时对比时须显式传 `--compiler build/release/matumc[.exe]` |
| `python tools/bootstrap.py --mode l2` | 默认 `release`（`--debug` 切换） | L2 产物 `l2_stage1/2/3` 无 Debug/Release 区分 | 打印每轮 `[TIME] L2 stage1/2/3` 与 `bootstrap total` |

- **耗时基线采集**：`tools/verify.py` 末尾统一打印 `=== 耗时汇总 ===`（含 `build matumc`、`C11 test`、`L2 bootstrap (s1+s2+s3)`、`L2 test`、`TOTAL`）。
- **原始报告不入库**：`tests/test_reports/{results.json,report.html}` 维持 gitignore；里程碑级的汇总数字记录于非受控看板 `tracking/perf-baseline.md`。

## 3. 首次配置

首次执行 CMake 配置（例如运行 `python tools/build.py`）时，`CMakeLists.txt` 会自动在本地仓库设置 `git config --local core.hooksPath .githooks`（支持常规克隆与 `git worktree`；若已有自定义 `core.hooksPath` 则保留不覆盖；在 `CI` 环境变量下或传入 `-DMATUM_INSTALL_GIT_HOOKS=OFF` 时跳过）。

若在运行 CMake 之前只提交文档/脚本，或需要检查钩子状态，可使用纯 Python 标准库脚本或克隆参数：

```powershell
python tools/doctor.py                # 一键体检工具链、SDK、hooks 与 tatum 能力
python tools/setup_hooks.py           # 配置 core.hooksPath = .githooks（不覆盖自定义值）
python tools/setup_hooks.py --check   # 只检查是否已配置为 .githooks
# 如需覆盖本机 tatum/nasm/bochs 等路径（不入库，无需改系统 PATH）：
Copy-Item .matum.local.example.json .matum.local.json
python tools/verify.py --fast         # 跨平台构建 + 快速回归
```

也可在克隆时直接启用：`git clone -c core.hooksPath=.githooks <url>`。

## 4. 已知限制与坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `CMakeCache.txt is different than the directory ...` | 仓库被移动/改名过，`build/` 里留着旧绝对路径；或换了生成器 | 清空对应预设目录后重建（`python tools/build.py -c debug --clean`） |
| `The C compiler identification is unknown`，报错里的路径指向 `...\MSVC\<旧版本号>\bin\Hostx64\x64\cl.exe`，该文件已不存在 | **VS 自身升级**换掉了 MSVC 目录（2026-12-10 实测 14.51 → 14.52），`build/CMakeCache.txt` 仍钉着旧编译器绝对路径。与上一行同源：缓存里的绝对路径过期，只是触发源不是仓库搬家 | `python tools/build.py -c debug --clean` 后重建。判定方法：`grep CMAKE_C_COMPILER build/debug/CMakeCache.txt`，路径不存在即命中。换编译器版本后重建即可用 `python tools/bootstrap.py --mode all` 复验固定点 |
| `No CMAKE_C_COMPILER could be found` 或 `rc ... no such file` | `vcvars64.bat` 靠 `reg.exe` 定位 Windows SDK；`reg.exe` 不可用时只导入 MSVC 部分，`INCLUDE`/`LIB` 缺 ucrt/um，`PATH` 缺 `rc` | `setup_env.ps1` 已改为**直接扫描文件系统**补齐 SDK（不依赖注册表），并在缺件时明确报错。若仍失败，按提示安装 SDK 组件 |
| `The C compiler identification is unknown` + MSBuild 报 `MSB6001`（关键字 `HTTPS_PROXY` 与 `https_proxy` 重复） | 默认 `Visual Studio ...` 生成器走 MSBuild（.NET），遇到环境里仅大小写不同的重复变量会抛异常 | `build.ps1` 已优先使用 **Ninja** 生成器（不经过 MSBuild）。若机器上没有 `ninja`，脚本会警告并回退默认生成器 |
| 测试因宿主机安全策略中断（大量临时文件删除被拦） | 运行环境对批量删除有护栏 | **已不再中断**（TC-0004）：清理失败只打印一次 `[warn]` 并继续，用例判定不受影响；代价是 `tests/_test_tmp` 留残留，可手工清理 |
| `.\bootstrap.ps1` 报 `Clean INCOMPLETE: tests\_test_tmp` 后仍继续 | 白名单清理按项容错，被宿主删除配额拦下的项会登记失败并 `exit 1`；自举侧只警告不阻断（产物会覆盖写） | 属预期行为（BUG-008）。要真正清干净就手工删 `tests/_test_tmp`，或用 `.\bootstrap.ps1 -NoClean` |
| `.\bootstrap.ps1` 在 `stage1` 清理处抛 `Remove-Item: missing path operand` | 旧实现用逗号列表作位置参数，在部分包装层下丢参（BUG-005） | 已改为逐条 `-LiteralPath`；若仍复现，检查是否运行的是未更新的脚本副本 |
| 中文输出乱码 | 控制台编码 | `test.ps1` 已设 `[Console]::OutputEncoding = UTF8`；`--tokens` 对控制字符转义 |
| Windows 上非 ASCII 路径/命令行参数/环境变量取决于系统区域设置（ACP），换机器或换区域可能乱码/打不开文件 | 现状：Windows 目标仍调用 `*A` 文本接口（编码为 ANSI 代码页，中文 Windows 为 CP936），`stdio_win.mtm` 另以 `SetConsoleOutputCP/SetConsoleCP(65001)` 切控制台代码页，两套编码并存（ADR-0055 背景 3/4） | ADR-0055 已 Accepted：S1 起 `std.sys` 原语面统一 UTF-8，`sys_win` 内部全部切 `*W` 并在边界严格 `UTF-8 ↔ UTF-16LE` 转换（非法编码返回 `InvalidEncoding`，不静默替换）；S4 完成 Windows `*A→*W` 全量切换与 Windows 实机 `python tools/verify.py` 验证前，不得宣称 Windows 文本编码已修复。S1 验收用例的跨平台文本路径/argv/环境/重定向探针随切片补齐 |
| 全量总数比平常少 10 个（`bootstrap` 显示 10/10 而不是 20/20） | `bootstrap/stage1.exe` 不存在，stage1 段被条件跳过。`bootstrap/` 是 `.gitignore` 的可再生产物，清理后就会没有 | `python tools/test.py` 会打 `[warn]`，补全基线请先运行 `python tools/bootstrap.py --mode all` 再重跑 |
| 报 `error: ml64/link exceeded 60000 ms and was terminated` | 外部工具链单步超过上限（默认 60 s）被主动中止（BUG-009 的超时保护） | 放宽：`$env:MATUM_MASM_TIMEOUT_MS = 180000`。**不要**把超时当成"机器慢"——先按下面一行排查是否真的僵死。现象若只出现在**个别**用例上、同文件单独重编只要 2 s，那是一次偶发而不必查代码（见下一行） |
| 全量里**单个**用例报上面的 60 s 超时，套件单独复跑却全过 | 环境偶发：`setup_env.ps1` 里的 `cmd /c vcvars64.bat && set` 会调用被安全策略拉黑的 `reg.exe`；被拦时导出的 `LIB`/`PATH` 可能不全，matumc 于是退回"每次编译都 `call vcvars64.bat`"，偶尔拖满 60 s | 先复跑该套件确认是不是一过性；连续复现才当回归查。根治办法是让 `PATH` 上直接有 `ml64`/`link` 且 `LIB` 非空（`setup_env.ps1` 正常情况下就会这样做），此时 matumc 打印 `skipping vcvars64.bat` 并绕开被拉黑的 `reg.exe` |
| `verify.ps1` 最后打 `VERIFY OK`，但日志里明确写着 `FAILURE: N test(s) failed.` | 曾经的真 bug（BUG-010）：`build.ps1` 调用 `test.ps1` 后不看 `$LASTEXITCODE`，末尾无条件 `exit 0`，`verify.ps1` 被骗 | 已在 TC-0008 修复（`build.ps1` 非零即带原码 `exit`）。**若再次出现**，先看 `build.ps1` 测试调用段是否还在，别去改 `verify.ps1` |
| 同上，但工具链其实是好的（把预算调到秒级做实验时） | 该预算覆盖整条 `cmd /c call build.bat`：`call vcvars64.bat` 的往返 + `ml64` 汇编都算在里面。走回退分支时实测 1.8–2.7 s（2026-11-15，样本 5 次），偶尔一次会超 4 s | 实验时给 ≥ 30 s；`MATUM_MASM_TIMEOUT_MS=4000` 这类紧预算会产出"假挂起"结论。默认 60 s 对单文件编译是够的 |
| 排查"到底走没走 vcvars" | 两条分支的日志不同：跳过时打印 `asm: ml64/link found in PATH, skipping vcvars64.bat`（需要 `--verbose`）；回退时没有这行，且 `find_vcvars` 是靠 `vswhere` 的**全路径**定位，**不依赖 `PATH`** | 想复现回退分支：把 `PATH` 剥成 `C:\Windows\System32;C:\Windows` 并清空 `LIB`，编译仍应成功（已验证） |
| 编出的程序一启动就退出，退出码 `-1073741819`（`0xC0000005`），且**时崩时不崩**；源码里没有指针或递归 | Windows 栈按需提交，序言一次性 `sub rsp, N` 跳过 guard page，写帧底部落进未提交页（BUG-011，TC-0010 已修）。触发门槛：单函数栈帧 ≳ 进入函数时已提交的栈区（6000 条语句 ≈ 48 KB 就稳定复现） | 先看生成的 `.asm` 里该函数的 `sub rsp`：帧 ≥ 4096 时应能看到 `matum_sp<N>` 探测循环，没有就是旧产物，重建即可。若仍崩，用 `cdb -c "sxe av; g" <exe>` 取故障帧——`WARNING: Stack overflow detected` 是同一族的信号 |
| 用例结果里出现 `[TIMEOUT after 60s]` 并判 `FAIL` | 被测程序死循环或等待 stdin（`tests/scripts/test_runner.py` 的运行超时） | 用 `MATUM_RUN_TIMEOUT_SEC` 调整；根因通常是用例本身，别只调大超时。**只有 `limits/test_runaway` 是故意超时**（`TimeoutSec=2`），它的 `FAIL` 意味着超时保护本身坏了 |
| `python tools/test.py` 长时间停在某个用例不前进（既不 PASS 也不 FAIL） | 若仍在跑旧产物/旧脚本，可能是僵死。当前实现已有超时兜底，正常应在 60 s 内给出结论 | 判定顺序：① 看 `matumc` 进程 CPU 是否停在接近 0；② 看 `tests/_test_tmp/<Suite>-<pid>/.matum_masm_*/` 里是否只有 `build.bat` 而没有 `obj`。两条都命中即为挂起，**杀掉自己启动的那个 `matumc` 进程**（不要按进程名批量杀） |
| 跑 `tests/rom8086` 时反复弹出黑色控制台窗口，窗口里持续刷帧信息（BUG-017） | 从没有控制台的父进程（IDE / 桌面端助手）启动套件时，Windows 会为 NASM / matumc / Bochs 的**每一个**子进程新建一个控制台窗口。bochsrc 的 `display_library: nogui` 只管客户机显示，管不到宿主窗口 | `tests/rom8086/test.py` 的 `hidden_console()` 已对三处子进程统一传 `CREATE_NO_WINDOW` + `SW_HIDE`；POSIX 返回空字典，不影响 Linux。**不要**靠删套餐件解决——14 条是 FR-28 唯一的实机执行证据 |
| 弹出标题 `WARNING`、正文 `[CPU0] HLT instruction with IF=0!` 的**模态框**，点「确定」前宿主桌面卡死（BUG-018） | ROM 停机序列 `cli` + `hlt`：IF=0 下执行 HLT 被 Bochs 3.1 判为错误用法，弹模态 MessageBox。它不是 Bochs 主窗口（`MainWindowHandle=0`），也不是 stdout 或控制台窗口，所以 `nogui` / `-q` / stdout 过滤 / `CREATE_NO_WINDOW` 全都不管用 | `smoke_bios.asm` 与 `backend_8086.c` 的 `_halt` 序列已把 `hlt` 换成**等长**的 `nop` 后接 `jmp` 自旋。等长不可省：`data_budget_boundary` 把代码段终点卡在 0xE000，短一字节就会让越界用例放行。若仍见此框，先确认 `build/matumc.exe` 是改动后重建的产物 |
| `tests/rom8086` / `tests/x64_os` 里 Bochs 一启动就退、端口 0xE9 无任何输出：输出含 `port_e9_hack directive: wrong # args`（macOS Homebrew Bochs 2.7；给 `all_rings=1` 时解析报错后 SIGSEGV 退出），或配置通过却停在 `<bochs:N>` 提示符（调试器构建，`bochs --help` 列出 `-rc filename`） | 配置方言与构建形态随 Bochs 版本/构建而不同：2.7 只接受 `port_e9_hack: enabled=1`；调试器构建在 `-q -f <cfg>` 后不自动执行，不喂继续命令就因 stdin EOF 退出 | `tests/scripts/bochs_caps.py` 运行时探测方言与是否需要继续脚本（进程内缓存），两套件据此生成配置并按需追加 `-rc <file 含 c>`（`rom8086`/`x64_os`）。**不要**按版本号硬编码，也**不要**删掉 `port_e9_hack` 或跳过用例（TC-0191） |
| Windows 跑测试时 Bochs 弹标题 `PANIC`（或 `WARNING`）的模态框，套件白等 8 秒后超时（BUG-089） | Windows 版 Bochs 3.1 的 `ask`/`fatal`/`warn` 日志动作都会弹 MessageBox（`fatal` 也会弹 `PANIC` 框阻塞），`CREATE_NO_WINDOW`/`SW_HIDE` 管不到；探测用不存在的 ROM 触发 panic 时每次必弹（BUG-085 只把默认 `ask` 改成 `fatal`，未解决） | 统一使用 `tests/scripts/bochs_caps.py` 的 `SAFE_LOG_LINES`（`panic/error: report`、`warn/info/debug: ignore`），禁用 `action=fatal/ask/warn`；探测改为候选行后放非法指令让配置解析期退出，不引用 ROM；`rom8086/bochs_guard` 守住约定。若仍见弹框，先确认跑的是更新后的测试脚本 |
| POSIX 宿主上 `MATUM_GIT` 指向不存在的路径，报错是 `git command failed` 而不是 `git is not available` | POSIX `platform_run_capture()` 曾把子进程 `execvp` 失败折叠为 `_exit(127)`；`src/fetch.c` 的 `git_err()` 只在 `rc < 0` 时判「工具不可用」 | 已修（TC-0191）：两 POSIX 平台层用 `FD_CLOEXEC` 错误管道上报 exec 失败并返回 `-1`。若复现，先确认跑的是改动后重建的 `matumc`（`python3 tools/build.py`） |
| 非 Windows 宿主上 `tests/x64_os` 构建第 5 步 `tatum-link` 失败（报 `LK013 cannot mix COFF, ELF, Mach-O` 或 PE 引导器无法加载） | `tests/x64_os/kernel/isr.asm` 固定以 `tatum --syntax=nasm -f win64` 汇编出 COFF64；而 `matumc --target=x64-freestanding` 在 macOS/Linux 宿主默认产出 Mach-O/ELF64（SysV ABI）。引导器按 PE64 头映射节并以 Win64 约定调用 `kernel_main` | 已修（TC-0192）：x64_os 在 `object_format != coff64` 的宿主上编译内核时追加 `--object-format=win64`，产出 COFF64 + Win64 ABI；引导器与内核源码不变。手工复现用此参数，不要改引导器去解析 Mach-O |
| macOS Homebrew Bochs 启动 `tests/x64_os` 找不到 BIOS/VGA ROM（`romimage`/`vgaromimage` 文件不存在） | Homebrew 把 ROM 装在 `<prefix>/share/bochs`（如 `/usr/local/share/bochs`），不在 `bin/bochs` 同目录；Windows 安装包则与 `bochs.exe` 同目录 | 已修（TC-0192）：`tests/scripts/bochs_caps.py` 的 `get_bochs_rom_dir(bochs)` 依次探测 `dirname(bochs)`（Windows 首选不变）、`<prefix>/share/bochs`、`/usr/local/share/bochs`、`/opt/homebrew/share/bochs`，取首个含 `BIOS-bochs-latest` 的目录 |
| Tatum 汇编 Mach-O 目标报 `error[OB003]: section name '__data.ro_after_init' is longer than 15 characters in Mach-O` | Mach-O 节名上限 15 字节，`#[section(".xxx")]` 的长节名（如 `.data.ro_after_init`，19 字节）超限；COFF 无此限制 | 非 COFF 宿主改用 ≤15 字节等价节名（`tests/abi/test.py` 的 `DOTTED_DATA_SEC`：`.data.ro_after_init` → `.data.ro_init`，13 字节；仍断言 `section <name>(write, alloc)` 先于数据标签）；不要删节断言或跳过用例（TC-0193） |
| 内联汇编在 Tatum 目标写全局：`mov qword [out1], r12` 在 `-S` 输出为 `mov qword [rel out1], r12`（写 `qword ptr`/`[rip + out1]` 报错） | Tatum 语法不接受 `ptr` 与显式 `rip`；裸 `[sym]` 由内联汇编渲染按宿主改写（MASM 保持 `[sym]`；Tatum 加 `rel`） | 源码写 `mov qword [out1], r12` 即可；断言用 `mov qword \[(?:rel )?out1\], r12` 同时覆盖两种形态（TC-0193） |
| POSIX 宿主上 `sys_exec("cmd /c exit 0")` 返回 127，且输出夹杂 `cmd: not found` 类 shell 诊断 | 非 Windows 没有 `cmd /c`：Darwin/Linux `CreateProcessA` 垫片经宿主 `shell_argv`（`/bin/sh -c`）执行命令串，`sys_exec` 返回被调命令的退出码；缺命令时 POSIX shell 约定 127，诊断写 stderr（被测试运行器并入 stdout） | 夹具按宿主生成副本（`tests/sys_exec/test.py`：去 `cmd /c` 前缀；对不存在程序追加 `2>/dev/null` 隔离 stderr；期望精确值 `0\n7\n127\n1\n1\n8\n109\n115`）；不要放宽为模糊匹配（TC-0193） |
| `#[naked]` 探针写死 Win64 首参寄存器 `rcx`（`mov dword [rcx], eax`）在 SysV 宿主崩溃（`exit=-11`/`-10`） | SysV 默认首参在 `rdi`（`arg_regs_int[0]`），`rcx` 不是首参地址 | 夹具原文保持 Win64；非 Win64 宿主由 `tests/defer/test.py`、`tests/stack_phase/test.py`（以及 `tests/abi/test.py` 的 `sysv64_win64_preserve` SysV 侧）按宿主 ABI 生成副本，用例名与期望值不变（TC-0193） |
| L2 自举编译器（`build/l2_stage1` / `build/compiler_pkg_test`）在 macOS 上 `-o` 直接失败（`cmd /c` 不存在，或 `tatum-link` 报 `kernel32` 类未定义符号） | L2 原仅识别 `8086-rom`/`x64-freestanding`/`linux-x64`，默认汇编与链接写死 Win64 工具链（`cmd /c tatum --syntax=masm -f win64`、`tatum-link -l kernel32`、`-e matum_start --image-base 0x400000`）（TC-0194 前） | 已修（TC-0194）：新增 `--target=darwin-x64`；未显式给 `--target=` 且 `host_is_darwin()`（探测 `/System/Library/CoreServices`）为真时默认选 Darwin，其它宿主默认行为不变。L2 代码生成仍是 Win64 MASM，末尾经 `convert_masm_to_darwin` 转 Tatum 语法（`.data`/`.code`→`section .data`/`section .text`、`EXTERN X:PROC`→`extern X`、`X PROC/ENDP`→`X:`、`lea REG, sym`→`lea REG, [rel sym]`、`DUP(n)`→`times n`）并附加 Darwin Win32 垫片（`_start` 按 LC_MAIN 取 `rdi/rsi/rdx`、`rax=0x2000000+号` syscall、`mmap` 堆、`_posix_spawn` 子进程）；汇编 `tatum --syntax=tatum -f macho64`、链接 `tatum-link -e _start -l system`。Windows/Linux 既有分支字面未改，`--target=linux-x64` 仍出 ELF64。L2 Darwin 的 `SetEnvironmentVariableA` 为返回 1 的桩（不向子进程注入 env），临时目录清理按已知名删除兜底 |

> **历史说明**：早期 `.ps1` 脚本（`build.ps1`、`test.ps1`、`verify.ps1`、`bootstrap.ps1`、`setup_env.ps1`）已于 `TC-0182` 全量迁为纯 Python 3 入口并移除；上表中涉及上述脚本的条目仅作历史故障排查记录保留。

### 4.1 历史记录：在 Windows 上语法检查旧 GAS 生成物（需要 MSYS2 的 as）

本节只记录 2026-11-15 的 GNU as 语法探针，不代表当前 Linux 后端或交付验证。当前 Linux C11 后端使用 Tatum 原生语法；构建和回归命令见 §2，`tests/freestanding/test_linux.py` 覆盖当前交付路径。以下历史方法仅用于复现旧 GAS 输出证据。

前置：MSYS2 的 binutils 里有 `as.exe`（默认路径 `<MSYS2>\usr\bin\as.exe`）。它是 `x86_64-pc-cygwin` 目标，只能做**语法级**检验。

```powershell
. .\setup_env.ps1
$srcs = Get-ChildItem src -Recurse -Filter *.c |
    Where-Object { $_.FullName -notmatch '\\platform\\windows\\' -and $_.FullName -notmatch '\\string\\' } |
    ForEach-Object { $_.FullName }        # docs\reference\string_design 是设计草图，不在 CMake 源码表里
New-Item -ItemType Directory -Force -Path tests\_test_tmp\gascheck\obj | Out-Null
cl /nologo /std:c11 /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isrc\platform /Isrc\platform\linux `
   /Fotests\_test_tmp\gascheck\obj\ /Fetests\_test_tmp\gascheck\matumc_gas.exe @srcs

.\tests\_test_tmp\gascheck\matumc_gas.exe -S -c tests\_test_tmp\gascheck\cf.s tests\control_flow\test_control_flow.mtm
& "$env:MSYS2_ROOT\usr\bin\as.exe" tests\_test_tmp\gascheck\cf.s -o tests\_test_tmp\gascheck\cf.o
# 没设 MSYS2_ROOT 就写完整路径，例如 C:\Users\<你>\Tools\msys64\usr\bin\as.exe
```

把最后两行套在 `tests\**\*.mtm` 上批量跑，就是 2026-11-15 取证的完整做法：**113 个可编译用例零汇编报错**；其余未产出 `.s` 的用例全部是套件声明为 `compile_error` 的用例、其辅助模块、需要 `-L` 的 `libpath` 用例，以及两个未被任何套件引用的遗留文件。

两条边界必须记住：

1. **只是语法**。`as` 是 cygwin/PE 目标，ELF 专有的重定位、`.cfi_*`、`@PLT` 形式没被覆盖（当前发射器只用 `.byte/.long/.quad/.zero/.section/.text/.data/.bss/.globl/.intel_syntax`，都是双方言通用伪指令，风险低但非零）。
2. **链接和运行做不了**。产物调 `malloc/free/memcpy/memset/write/read` 且按 SysV 传参，MSYS2 的 `ld` 只支持 `i386pep/i386pe`，Windows CRT 也没有这些符号（`ld` 实测 `undefined reference to malloc`）。要跑起来仍然只有 Linux 一条路。

### 4.2 用 MSYS2 的 mingw64 GCC 做第二编译器验证

MSVC 是唯一必需工具链（`technology-selection.md` §3），但「同一份源码换个编译器还能编、还能跑全套件」是「代码是标准 C11 而不是 MSVC 方言」的直接证据。GCC 只在验证时用，**不进构建链路**。

前置：MSYS2 装了 mingw64 工具链（`pacman --noconfirm -S --needed mingw-w64-x86_64-gcc`，本机实测 16.2.0）。

```powershell
$msys  = "C:\Users\<你>\Tools\msys64"
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$ninja = "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
$env:PATH = "$msys\mingw64\bin;" + $env:PATH

& $cmake -S . -B tests\_test_tmp\gccbuild -G Ninja -DCMAKE_MAKE_PROGRAM="$ninja" `
    -DCMAKE_C_COMPILER="$msys\mingw64\bin\gcc.exe" -DCMAKE_BUILD_TYPE=Release
& $cmake --build tests\_test_tmp\gccbuild
```

跑套件：根 `test.ps1` 按固定路径探测编译器、没有 `-Compiler` 参数，要跑全量只能临时换产物（**跑完必须还原**）：

```powershell
Copy-Item build\matumc.exe build\matumc-msvc.bak -Force
Copy-Item tests\_test_tmp\gccbuild\matumc.exe build\matumc.exe -Force
# … 跑套件 …
Copy-Item build\matumc-msvc.bak build\matumc.exe -Force
Remove-Item build\matumc-msvc.bak
```

只想跑一套时更省事：各套件脚本**有** `-Compiler` 参数，例如
`.\tests\modules\test.ps1 -Compiler tests\_test_tmp\gccbuild\matumc.exe`。

2026-11-15 取到的基线：**0 error / 22 warning，15 个套件全部 exit 0、130 PASS**；GCC 产物 288 478 字节（MSVC Release 178 176）。22 条警告里 6 条 `-Wunused-function` 是 MSVC `/W4` 不报的（`x64_ir.c` 两处「声明为 `static` 但从未定义」、`parser.c` 三个未调用函数、`irgen.c` 的 `emit_move`），属待清理的死代码，不是错误。

两条边界：**这不是跨平台证据**（目标仍是 Windows/PE、仍走 MASM）；**一次连续全量可能不稳**——2026-11-15T17:40 那次在进入 `modules` 前停滞 5 分钟以上且无进程活动，改为逐套件跑则全部正常，原因未定性，先用逐套件方式。

## 5. 发布

远端为 `https://github.com/hexminds/matum`，CI 配置见 `.github/workflows/ci.yml`（`docs-and-governance` + `build-windows` + `build-linux` + `build-macos`）；无安装包。发布以"可复现的本地产物"为准：

1. `python3 tools/verify.py` 全绿（文档门禁 + 构建 + 全量测试）；改动 L2 / 双前端时加 `--bootstrap`；
2. 记录环境（MSVC/CMake/Windows SDK 或 Darwin/Tatum 版本）到 `development-status.md` 的"最近实测"；
3. 产物：`build/matumc.exe`（Windows）或 `build/debug/matumc` / `build/release/matumc`（POSIX）+ `src/lib/`；
4. 不使用代码签名（已知缺口，见 `security-privacy.md` §3）。

**CI 与远端口径**：CI 由提交 `9053079` 落地，macOS x86_64 job 由 `ADR-0054` 决策 7 授权（TC-0198 / MAC-13）；新增平台 job 或改变门禁判定口径按 `process/change-control.md` 分级处理，必要时新开 ADR。此前「当前无远端、无 CI」与「启用 CI 需新增 ADR」的过时表述已按 `BUG-082` 修正。

## 6. 回滚

| 场景 | 做法 |
| --- | --- |
| 编译产物行为异常 | 回到上一个已知良好的提交重新构建；旧 `.exe` 可并存，无数据迁移 |
| 语言行为变更被否决 | `git revert` 生成新提交；同步把 `traceability.md` 对应行状态退回 `Implemented` |
| 文档门禁误伤（规则过严） | 走 L2 变更修订 `tools/check_docs.py`，**不得**用 `--no-verify` 绕过 |
| 测试用例期望值写错 | 按"测试写错属 TDD 正常修正"处理，在任务卡记录红/绿证据；不得为通过而放宽正确性判据 |

## 7. 备份与恢复

- 仓库为唯一事实源，`build/`、`tests/_test_tmp/`、`tests/test_reports/`、`docs/site/` 均可再生，**不做备份**。
- 自举源码 `matumc.mtm` 与 `src/` 必须同时可构建；只删一侧会导致无法复现固定点（`plan/risks.md` RISK-04）。
- `.ai/` 目录**入库**：任务卡、会话交接、缺陷台账是审计依据，不得 gitignore。

## 8. 运行数字

用例数、套件数、通过率只在 `development-status.md` 维护，且必须由命令实测（`AGENTS.md` §9 规则 2）。本文件不写数字。