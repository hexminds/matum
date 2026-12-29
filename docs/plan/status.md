---
title: Matum 当前状态
doc_id: STATUS
version: 0.192
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-29
source_of_truth: true
---

# 当前状态

本文件是**最新运行数字的唯一出处**（`01-charter.md` §6、RISK-07），体积上限 24 KB。历史实测与变更流水已归档至 [development-log.md](./development-log.md)（append-only）。

## 1. 最近一次实测（2026-12-29）

- **TC-0232 清理 Open 缺陷 BUG-097 / BUG-087 / BUG-088（第一批，4 项剩余 Open）**（2026-12-29，L2；不改既有断言，新增 2 条双前端用例）：红基线：`render("| orphan")` 5s 超时挂死、C11 `datatypes/test_print_int_min` 输出 `-8`、L2 `datatypes/err_cast_to_f64` 无诊断。修复：① `tools/gen_docs_site.py` `render()` 段落分支在 `buf` 为空时消费孤立 `|` 行保证 `i` 前进，新增 `--selftest` 并接入 `tools/verify.py` 文档门禁；② `src/lib/stdio.mtm` `print_i64` 前移、`print_int` 提升 `i64` 后委托 `print_i64`，消除 `INT_MIN` 取负溢出；③ `compiler/src/codegen_x64.mtm` `AST_CAST` 发射入口校验目标类型 tag（仅 pointer/function/integer），报与 C11 逐字一致的 `cast target must be a pointer, function, or integer type`。绿：`python3 tools/verify.py --bootstrap` → **VERIFY OK**，文档门禁 0/0（含 `docs_site --selftest` OK）、C11 全量 **860/860 PASS**（49 套件，Wall 116.8s）、L2 固定点 `l2_stage2 == l2_stage3` （Mach-O SHA-256 `39139E83B324AEA26A95E9255425EFF397BE4239F00C065BC76356112E87702E`）、L2 全量复验 **684/684 PASS**（49 套件，Wall 122.0s）。未验证面见 §2；剩余 Open 4 项（`BUG-093`、`BUG-099`、`BUG-102`、`BUG-106`）。
- *平台化切片与早期实测快照（MAC-03/MAC-04/MAC-04b/MAC-05/MAC-10/MAC-11、TC-0201/MAC-14/MAC-12）按 24 KB 预算已归档至 [development-log.md](./development-log.md)。*
- **TC-0214 / ADR-0056：条件编译属性 `#[cfg]`（`FR-37` / `T-23`，C11+L2 双前端落地）**（2026-12-29，L3；同步 `docs/03-requirements.md` 0.44、`docs/05-high-level-design.md` 0.18→0.19、`docs/06-low-level-design.md` 0.69、`docs/07-traceability.md` 0.108、`docs/plan/roadmap.md` 0.67、`docs/plan/next-phase-plan.md` 0.17；记账 `BUG-106`/`BUG-107`/`BUG-108`（Open））：C11 `src/platform/` 新增 `platform_target_os_name()` 与 `CfgTargetInfo`/`CfgOsKind`/`CfgArchKind`，`src/parser.{h,c}` 新增 `parser_set_cfg_target` 快照、递归谓词求值、顶层连续属性块预扫描与未激活项 token 跳过器（零 AST/符号表副作用）、非顶层错位拒绝钩子，`src/main.c` 解析前注入目标快照；L2 `compiler/src/parser.mtm` 同构实现（新增辅助 `tok_kind` 与 `codegen_x64.mtm:786` 冲突改名 `cfg_tok_kind`），`compiler/src/main.mtm` 目标解析后注入；新增 `tests/cfg/`（45 用例：谓词真值表、同名 struct/函数二选一、未激活 `import` 不加载、跳过器哨兵、`x64-freestanding`/`8086-rom` 目标矩阵、非 cfg 程序 `-S` 汇编与改动前 HEAD 基线 SHA-256 逐字节一致、ADR §5 全部诊断 `compile_error` 负例）。绿：C11 `python tools/test.py -c cfg` → **45/45 PASS**；L2 `python tools/test.py --compiler bootstrap/l2_stage3.exe -c cfg` → **45/45 PASS**；收口 `python tools/verify.py --bootstrap` → 文档/协作门禁全过、Release 构建 OK、C11 全量 **886 PASS / 0 FAIL**（49 套件，Wall 168.1s）、L2 12 模块固定点 OK（Stage2==Stage3 SHA-256 `D44CE724A63C281A8989488AB84E2117CC24C57CBA1485BA8CA442C9C334047B`；改前 `A8C0378B5F377E51FCA0287FA3513CDEC9435AA8743C39CE598937A6A6DE8825`）、L2 全量复验 **692 PASS / 0 FAIL**（Wall 129.1s）→ **VERIFY OK**。未验证面见 §2。

- **Windows 宿主复验批（TC-0211/TC-0212 `sys_win` 首次实跑，修 BUG-103/BUG-104，均 Fixed）**（2026-12-29，L1 单文件缺陷修复 `src/lib/sys_win.mtm`，不改公开契约）：在 Windows 宿主运行 `tests/std_sys` 首跑 **10/12**（`sys_proc_args`、`sys_proc_spawn` FAIL）。① `BUG-103`：`arg_get` 把 `WideCharToMultiByte` 的 `dwFlags` 误写为 `8`（`MB_ERR_INVALID_CHARS`，属 `MultiByteToWideChar` 方向），改为 `128`（`WC_ERR_INVALID_CHARS=0x80`，仅 CodePage 65001 合法），否则 API 报 `ERROR_INVALID_FLAGS` 返回 0、一律误报 `InvalidEncoding`（子夹具 exit 92 连带父夹具多段失败）。② `BUG-104`：`__w_try_append_arg` 引号段内未把字面 `"` 转义为 `\"`，导致 `q"uote` 提前闭合引号段并与后参合并；同批修正 `__sys_spawn_shell` 命令尾巴按 `cmd.exe /d /s /c` 原样包裹外层引号传递（不走 MSVCRT 参数转义，避免内部反斜杠被加倍）。绿（Windows 本机）：C11 `python tools/test.py -c std_sys` → **12/12 PASS**；L2 `python tools/test.py --compiler bootstrap/l2_stage3.exe -c std_sys` → **12/12 PASS**（覆盖 TC-0211 文件/目录/环境/时间与 TC-0212 进程/管道/标准流全部 `sys_win` 分支，含终止码 1 断言）。收口 `python tools/verify.py --bootstrap` 实测结果记入 `SESSION-20261229-04`。未验证面收敛为 `sys_linux` 分支待 Linux 宿主实跑。
- **TC-0212 / ADR-0055 S1（下）：`std.sys` 进程与标准流域原语**（2026-12-29，L2；同步 `docs/06-low-level-design.md` 0.66→0.67、`docs/07-traceability.md` 0.106→0.107、`docs/plan/risks.md` 0.23→0.24；记账 `BUG-100`/`BUG-101`（Fixed）、`BUG-102`（Open））：`src/lib/sys.mtm` 新增 `arg_count`/`arg_get`/`process_exit`/`StdStream`+`std_handle`/`pipe_create`/`spawn_argv`/`spawn_shell`/`wait_process`/`terminate_process`/`close_process` 与 `IO_INHERIT`/`IO_NULL` 哨兵及统一入口校验；`sys_darwin.mtm`（`__NSGetArgc`/`__NSGetArgv`、`_fork`+`_execvp`、`_pipe`、`_waitpid`）、`sys_linux.mtm`（`/proc/self/cmdline` 缓存、`fork`+`execve`+`envp` 合并、`pipe2`、`wait4`）、`sys_win.mtm`（`GetCommandLineW` 解析、`CreateProcessW`、`CreatePipe`、可继承 `SECURITY_ATTRIBUTES`）各自实现；`tests/std_sys` 新增 `sys_child`/`sys_proc_args`/`sys_proc_spawn`/`sys_proc_exit` 夹具，用例 8→12（C11 与 L2 同一套断言）。绿：`python3 tools/test.py -c std_sys` → **12/12 PASS**（9.4s）；`python3 tools/test.py --compiler bootstrap/l2_s3/l2_stage3 -c std_sys` → **12/12 PASS**（7.6s）；`sys_linux.mtm`/`sys_win.mtm` 独立 `-S -c` 语法检查 rc=0。收口 `python3 tools/verify.py --bootstrap` → 文档/协作门禁全过、Release 构建 OK、C11 全量 **808 PASS / 0 FAIL**（48 套件，Wall 113.2s）、L2 12 模块固定点 OK（Stage2==Stage3 SHA-256 `E24DB2CAFBBC32C56C1EA887CE2C31E62EBE041385B683139073CFD610C92CD4`；因 `sys.mtm` 新增导出使 L2 预置合并产物变化，旧值 `6380B3EF…D8600E2`，本卡未改基准值、如实记录待 S3 一次性更新）、L2 全量复验 **632 PASS / 0 FAIL**（Wall 109.4s）→ **VERIFY OK**。未验证面：`sys_linux` 分支未实跑（`sys_win` 已于 Windows 宿主复验通过，见上条）。

- **TC-0211 / ADR-0055 S1（上）：`std.sys` 契约 + `__syscall6` 内建 + 三平台实现 + `tests/std_sys`**（2026-12-29，L2，用户批准启动；同步 `docs/06-low-level-design.md` 0.65→0.66、`docs/07-traceability.md` 0.105→0.106、`docs/03-requirements.md` 0.42→0.43、`docs/05-high-level-design.md` 0.17→0.18、`docs/plan/risks.md` 0.22→0.23；记账 `BUG-093`（Open）、`BUG-094`/`BUG-095`/`BUG-096`/`BUG-098`（Fixed）、`BUG-097`/`BUG-099`（Open））：C11 新增 `IRI_SYSCALL6`/`__syscall6`（7 参、unsafe、`i64`；非 POSIX hosted 目标报 `intrinsic '__syscall6' is only supported on POSIX hosted targets`）与 `platform_sys_file()`（预置库 hosted 8 文件、8086-rom 7 文件）；`src/lib/sys.mtm` 新增 `SysError`/`SysOpenMode` 与 `env_get/env_set/open_file/read_file/write_file/close_file/path_exists/path_remove/dir_create/dir_remove/path_rename/time_ms/sleep_ms`，新增 `sys_darwin.mtm`/`sys_linux.mtm`/`sys_win.mtm`；L2 同步 `__syscall6` 内建与 `__matum_syscall6` 助手、8086 拒绝、清单/导入解析补平台单元与 `core` 模板可见性边、`is_extern_decl` 区分前向声明与 extern（BUG-094）；新增 `tests/std_sys/`（6 夹具 + 2 宿主侧校验 = 8 用例，C11 与 L2 同一套断言）与 `compiler_pkg` 4 条 `__syscall6` 拒绝探针。绿：`std_sys` 8/8、`compiler_pkg` 31/31（C11 debug 与 L2），`sys_exec`（L2）1/1；`python3 tools/verify.py --bootstrap` → 文档/协作门禁全过、Release 构建 OK、C11 全量 **804 PASS / 0 FAIL**（Wall 144.2s）、L2 12 模块固定点 OK（Stage2==Stage3 SHA-256 `6380B3EF4C8D7240FB5EC95C8E98B9B94857AF03352C4146567DBDEE6D8600E2`）、L2 全量复验 **628 PASS / 0 FAIL**（Wall 135.4s）→ **VERIFY OK**。未验证面：`sys_linux`/`sys_win` 分支本机未实跑，见 §2。

- *平台化切片快照（`MAC-03`/`MAC-04`/`MAC-04b`/`MAC-05`/`MAC-10`/`MAC-11`）按 24 KB 预算已归档至 [development-log.md](./development-log.md)。*

- *更早轮次（TC-0179 及以前）实测快照已归档至 [development-log.md](./development-log.md)。*

## 2. 未验证面

- `TC-0214`（ADR-0056）`#[cfg]` 的 `target_os = "linux"`/`"darwin"` 与 `target_arch = "x86"` 分支、C11 `platform_linux.c`/`platform_macos.c` 的 `platform_target_os_name()` 与 L2 `main.mtm` 的 `g_target_linux`/`g_target_darwin` 目标注入仅在 Windows 宿主实跑（含 `x64-freestanding` 与 `8086-rom` 目标矩阵），Linux/Darwin 目标分支未在对应宿主实跑（待复验）；`"uefi"` 为 ADR-0056 预留值，目标未实现前恒不匹配。

- Linux 全量语言套件尚未在 CI 上自动化跑通（见 [toolchain-capabilities.md](../reference/toolchain-capabilities.md)）；`TC-0164` 的 C11 SysV `i128`/`u128` 参数/返回路径已按 `LLD` §3 契约实现，但本机 Windows 宿主仅实跑 Win64 MASM 路径，SysV 路径待 Linux 宿主复验。
- macOS x86_64 hosted 目标已按 ADR-0054（2026-12-27 接受）落地，MAC-14 终态与 `TC-0231` 均在 macOS 11.7.11 宿主实跑 `python3 tools/verify.py --bootstrap` → `VERIFY OK`（C11 858/858、L2 682/682）；计划见 [macos-hosted-target-plan.md](./macos-hosted-target-plan.md)，实测基线见 §1。Windows/Linux 宿主对 `TC-0231` 改动的复验尚未执行（见 §2 末条）。
- `TC-0187`（MAC-07）与 `TC-0188`（MAC-08）的 macOS Darwin 代码生成、运行时与垫片仅在本机实跑；Windows/Linux 未在本机构建/运行（Windows 汇编仅代码审查确认 `op.struct_name` 字段的消费点在 SysV 路径；Linux 发射文本以「临时强制 `CODEGEN_GAS` 开关 + 7 份样例 `-S` 与改前逐字节一致」替代，临时开关已回滚未入库；Linux `gas_file_trailer` 的 `SetEnvironmentVariableA`/`GetTickCount`/`Sleep`/`GetLastError` 与 `CreateProcessA` 合并 envp 改动未实跑，待 Linux CI 复验）。Darwin `CreateProcessA` 经 libSystem `_posix_spawn` 动态导入实现（仅 `call CreateProcessA` 出现时动态化，其余静态 Mach-O）；`sys_exec/exec_and_io` 夹具写死 `cmd /c` 的 macOS 失败已由 `TC-0193` 转绿；剩余 Win32 垫片空桩见 BUG-077 / RISK-29；`tatum-link` 含 `.bss` 时的 `__LINKEDIT` 重叠缺陷仍以 BSS 并入 `.data` 临时规避（已发 `tatum/.ai/inbox/` 交接单，RISK-28）；`MAC-03`/`MAC-05`/`MAC-09` 已收口（见 §1）；夹具平台化（`MAC-04`/`MAC-04b`）已收口（见 §2.1）；L2 前端 Darwin 目标（`MAC-10`）已收口（见 §1），`MAC-11`（`tools/bootstrap.py` Darwin 分支、`compiler_pkg`/`l2_tmp_isolation` 夹具平台化）仍待后续切片。
- `TC-0189`（MAC-09）的内联汇编 Tatum 渲染、路径上限诊断与 `outpath` 后缀长度已在本机实跑；Windows/Linux 未在本机构建/运行（MASM 分支与 `src/main.c` 变参修正按代码审查，Linux GAS 与 Darwin 共用 `is_tatum_target` 判定）。`asm {}` 的 `push r11` 规避与后端自身 5 处 `[rel ..., imm]` 依赖 tatum 修复（BUG-080 / RISK-30，交接单已发）；`freestanding/naked_and_port_io` 的夹具 MASM 立即数后缀（BUG-081）已由 `TC-0192` 收口；本机 `python3 tools/verify.py` 因已知宿主缺口失败（现为 11 条，见 §2.1）。
- `TC-0190`（MAC-03）的宿主能力表与 `meta.json` 覆写约定仅在本机 macOS 实跑；Windows/Linux 宿主上的 `detect_host_caps()` 取值以合成平台表核对与代码审查替代，未在真实宿主实跑（待对应宿主复验）；套件断言迁移已由 `TC-0192`/`TC-0193` 完成（见 §2.1）。
- `TC-0191`（MAC-05）的 POSIX `platform_run_capture()` 错误管道改动在同一份源码镜像应用于 macOS 与 Linux，本机仅实跑 macOS；Bochs 方言与 `-rc` 探测在本机 Bochs 2.7（Homebrew 调试器构建）实跑，Bochs 3.1（Windows）分支未实跑，其首个候选取值与原配置逐字节一致。
- `TC-0192`（MAC-04）的 `freestanding`/`extern_let`/`x64_os` 平台化仅在本机 macOS 实跑；Windows 分支保留原 MASM/COFF64/`link.exe` 命令与断言字面（按代码审查，待 Windows `python tools/verify.py` 复核）；Linux 宿主 `extern_let` 的 Tatum/ELF64 分支与 `x64_os` 的 `--object-format=win64` 条件分支未实跑（同构登记）；`x64_os_l2` 仍因 `bootstrap/l2_stage3.exe` 缺失跳过（归 `MAC-11`）。
- `TC-0193`（MAC-04b）的六套件平台化仅在本机 macOS 实跑；Windows 分支保留原夹具/命令/断言字面（`abi` 节名 `.data.ro_after_init`、`err/*` 用 `sysv64`、`sys_exec` 走 `cmd /c` 原用例、`defer`/`stack_phase` 直跑原夹具、`multimod` 用 `.asm`），待 Windows `python tools/verify.py` 复核；Linux 宿主 `sys_exec` 非 Windows 分支、`defer`/`stack_phase` 副本生成、`abi` 的 SysV 夹具（`sysv64_win64_preserve` 的 `r12/r13` 快照）未在 Linux 实跑（与 macOS 同构登记）；`abi/extern_abi/linux_interop_fixture` 既有 Linux 跳过条件未动。
- `TC-0194`（MAC-10）的 L2 Darwin 目标仅在本机 macOS 实跑（HelloWorld/多文件自举运行 + Stage1→2→3 固定点 + 全量 746/11 无新增失败）；Windows/Linux 宿主的默认目标选择、`assemble_one`/`run_tatum_link`/`cleanup_tmp_work_dir` 新分支未实跑（非 Darwin 路径字面未改，`path_sep_byte()` 在 Windows/Linux 返回 `\`，按代码审查待对应宿主复核）；L2 Darwin 垫片的 `SetEnvironmentVariableA` 为返回 1 的桩（子进程 env 不注入），`CreateProcessA` 仅走 `_posix_spawn` `/bin/sh -c`；`tools/bootstrap.py --mode l2` 的 Darwin 分支、`compiler_pkg` 9 条与 `l2_tmp_isolation` 2 条夹具平台化、`assemble_freestanding_one` 的 `cmd /c` macOS 适配均归 `MAC-11`（另卡）。
- `tools/bootstrap.py` 的 Linux 分支需在 Linux 宿主环境复验。
- `TC-0168` 的 `#[linker_symbol]` 地址差值用例在本机通过外部汇编相邻 `PUBLIC` 符号模拟链接脚本边界符号；真实 GNU ld ELF 链接脚本场景待 Linux 宿主复验。
- `TC-0172` 的 Linux 目标 `panic` 默认输出与终止序列（C11 GAS 分支、L2 的 MASM→Linux 转换与 `ExitProcess` / `GetStdHandle` / `WriteFile` shim）已按 `LLD` §2 / §3 实现，但本机为 Windows 宿主，仅实跑 MASM 路径，Linux 路径待 Linux 宿主复验；Atalanta 静态用户程序的 `sys_exit(101)` 终止序列只做了汇编断言，未在内核上实跑。
- `TC-0174` 的 Linux 后端 `platform_build_from_asm` 实现（`src/platform/linux/linux_asm.c` 的 `linux_build_from_asm` 与 `src/platform/linux/platform_linux.c` 的分派，覆盖 EXE / OBJ / OBJ_WIN64 / KEX 与 ROM 共用的 `rom8086_build_from_asm`）已按 `ADR-0052` 落地，但本机为 Windows 宿主，未在 Linux 宿主构建与实跑，待 Linux 复验（RISK-02）；Windows 侧实测见 §1 首条。
- `TC-0177`（`ADR-0053` S1）自定义节发射采用 Tatum `section NAME(...)` 语法，`MATUM_TOOLCHAIN=msvc`（ml64 回退路径）不支持；节名内部点号（如 `.text.boot`）已随 Tatum `TC-454` 由 `TC-0180` 放宽并双前端实测通过；`extern "<abi>"` C11 与 L2 已分别由 `TC-0178`（S2）与 `TC-0179`（S3）落地（未验证面见下条）。
- `TC-0178`（`ADR-0053` S2）Linux/GCC 互操作夹具（`tests/abi/linux_fixtures/`，`extern "C"`/`"sysv64"` 与 C 侧互调）只在 Linux 宿主执行，本机 Windows 宿主显式跳过，待 Linux 宿主复验；C11 的 SysV 跨 ABI 调用仅在 Win64 默认函数调用 `extern "sysv64"` 定义的内语言路径实跑，Linux 目标默认 SysV 路径与反向 SysV→Win64 调用未在宿主实跑；L2 前端 S2 用例已由 S3 解除跳过（L2 43/43）。
- `TC-0179`（`ADR-0053` S3）L2 自举前端沿用既有 Win64 代码生成模型（`--target=linux-x64` 经 `convert_masm_to_linux` + 垫片），其目标默认 ABI 为显式单一配置 `g_default_abi` 且本轮取 Win64（ADR-0053 决策 11，2026-12-27 用户裁定模型 C）：L2 的 `--target=linux-x64` 下 `"C"`/`DEFAULT` 仍解析为 Win64，与 C11 `--target=linux-x64` 的 SysV 默认不同；L2 对 Linux/GCC 互操作不宣称；L2 Linux 原生 SysV 运行时与默认切换另立切片（先 ADR 获批）。
- `TC-0198`（MAC-13）`.github/workflows/ci.yml` 的 `build-macos` job（`macos-15-intel`）仅在本机完成 YAML 结构解析与既有入口的本地复验；GitHub 托管 runner 上的实跑（Python 3.13 Intel 环境、Homebrew `ninja`/`nasm`/`bochs` 3.1、Tatum 源码构建与 Mach-O 运行策略）需 push 后由远端 CI 验证，待 MAC-14 收口复验。
- `TC-0212`（ADR-0055 S1（下））进程与标准流域已在 macOS（Darwin）与 Windows（`sys_win`）双宿主实跑：`tests/std_sys` 12 用例在 Windows 宿主 C11 与 L2（`bootstrap/l2_stage3.exe`）下均 **12/12 PASS**（Windows 分支 `GetCommandLineW` 解析、`WideCharToMultiByte` `WC_ERR_INVALID_CHARS`、`CreateProcessW`/`STARTUPINFOW`、`CreatePipe` 继承、`spawn_shell` `cmd.exe /d /s /c` 原样尾巴与终止码 1 均已实跑验证，修复 `BUG-103`/`BUG-104`）；仅 `sys_linux.mtm`（`/proc/self/cmdline`、`envp` 合并与 `PATH` 试探）未在 Linux 宿主实跑，待 Linux 复验。Darwin 进程创建统一 `fork`+`execvp` 属对 ADR-0055 决策 2 的已登记偏离（`06-low-level-design.md` §8）。
- `TC-0211`（ADR-0055 S1（上））`std.sys` 已在 macOS（Darwin）与 Windows（`sys_win`）双宿主实跑：`sys_win` 文件/目录/环境/时间与 `*W` 严格 `UTF-8 ↔ UTF-16LE`、路径分隔符分支随 `tests/std_sys` 在 Windows 宿主 C11/L2 各 **12/12 PASS**；仅 `sys_linux.mtm` 未在 Linux 宿主实跑（待 Linux 复验；Windows 侧 `*A→*W` 全量切换仍归 S4）。L2 库模块同名导出冲突（`BUG-099`）以 API 改名规避，L2 侧修复另卡。
- `TC-0200`（`BUG-083` 第一类 27 条清零）仅在本机 macOS 11.7.11 实跑；Windows/Linux 宿主 `g_host_darwin=0` 下的 `path_sep_byte()`、`assemble_freestanding_one`、`b86_run_nasm`、module `.asm` 后缀与 Win32 `FindFirstFileA` 调用字面未改（按代码审查，待对应宿主 `python tools/verify.py --bootstrap` 复核）；Darwin 垫片 `FindFirstFileA` 固定 16 个 `DIR*` 槽（超出时返回 `-1`），`CreatePipe`/`CreateProcessA` 以 fd 作句柄并依赖 `_posix_spawn_file_actions_*`（macOS 11 libSystem 实测），其它 macOS 版本未实跑。

### 2.1 macOS 测试基线（MAC-12 后，2026-12-28 实测）

- **环境**：macOS 11.7.11（Darwin 20.6.0, x86_64）；`build/debug/matumc` 与 `build/release/matumc` 均为 Mach-O（`macho64` 链接）；`tatum` / `tatum-link` 由兄弟仓自动探测；Bochs 2.7（`/usr/local/bin/bochs`，调试器构建）；本机全量须用 Python 3.10（`/usr/bin/python3` 为 3.7.3，不支持 `write_text(newline=)`/`X | None`，会致 `resolve`/`git`/`lockwrite`/`outpath` 误报）；6 workers。
- **命令**：`python3 tools/test.py --compiler build/debug/matumc`（全量 47 套件）。
- **实测**：47 套件，**760 PASS / 0 FAIL**（计 760 例；Wall 174.1s；全部 47 套件全绿，含新增 `hosted_smoke` 3/3、`compiler_pkg` 21/21、`l2_tmp_isolation` 11/11、`bootstrap` 10/10；较 MAC-11 基线 757/0 +3，其余 46 套件逐项一致）。
- **对照**：后一基线轮次见 §1（MAC-12 快照）；Windows 对照基线命令不变：`python tools/verify.py --bootstrap`。

## 3. 复现命令

```sh
python tools/doctor.py               # 环境体检与上游 tatum 能力探针
python tools/verify.py --docs-only   # T0：文档与协作门禁
python tools/verify.py --fast        # T2：快速回归
python tools/verify.py               # T3：C11 全量并发验证
python tools/verify.py --bootstrap   # T4：C11 全量 + L2 12 模块固定点 + L2 0-Fail 复验
```

## 4. 维护规则

1. 本文件只保留最近 1~3 轮有效实测快照（≤ 24 KB）；旧记录归档至 [development-log.md](./development-log.md)。
2. 所有运行数字必须来自真实命令实测并注明日期，禁止凭记忆填写。