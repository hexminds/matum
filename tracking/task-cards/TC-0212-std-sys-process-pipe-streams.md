---
card_id: TC-0212
title: ADR-0055 S1（下）：std.sys 进程与标准流域原语（argv/退出/标准句柄/管道/spawn/wait/terminate）
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

# TC-0212 ADR-0055 S1（下）：`std.sys` 进程与标准流域原语

## 目标

按 ADR-0055（Accepted，2026-12-29）决策 1/2/4/5 落地 S1 下段的**进程与标准流域**平台无关原语面，仍由 `src/lib/sys.mtm` 定义契约、三平台实现文件（`sys_darwin.mtm`/`sys_linux.mtm`/`sys_win.mtm`）落地：

1. **进程参数**：`arg_count()`、`arg_get(index, out_buf, cap)`（UTF-8 长度化文本，越界/缓冲不足 `INVALID_ARGUMENT`，非法 UTF-8 `INVALID_ENCODING`）。
2. **进程退出**：`process_exit(code)`（立即终止当前进程，不返回）。
3. **标准句柄**：`enum StdStream { IN, OUT, ERR }` + `std_handle(stream)`（POSIX 返回 fd 0/1/2；Windows 走 `GetStdHandle`）。
4. **管道**：`pipe_create(fds: pointer(i64))`（`fds[0]` 读端、`fds[1]` 写端，句柄可被 `spawn_*` 重定向继承）。
5. **进程创建**：
   - `spawn_argv(prog, args, argc, cwd, std_in, std_out, std_err, out_proc)`：**argv 数组语义**（`prog` 为 NUL 结尾 UTF-8 路径/程序名；`args` 为 `argc-1` 个 NUL 结尾 UTF-8 参数顺序拼接的 blob，无 argv 时可为 null；`argc` 含 argv[0]；`cwd` 为 NUL 结尾 UTF-8 或 null 表示继承；标准流取 `IO_INHERIT=-1`/`IO_NULL=-2`/具体句柄；POSIX 不经 `/bin/sh -c` 包装）。
   - `spawn_shell(command, cwd, std_in, std_out, std_err, out_proc)`：**显式 shell 语义**（POSIX `/bin/sh -c <command>`；Windows `cmd.exe /d /s /c <command>`），`command` 与 `cwd` 为 UTF-8 `String`（入口校验，非法 UTF-8 `INVALID_ENCODING`）。
6. **进程同步**：`wait_process(proc, out_code)`（阻塞等待并写入退出码；POSIX 信号终止按 `128+信号`；Windows 写 `GetExitCodeProcess` 原值）、`terminate_process(proc)`（POSIX `SIGKILL`；Windows `TerminateProcess`）、`close_process(proc)`（POSIX 空操作；Windows `CloseHandle`）。

**不在本卡范围**：目录枚举/元数据/复制（S1 余下文件系统域，另开卡）；`compiler/src/` 迁移（S2）；POSIX trailer Win32 垫片移除与固定点基准更新（S3）；Windows `*A→*W` 全量切换（S4）；裸机/受限目标能力门禁（`x64-freestanding`/`uefi`/`8086-rom` 的 `std.sys` 编译期拒绝能力表，另卡）。

## 依据（原文引用）

- `FR-21`：「平台抽象：…」（ADR-0055 已扩展为 `std.sys` 平台实现文件选择与 UTF-8 单一文本契约）
- `NFR-03`：「跨平台：Windows x64 与 Linux x86_64…」（ADR-0055 补充：平台文本语义统一 UTF-8、错误模型统一原语错误枚举）
- 设计章节：`docs/06-low-level-design.md` §8「OS 原语层 `std.sys` 契约」
- ADR：`ADR-0055`（Accepted，2026-12-29）决策 1/2/4/5/6；决策 2（Darwin 用 libSystem `_posix_spawn`）；决策 4.3（进程创建按 argv 数组定义、`spawn_shell` 显式）；决策 6（S1 验收探针）

## 变更级别与理由

L2：新增 `std.sys` 公开原语契约（进程创建/等待/终止/管道/标准句柄/进程参数/退出）与三平台实现，落在 `src/lib/sys*.mtm` 与 `tests/std_sys/`；**不触及** `src/ir/`、`src/backend/`、`compiler/src/`、`src/main.c`、`src/platform/*.c`，按设计不改变编译器代码生成，L2 固定点 SHA-256 预期保持 `6380B3EF…D8600E2` 不变（如 `sys.mtm` 被 L2 预置合并导致固定点变化，则如实记录并只在 S3 一次性更新基准，不在本卡改动基准值）。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md
- [x] docs/06-low-level-design.md §8（`std.sys` 契约现状）、§9（测试契约）
- [x] src/lib/sys.mtm、sys_darwin.mtm、sys_linux.mtm、sys_win.mtm（TC-0211 现有实现与返回值约定：`>=0` 成功值、`-1-err` 为 `SysError` 序号）
- [x] src/backend/backend_gas.c（POSIX 垫片 `CreateProcessA`/`CreatePipe`/`WaitForSingleObject`/`TerminateProcess` 现有语义，仅作行为对照，不改动）
- [x] tests/std_sys/（`test.py` 夹具替换与宿主侧校验模式）、tests/scripts/test_runner.py（`resolve_compiler`/`add_custom_result`/`emit_suite_result`）、tests/hosted_smoke/test.py（编译并按参数运行夹具的写法）

## 允许改动的文件（白名单）

- `src/lib/sys.mtm`（新增公开原语与内部 `__sys_*` 无体声明；保留旧 `sys_*` Win32 面不动）
- `src/lib/sys_darwin.mtm`、`src/lib/sys_linux.mtm`、`src/lib/sys_win.mtm`（新增内部原语实现；平台细节封闭在文件内）
- 新增/修改 `tests/std_sys/`（`test.py`、夹具 `.mtm`、`meta.json` 描述）
- 文档：`docs/06-low-level-design.md`（§8 现状）、`docs/07-traceability.md`（FR-21/NFR-03 行）、`docs/plan/status.md`、`docs/plan/risks.md`（RISK-31 进度，如需要）、`.ai/bug-log.md`（如发现/绕开缺陷）、`.ai/sessions/`、索引（`gen_ai_index.py` 产物）
- `.ai/task-cards/TC-0212-std-sys-process-pipe-streams.md`（本卡）与 `docs/plan/risks.md` 之外的 ADR 不修改

## 明确禁止

- 不在公共 `std.sys` API 暴露 Win32 常量/`HANDLE`/`DWORD`/错误码数值、errno 数值或系统调用号；不泄漏平台结构体布局到 `sys.mtm` 公共面。
- 不把 `spawn_argv` 实现为 `/bin/sh -c` 隐式包装；`spawn_shell` 才带 shell 语义。
- 不改 `compiler/src/`、`src/ir/`、`src/backend/`、`src/platform/*.c`、`src/main.c`（固定点与范围防护；若发现必须修改编译器才能继续的缺陷，停止并记账 BUG 后汇报）。
- 不删除/放宽既有 `tests/std_sys` 8 条断言，不新增 skip；不得用「输出里含 PASS」替代退出码。
- 不引入第三方依赖；不改旧 `sys_*` 面语义；不改 `core.memory` UTF-8 原语语义。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `src/lib/sys.mtm` 新增公开定义：
     - `export enum StdStream { IN = 0, OUT = 1, ERR = 2 }`
     - `export let IO_INHERIT: i64 = -1;`、`export let IO_NULL: i64 = -2;`（仅文档语义哨兵，非平台常量）
     - `export function arg_count(): i32`
     - `export unsafe function arg_get(index: i32, out_buf: pointer(byte), cap: i32): Result(i64, SysError)`（不写 NUL；`index` 越界/`cap<0`/缓冲不足 `INVALID_ARGUMENT`；取回字节按严格 RFC 3629 校验，非法 `INVALID_ENCODING`）
     - `export function process_exit(code: i32): void`
     - `export function std_handle(stream: StdStream): i64`
     - `export unsafe function pipe_create(fds: pointer(i64)): SysError`（`fds` null → `INVALID_ARGUMENT`；写 `fds[0]=read`、`fds[1]=write`）
     - `export unsafe function spawn_argv(prog: pointer(byte), args: pointer(byte), argc: i32, cwd: pointer(byte), std_in: i64, std_out: i64, std_err: i64, out_proc: pointer(i64)): SysError`
     - `export unsafe function spawn_shell(command: String, cwd: String, std_in: i64, std_out: i64, std_err: i64, out_proc: pointer(i64)): SysError`
     - `export unsafe function wait_process(proc: i64, out_code: pointer(i32)): SysError`
     - `export unsafe function terminate_process(proc: i64): SysError`
     - `export unsafe function close_process(proc: i64): SysError`
     - 入口参数校验（`argc < 1`、`out_proc == null`、`out_code == null`、`prog == null`、`spawn_shell` 文本大于 4096 字节或非法 UTF-8）在 `sys.mtm` 统一返回 `INVALID_ARGUMENT`/`INVALID_ENCODING`，再调内部 `__sys_*` 无体声明（沿用 TC-0211 的 `>=0`/`-1-err` 约定与 BUG-093 规避写法：枚举字面量 if 链）。
     - 新增内部声明：`__sys_arg_count`、`__sys_arg_get`、`__sys_process_exit`、`__sys_stdio_handle`、`__sys_pipe_create`、`__sys_spawn`、`__sys_spawn_shell`、`__sys_wait`、`__sys_terminate`、`__sys_close_process`。
   - `src/lib/sys_darwin.mtm`：
     - 进程参数：libSystem `__NSGetArgc()`/`__NSGetArgv()`（经 `pointer(i64)` 双级解引用，规避 `pointer(pointer(byte))` 读写不可靠的既有前端行为）；`arg_get` 从 argv[index] 拷贝字节。
     - 标准/退出：`std_handle` 返回 0/1/2；`process_exit` 调 libSystem `_exit`。
     - 管道：`__syscall6(0x200002a /* pipe */, ...)` 写 int32 对后转 i64 输出。
     - 进程创建：`_fork`（libSystem）子进程内完成重定向（`__syscall6(dup2=90)` / `_close` / `/dev/null` 用 `__syscall6(open=5)`）、`_chdir`（cwd 非空）、`_execvp(prog, argv)`；exec 失败 `_exit(127)`；父进程写 `out_proc=pid` 返回 OK。`envp` 由 `_execvp` 继承父进程真实环境（`_setenv` 已生效）。**偏离说明**：ADR 决策 2 原文以 `_posix_spawn`/file_actions 实现 Darwin 进程创建；本机 macOS 11.7 的 libSystem 无 `posix_spawn_file_actions_addchdir_np` 且 `posix_spawnattr_setchdir_np` 未导出（C 探针 `cc` 链接实测），无法在 `posix_spawn` 下表达 `cwd`，且 `posix_spawnp` 的 `ENOENT` 返回时机与 Linux fork 路径不一致；故统一采用 `_fork`+`_execvp`（同属 libSystem 边界）保证两 POSIX 平台语义一致，记入偏离项与 `docs/06-low-level-design.md`。
     - `wait_process`：libSystem `_waitpid(pid, &status, 0)`（EINTR 重试）；解码 `WIFEXITED→(st>>8)&0xff`、`WIFSIGNALED→128+(st&0x7f)`；`terminate_process`：`__syscall6(kill=37, pid, 9)`（ESRCH 视作 `NOT_FOUND`）；`close_process` 返回 OK。
   - `src/lib/sys_linux.mtm`：
     - 进程参数：首次调用时读 `/proc/self/cmdline`（NUL 分隔）到文件内静态缓存 `char[8192]`，`arg_count`/`arg_get` 从缓存取值（超过缓存上限 `OTHER`；`arg_get` 缓冲不足 `INVALID_ARGUMENT`）。
     - 标准/退出：`std_handle` 返回 0/1/2；`process_exit`：`__syscall6(SYS_EXIT=60, code)`。
     - 管道：`__syscall6(pipe2=293, ptr, 0)`（x86_64 Linux ≥3.2）。
     - 进程创建：`__syscall6(fork=57)`；子进程做 `dup2(33)` / 关闭（`close=3`）/ `/dev/null`（`open=2`）/ `chdir(80)` / `execve(59)`，exec 失败 `exit(60, 127)`；父进程写 `out_proc=pid` 返回 OK。子进程 `envp` = `/proc/self/environ` 条目 + `__lx_env_*` 覆写表合并（文件内 `char[16384]` 静态缓冲 + `i64[256]` 指针槽 + `i64[65]` argv 槽；超限 `INVALID_ARGUMENT`/`OTHER` 返回）。`prog` 含 `/` 直接 `execve`；否则按 `PATH`（优先覆写表，其次 `/proc/self/environ`）逐目录 `access(prog, X_OK=1)` 试探，最后回退 `/bin`、`/usr/bin`。`wait_process`：`__syscall6(wait4=61, pid, &status, 0, 0)`（EINTR=4 重试），同一退出码解码；`terminate_process`：`__syscall6(kill=62, pid, 9)`；`close_process` 空操作。
   - `src/lib/sys_win.mtm`：
     - 进程参数：`GetCommandLineW()` + 按 Windows 命令行引号规则（`"` 切换、`\"` 转义、反斜杠计数、空白分隔）扫描并计数；`arg_get` 定位第 index 个 token 后在 UTF-16 缓冲解码（`WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS)`）拷贝到 `out_buf`，转换失败 `INVALID_ENCODING`。
     - 标准/退出：`GetStdHandle(-10/-11/-12)`；`process_exit`：`ExitProcess(cast(u32, code))`。
     - 管道：`CreatePipe(&hRead, &hWrite, &SECURITY_ATTRIBUTES{bInheritHandle=1}, 0)`，`SetHandleInformation(h, 1 /*HANDLE_FLAG_INHERIT*/, 1)`。
     - 进程创建：由 argv 按 Windows 规则拼 UTF-16 命令行（含空格/制表符/引号时加引号、尾随反斜杠加倍、内嵌引号 `\"`），`CreateProcessW(null, cmdline, null, null, 1, 0, null, cwd_wide, &STARTUPINFOW, &PROCESS_INFORMATION)`；`STARTUPINFOW` 104 字节、`dwFlags=STARTF_USESTDHANDLES(0x100)` 位于 +60、`hStdInput/Output/Error` 位于 +80/88/96（与 ADR 决策 4.3 及现有垫片口径一致；`IO_NULL` 打开 `NUL` 设备）；`spawn_shell`：`cmd.exe /d /s /c <command>` 走同一 `CreateProcessW`。失败用现有 `__w_err(GetLastError())` 映射（`2/3→NOT_FOUND`、`5→PERMISSION_DENIED`、`123/206→INVALID_ARGUMENT` 等，按现有映射表补充）。
     - `wait_process`：`WaitForSingleObject(h, 0xFFFFFFFF)` + `GetExitCodeProcess(&u32)`；`terminate_process`：`TerminateProcess(h, 1)`；`close_process`：`CloseHandle(h)`。
     - `__sys_file_open` 的 `CreateFileW` 增加可继承 `SECURITY_ATTRIBUTES`（`bInheritHandle=1`），使 `open_file` 得到的句柄可被 `spawn_*` 重定向；Windows 分支本机不可实跑，记未验证面。
   - `tests/std_sys/`：新增夹具与用例（同一套断言在 C11 与 L2 双前端下执行）：
     - `sys_proc_args.mtm`：`arg_count`/`arg_get` 逐字节断言（含中文、空格、引号、反斜杠参数；缓冲不足/越界错误码）；由 `test.py` 以 `run_cli_cases` 或自带 subprocess 方式传参运行。
     - `sys_child.mtm`（辅助子进程夹具）：按 argv 模式运行——`echo ...`（逐参数打印）、`exit N`、`sleep ms`、`env NAME`（打印环境变量字节）。
     - `sys_proc_spawn.mtm`：`spawn_argv`（stdout 重定向到文件，参数含中文/空格/引号/反斜杠，wait 后读文件逐字节断言；exit 码断言）、`spawn_shell`（shell 语义 + 退出码）、`pipe_create` + 子进程 stdout 重定向到管道读取、`terminate_process`+`wait_process`（退出码按宿主断言）、`std_handle` 写 stdout、`env_set` 后子进程 `env` 模式读取（继承断言）、错误路径（`argc<1`、null 指针、缓冲不足、`IO_NULL` 丢弃输出）；`process_exit` 夹具 `sys_proc_exit.mtm`（退出码 42，`ExpectExit`）。`test.py` 编译子进程夹具并把其路径以 `@CHILD@` 替换进父夹具源码（同样处理 `@CHILDQ@` 供 shell 命令字符串使用）。
   - 文档：`docs/06-low-level-design.md` §8（S1（下）落地范围、POSIX fork+exec 口径与偏离说明）、`docs/07-traceability.md`（FR-21/NFR-03 行补 `tests/std_sys` 进程域覆盖与 TC-0212）、`docs/plan/status.md`（实测数字）、`docs/plan/risks.md`（RISK-31 进度）、`.ai/sessions/SESSION-20261229-03.md`、`.ai/bug-log.md`（新 BUG 与汇总）。
2. **技术取向**：沿用 TC-0211 的分层与命名（公开 API 在 `sys.mtm` 校验并拼装，平台细节在 `sys_<target>.mtm`）；句柄在公共面统一为 `i64`（POSIX 为 fd、Windows 为 HANDLE），进程标识统一为 `i64`（POSIX 为 pid、Windows 为进程 HANDLE，`close_process` 收口）；不引入新内建、不改编译器；POSIX 用 `__syscall6` + 必要的 libSystem（Darwin）、Windows 用 `*W` 与严格 `UTF-8↔UTF-16LE`；argv 以 NUL 分隔 blob 传递以避免语言层不支持 `String[]` 且 `struct` 内嵌数组触发 C11 编译器崩溃（本卡绕开并记账）。
3. **兼容性与影响面**：只增公开符号，不改既有 13 个原语与旧 `sys_*` 面；`tests/std_sys` 既有 8 条断言不变；新增进程原语会改变预置库 `sys.mtm` 源码——若影响 L2 固定点则如实记录；Linux/Windows 分支本机不可实跑（Linux 分支经本机交叉语法/类型检查若可用 + 代码审查；Windows 分支同）；POSIX `spawn` 的「程序不存在」语义定义为：`spawn_*` 返回 OK、子进程以 127 退出（exec 失败约定），Windows 则在 `CreateProcessW` 失败时直接返回 `NOT_FOUND`（平台差异写入文档与测试宿主分支）。
4. **被否决方案与理由**：
   - 用 `pointer(pointer(byte))`/`pointer(String)` 直接做 argv 数组：本机探针显示 `pointer(pointer(byte))` 双级解引用在双前端不可靠、`String` 数组不支持，`p[i]` 下标在 C11 有错误（改用 `dereference(p+i)` 与 `i64` 槽 + 强制转换已验证双前端一致）。
   - 在 `sys.mtm` 里用 `struct` 内嵌 `char[]` 缓冲做参数构造器：C11 编译该结构体直接 malloc 崩溃（探针复现，本卡记账 BUG），不能依赖。
   - 公共 API 固定 `argc<=8` 的定长参数表：S2 编译器命令行参数可能超过上限，且空串与缺省无法区分；改用 `argc` + NUL 分隔 blob（长度/个数由调用方显式给出）。
   - 沿用后端垫片 `CreateProcessA` 的 `/bin/sh -c` 语义作为 `spawn_argv`：违反 ADR 决策 4.3，且引号/路径注入面大；仅 `spawn_shell` 显式带 shell。
   - 在 Darwin 强行使用 `posix_spawn`：见上（`cwd` 不可表达、错误时机不一致），改为 `fork`+`execvp` 并登记偏离。
5. **验证方式与期望值来源**：
   - 红阶段：先写夹具与 `test.py` 断言，运行 `python3 tools/test.py --compiler build/debug/matumc -c std_sys` 预期新用例因 `arg_count`/`spawn_argv` 等符号不存在而编译失败（记录失败数）。
   - 绿阶段：实现后同命令通过；再用 L2 编译器（`bootstrap/l2_s3/l2_stage3`）跑 `-c std_sys` 通过；期望值由 POSIX/Windows 语义手工推导（如 `arg_get(0)` 为 fixture 自身路径长度、中文多字节逐字节字节值、`wait_process` 退出码 42/7、终止后 POSIX 137 / Windows 1、`IO_NULL` 子进程输出丢弃后捕获为空、环境继承输出等于 `env_set` 的 UTF-8 字节）。
   - 语法/类型侧检查：`build/debug/matumc -S -c /tmp/x.s src/lib/sys_win.mtm` 与 `sys_linux.mtm`（若独立编译被模块/导入限制阻断则记录替代检查方式并在卡末注明）。
   - 回归：`python3 tools/verify.py --bootstrap` 全绿（C11 全量 + L2 固定点 + L2 全量复验），`git diff --stat` 核对无白名单外改动；`python3 tools/gen_ai_index.py` 与 `tools/gen_docs_site.py` 重生成。

## 测试计划（先于实现填写）

- 红阶段夹具先行（`sys_proc_*.mtm`、`sys_child.mtm`、`test.py` 扩展），运行 C11 `std_sys` 记录失败数。
- 实现 `sys.mtm` + 三平台文件后跑 C11/L2 `-c std_sys`，再跑全量 `verify.py --bootstrap`。

## 验收

- [x] 红阶段：先写 `tests/std_sys/` 夹具与 `test.py` 断言（`sys_child`/`sys_proc_args`/`sys_proc_spawn`/`sys_proc_exit`），实现前 `python3 tools/test.py -c std_sys` → **8/12 PASS**（4 FAIL：`sys_proc_spawn`、`sys_proc_exit`、`sys_proc_args`、`verify_child_compiled`；编译诊断 `unknown symbol 'sys.arg_get'`/`'sys.spawn_argv'`、`unknown type 'sys.StdStream'`）
- [x] 绿阶段：C11 与 L2 下 `std_sys` 全绿（12/12、12/12，记录见会话）
- [x] `python3 tools/verify.py --bootstrap` 通过（C11 808/808、L2 固定点 OK、L2 632/632 → `VERIFY OK`；固定点 SHA-256 因 `sys.mtm` 新增导出变为 `E24DB2CA…C92CD4`，如实记录、基准值未改）
- [x] `python3 tools/gen_ai_index.py` 已更新索引；`gen_docs_site.py` 无错
- [x] 受控文档已 `--bump` 且本卡只升一轮（06 0.66→0.67、07 0.106→0.107、status 0.187→0.188、risks 0.23→0.24）
- [x] 提示音：done（`python tools/notify.py --type done`）
- [x] DoD 任务级清单全部勾选（Windows 宿主补验与 BUG-103/104 收口见 `SESSION-20261229-04`）

## 需要同步的文档

- [x] `docs/06-low-level-design.md`：§8 `std.sys` 契约更新 S1（下）已落地范围、POSIX `fork+exec` 口径与 Darwin 偏离说明、`IO_INHERIT/IO_NULL` 哨兵
- [x] `docs/07-traceability.md`：`FR-21` / `NFR-03` 行补进程域覆盖与 TC-0212
- [x] `docs/plan/status.md`、`docs/plan/risks.md`（RISK-31 进度）
- [x] `.ai/sessions/SESSION-20261229-03.md`（收口复验后回填实测数字）

## 实际改动 / 偏离项（完成后填写）

- **标准库契约**：`src/lib/sys.mtm` 新增 `StdStream` 枚举、`IO_INHERIT`/`IO_NULL` 哨兵、`arg_count`/`arg_get`/`process_exit`/`std_handle`/`pipe_create`/`spawn_argv`/`spawn_shell`/`wait_process`/`terminate_process`/`close_process`，以及 `__sys_*` 无体声明、`__utf8_valid_buf`（严格 RFC 3629）/`__cstr_len`/`__std_target_ok` 与统一入口校验（枚举字面量 if 链规避 BUG-093）。
- **三平台实现**：
  - `src/lib/sys_darwin.mtm`：`__NSGetArgc`/`__NSGetArgv`（`char***` 经 `pointer(i64)` 双级解引用）、`_exit`、`_pipe`、`_fork`+`_execvp`（`cwd` 走 `_chdir`，重定向 `dup2`/`/dev/null`）、`_waitpid`（EINTR 重试，状态解码 `(st>>8)&0xff` / `128+signo`）、`kill(9)`；`__d_err` 增补 `ESRCH(3)→NOT_FOUND`。
  - `src/lib/sys_linux.mtm`：`/proc/self/cmdline` 静态缓存 `char[8192]`、`SYS_EXIT`、`pipe2(293)`、`fork`+子进程 `dup2`/`chdir`/`execve`（`envp` = `/proc/self/environ` 与 `__lx_env_*` 覆写表合并；`prog` 无 `/` 时按 `PATH` 逐目录 `access(X_OK)` 试探并回退 `/bin`、`/usr/bin`）、`wait4`、`kill(9)`；修复既有 `let match` 关键字冲突（BUG-100）。
  - `src/lib/sys_win.mtm`：`GetCommandLineW` 按 MSVCRT 引号/反斜杠规则解析、`WideCharToMultiByte(65001, 128)`（`WC_ERR_INVALID_CHARS`）严格转码、`ExitProcess`、`GetStdHandle`、`CreatePipe`+`SetHandleInformation`、`CreateProcessW`（`STARTUPINFOW` 104B 布局手工填写，`cmd.exe /d /s /c` 走 `spawn_shell`）、`WaitForSingleObject`+`GetExitCodeProcess`、`TerminateProcess`、`CloseHandle`；`__sys_file_open` 的 `CreateFileW` 改用 24 字节可继承 `SECURITY_ATTRIBUTES`。
- **测试**：`tests/std_sys/` 新增 `sys_child.mtm`（子进程夹具：`echo`/`exit`/`sleep`/`env`/`cwdmark`/`stdin`/`both`，输出用 `write_file` 显式 `\n` 规避 BUG-102）、`sys_proc_args.mtm`（固定 argv 逐字节断言）、`sys_proc_spawn.mtm`（12 个 section：重定向/退出码/shell/管道/终止/环境继承/stdin 文件/分流与 `IO_NULL`/`cwd` 指定与继承/入口错误码/`std_handle`）、`sys_proc_exit.mtm`；`test.py` 增用例与宿主校验（8→12）。
- **偏离 1（Darwin 进程创建实现）**：改用 libSystem `_fork`+`_execvp` 而非 ADR 决策 2 的 `_posix_spawn`（本机 macOS 11.7 无 `posix_spawn_file_actions_addchdir_np`/`posix_spawnattr_setchdir_np`，`cwd` 不可表达；统一 `fork`+`exec` 使双 POSIX 平台语义一致），已写入 `docs/06-low-level-design.md` §8。
- **偏离 2（Darwin 管道）**：裸 `pipe` 系统调用不写用户缓冲（BUG-101），改用 libSystem `_pipe`。
- **偏离 3（`argc` 上限）**：`spawn_argv` 的 `argc` 上限 64，单个文本条目上限 4095 字节（实现内定长槽，避免引入堆）。
- **缺陷记账**：`BUG-100`（Fixed，`sys_linux.mtm` `let match` 关键字冲突）、`BUG-101`（Fixed，Darwin 裸 `pipe` 不写用户缓冲）、`BUG-102`（Open，L2 `println` 固定发射 CRLF `0d 0a` 与 C11 不一致，`compiler/src/` 超出白名单，夹具以 `write_file` 显式写 `\n` 规避）。
- **Windows 宿主复验补记（2026-12-29，`SESSION-20261229-04`）**：Windows 宿主首跑 10/12，修复 `BUG-103`（`WideCharToMultiByte` flag `8`→`128` `WC_ERR_INVALID_CHARS`）与 `BUG-104`（`__w_try_append_arg` 引号段 `\"` 转义 + `__sys_spawn_shell` 尾巴 raw append）后，C11 与 L2（`bootstrap/l2_stage3.exe`）`std_sys` 各 **12/12 PASS**；任务卡状态由 `Confirmed` 补正为 `Done`。
- **未验证面**：`sys_win.mtm` 与 Windows 终止码断言（1）已在 Windows 宿主实跑通过（C11/L2 各 12/12）；仅剩 `sys_linux.mtm` 未在 Linux 宿主实跑（仅经 `-S -c` 语法/类型检查与代码审查），待 Linux 宿主复验。
