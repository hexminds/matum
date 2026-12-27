---
card_id: TC-0188
title: MAC-08 Win32 兼容垫片 Darwin 实现与 POSIX SetEnvironmentVariableA 补齐
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-20, FR-21, NFR-03]
related_adr: [ADR-0054]
related_task: [TC-0187]
---

# TC-0188 MAC-08 Win32 兼容垫片 Darwin 实现与 POSIX SetEnvironmentVariableA 补齐

## 目标

按 `docs/plan/macos-hosted-target-plan.md` 的 `MAC-08` 切片，把 `compiler/` 包依赖的 Win32 兼容垫片在 Darwin 上补齐为真实系统调用/库调用实现，并同步补齐 Linux 静态垫片的缺口：使 `matumc --manifest compiler/matum.toml` 在 macOS 构建成功并产出可运行的 Mach-O；`compiler_pkg` 的构建前提与本机纯解析/CLI 用例转绿；`CreateProcessA` 在 Darwin 可真实创建子进程并返回退出码；Linux 同路径不回归。

> 授权依据：用户 2026-12-27「好，先按五要素起草 MAC-08 任务卡」（本卡先为 `Draft`，待用户确认后才进入实现）。`ADR-0054` 已 `Accepted`；`TC-0187`（MAC-07）已提交为 `c5aec53`。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-08`：「`backend_gas.c`/`x64_ir.c` Win32 兼容垫片的 Darwin 实现（含 `SetEnvironmentVariableA`）」；验收判据：「`matumc --manifest compiler/matum.toml` 在 macOS 构建成功并生成可运行 Mach-O；`compiler_pkg` 构建前提在 macOS 满足；Linux 同路径不回归」。
- `docs/plan/macos-hosted-target-plan.md` §3.2：「**Win32 surface 垫片**：`compiler/` 包依赖的 `GetCommandLineA`/`GetStdHandle`/`GetEnvironmentVariableA`/`SetEnvironmentVariableA`/文件与目录 API/`Sleep`/`GetLastError` 等在 Darwin 上用系统调用实现，使 `--manifest compiler/matum.toml` 在 macOS 生成可运行 Mach-O；同时补齐 `SetEnvironmentVariableA` 在 POSIX 路径的缺口（Linux 同步受益，需回归）。」
- `docs/plan/macos-hosted-target-plan.md` §7 风险表：「`compiler/` 的 Win32 surface 面较宽 | `compiler_pkg` 长尾失败 | `MAC-08` 按『编译→运行』最小闭包逐个符号补；每补一类补一条断言」。
- `docs/03-requirements.md` FR-20：「macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受：Tatum `macho64` + Darwin 运行时），按 `plan/macos-hosted-target-plan.md` 的 `MAC` 切片实施中，未落地前不宣称可用」；FR-21：「平台抽象：汇编+链接、默认产物名、源文件后缀、路径列表分隔符、`stdio` 实现文件选择」；NFR-03：「macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受），实施中、未落地前不宣称可用」。
- `docs/adr/0054-macos-x86-64-hosted-target.md`：macOS x86_64 hosted 目标走 `tatum --syntax=tatum -f macho64` + `tatum-link`，不新增 CLI `--target` 拼写；`src/ir/` 零平台符号。
- `docs/plan/status.md` §2.1（MAC-07 后基线，2026-12-27 实测）：46 套件 668 PASS / 79 FAIL（747 例）；其中「`compiler_pkg` 20 条 + `sys_exec` 1 条：Win32 垫片 Darwin 实现（含 `SetEnvironmentVariableA`）与 `CreateProcessA` 归 `MAC-08`」。
- 本机实测（2026-12-27，macOS 11.7.11 x86_64，tatum release bin）：
  - 链接缺口：`matumc --manifest compiler/matum.toml -o /tmp/...` 报 `tatum-link: error[LK005]: undefined symbol 'SetEnvironmentVariableA'`；按 `compiler/src/*.mtm` 全部 `extern function` 对照 `src/backend/backend_gas.c` 两个 trailer 的 `global` 表，Linux/Darwin 均缺 `SetEnvironmentVariableA` 与 `GetTickCount`（其余 `Sleep`/`GetLastError`/`FindFirstFileA`/`FindNextFileA`/`FindClose` 等为返回 0/-1 的空桩）。
  - tatum-link Mach-O 动态导入可用（`tatum` 文档 §11.4 与 `tests/link/fixtures/macho64_system_exit.asm` 的 `extern _exit` + `-l system`）：探针 `dyn_spawn.s`（`extern _posix_spawn` + `extern _waitpid`，`-l system`）运行输出 `spawned-ok`、rc=0；`dyn_sleep.s`（`extern _usleep` + `extern _nanosleep`）rc=0。
  - `-l system` 对无导入静态 Mach-O 产物无影响：同一 `HelloWorld` 对象分别静态链接与 `-l system` 链接，`sha256` 均为 `c004b9f700a1f942de4a9bf433fbbb3990641e325025257fe72756157e3cf235`，运行输出一致。
  - Darwin raw syscall 结论（MAC-07 已证并保留探针）：raw `fork(2)` 返回 `ENOSYS(78)`；raw `posix_spawn(244)` 按 libc 签名调用返回 0 但不产子进程（`/tmp/mprobe7/ps` 退出 0、`ps2` 退出 20 而非期望子进程 `exit 5` 的 5）。
  - SDK `sys/syscall.h`：`SYS_fork=2`、`SYS_wait4=7`、`SYS_execve=59`、`SYS_select=93`、`SYS_gettimeofday=116`、`SYS_posix_spawn=244`。探针 `raw_sleep.s` 以 `select(93,0,0,0,&timeval)` 实测可休眠（rc=0）。
- `AGENTS.md` §4：管线单向、平台无关性（`src/ir/` 零平台符号）、确定性；红线 11：兄弟仓只读。

## 变更级别与理由

**L2**：跨 `src/backend/backend_gas.c`、`src/platform/macos/macos_asm.c`、测试与文档；涉及 Darwin 目标链接方式（按需引入 libSystem 动态符号）与 POSIX 垫片语义补齐，但不动 IR 契约（`src/ir/**` 零改动）、不改公开 CLI/语法、不破坏不变量；`ADR-0054`（Accepted）为授权记录。

## 加载的上下文

- [x] `AGENTS.md`、`docs/01-charter.md` §5/§8
- [x] `docs/adr/0054-macos-x86-64-hosted-target.md`
- [x] `docs/plan/macos-hosted-target-plan.md` §2.2、§3.2、§4、§5、§7
- [x] `docs/plan/status.md` §1、§2、§2.1
- [x] `src/backend/backend_gas.c`（`gas_file_trailer` 与 `darwin_file_trailer` 垫片全表）
- [x] `src/platform/macos/{platform_macos.c,macos_asm.c}`
- [x] `src/lib/{sys.mtm,stdio_darwin.mtm}`、`compiler/src/{main.mtm,pkg_fetch.mtm,pkg_verify.mtm}`
- [x] `tests/compiler_pkg/test.py`、`tests/sys_exec/{test.py,exec_and_io.mtm}`
- [x] `tatum` 文档 §11.4 与 `tests/link/{macho64_e2e.py,fixtures/macho64_system_exit.asm}`（只读）

## 允许改动的文件（白名单）

- `src/backend/backend_gas.c`（仅 `gas_file_trailer` 的 Linux POSIX 垫片区与 `darwin_file_trailer`/`darwin_code_header` 的 Darwin 区；Linux 发射器非垫片函数不动）
- `src/platform/macos/macos_asm.c`（`macos_assemble_link_many` 链接参数追加 `-l system`）
- `tests/compiler_pkg/test.py`（仅新增 1 条 `compiler_pkg/shim_env_roundtrip` 断言）
- `.ai/task-cards/TC-0188-mac08-win32-shims-darwin.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261227-15.md`、`.ai/sessions/INDEX.md`
- `.ai/bug-log.md`（新增缺陷条目）
- `docs/plan/status.md`、`docs/plan/risks.md`、`docs/plan/development-log.md`（归档最旧快照）
- `docs/site/`（仅 `tools/gen_docs_site.py` 生成物）

## 明确禁止

- 不改 `src/ir/**`（`I-02` / 零平台符号）；不改 `src/backend/backend_masm.c`、`backend_8086.c`、`src/platform/linux/**`、`src/platform/windows/**`、`compiler/**`、`tools/**`、其余 `tests/**`、`src/lib/**`。
- 不新增 CLI 参数/目标拼写；不改 Windows 生成的 MASM/COFF 文本；不改既有断言强度、不新增 `skip`；不删除或放宽 `compiler_pkg` 既有 20 条断言。
- 不修改 `ADR-0054`、`06-low-level-design.md` 契约正文（统一在 MAC-13 同步）；不触碰 `tatum` 兄弟仓；未获授权不执行 `git add`/`commit`/`push`。

## 设计方案（五要素）

1. **改动点与文件**
   - `src/backend/backend_gas.c`（两端共同的 POSIX 垫片补齐；除下列函数外不改 Linux 发射文本）：
     - 在 Linux `gas_file_trailer` 与 Darwin `darwin_file_trailer` 的 `global` 声明表增补 `SetEnvironmentVariableA`、`GetTickCount`。
     - 环境覆写表（两平台同样文本、同一组 `.data` 符号）：`__matum_env_n`（已用槽数）、`__matum_env_names[32]`、`__matum_env_vals[32]`（`malloc` 拷贝的 NUL 结尾串；`vals[i]==NULL` 为删除墓碑）。`SetEnvironmentVariableA(name, value)`：`value==NULL` 删除（写墓碑/清值），否则写入或更新；name 空、含 `=`、长度上限（名 ≤ 255、值 ≤ 4095）或槽满返回 0，成功返回 1。`GetEnvironmentVariableA` 改为先查覆写表（命中墓碑直接返回 0），再回落到原 `__matum_envp` 扫描；保留现有「返回写入字节数、缓冲不足截断并置 NUL」约定。
     - 子进程环境合并助手 `__matum_child_envp`（两平台共用发射文本）：按「原 `__matum_envp` 去掉被覆写/删除的名字 + 覆写表中 `vals!=NULL` 的项按 `NAME=VALUE` 拼串」构造新的 NULL 结尾 `char**`（`malloc`）；返回给 `CreateProcessA`。
     - Linux `gas_file_trailer`：`CreateProcessA` 在 `fork()` 前调用 `__matum_child_envp`，子进程 `execve` 的 `rdx` 改传该 envp（原来传原 `__matum_envp`）；`GetTickCount` 用 `gettimeofday(96)` 换算毫秒低 32 位；`Sleep(ms)` 改为 `nanosleep(35)`（栈上 `timespec{ms/1000, (ms%1000)*1e6}`；`ms==0` 直接返回）；`GetLastError` 返回 `.data` 中 `__matum_last_error`，`CreateDirectoryA` 失败时按 errno 写入（`EEXIST(17)→183`、其余写 errno）、成功清零；`RemoveDirectoryA`/`DeleteFileA` 失败按 errno 写（`ENOENT(2)→2`、`ENOTEMPTY→145`）以支撑 `compiler/src/main.mtm` 的 `GetLastError()!=183` 与清理循环判定。
     - Darwin `darwin_file_trailer`：`CreateProcessA` 按需（见下）实现为 `extern _posix_spawn` 调用：在栈上准备 `argv=["/bin/sh","-c",cmdline,NULL]`（复用已有 `__sh_path`/`__sh_flag`），调用 `_posix_spawn(&pid, "/bin/sh", NULL, NULL, argv, __matum_child_envp)`；返回 0 视为成功（`_posix_spawn` 返回 errno，0 成功），把 `pid` 写入 `pi[0]`、清零 `pi[1]`（`pi==NULL` 时跳过），返回 1；否则返回 0（不伪造成功）。`darwin_code_header` 增 `extern _posix_spawn` 声明（未被调用时不产生未定义引用）。`GetTickCount` 用 Darwin `gettimeofday(116)`；`Sleep(ms)` 用 Darwin raw `select(93,0,0,0,&timeval)`（栈上 16 字节 `timeval{ms/1000, (ms%1000)*1000}`，不引入额外动态符号）；`GetLastError`/目录失败错误码同 Linux（Darwin errno 同值：`ENOENT=2`、`EEXIST=17`）。
     - Darwin 条件发射：仅当 `darwin_file_trailer` 执行前的 `cb->buf` 里出现 `call CreateProcessA`（沿用 `read_file_arg` 的 `strstr` 判定）时发射调用 `_posix_spawn` 的实现；否则发射既有失败桩（`xor eax,eax; ret`）。这样不使用 `CreateProcessA` 的 macOS 程序保持静态 Mach-O，不被强行动态化。
   - `src/platform/macos/macos_asm.c`：`macos_assemble_link_many` 的 `tatum-link` 参数在 `-e _start -o` 后追加 `-l system`（实测对无导入静态产物逐字节无影响；有 `_posix_spawn` 引用时由其解析）。
   - `tests/compiler_pkg/test.py`：`build_pkg` 之后新增 1 条 `compiler_pkg/shim_env_roundtrip`（不依赖 build_ok，直接用 `compiler` 编译临时 `.mtm` 并运行）：源程序 `extern SetEnvironmentVariableA/GetEnvironmentVariableA`，写入 `MATUM_SHIM_TEST=shim-ok` → 读取并打印 → 以 `null` 删除 → 再读取并打印返回长度；期望输出 `shim-ok\n0`（Windows 走 kernel32 原生实现，语义一致；Linux/macOS 走静态垫片）。
   - 文档：`docs/plan/status.md`（+0.1，新增 MAC-08 条、刷新 §2 未验证面与 §2.1 基线、按需归档最旧快照到 `development-log.md`）、`docs/plan/risks.md`（+0.1，更新 RISK-28 的 `CreateProcessA`/`SetEnvironmentVariableA` 缓解状态并新增风险条登记剩余 Win32 垫片缺口与 Linux 未实跑）、`docs/plan/development-log.md`（+0.1 接收归档）、`.ai/bug-log.md`（记录垫片缺口缺陷）、本卡与 `SESSION-20261227-15.md`、索引。
2. **技术取向**
   - 平台差异只留在 `src/platform/macos/macos_asm.c`（链接参数）与 `src/backend/backend_gas.c` 的目标专用 trailer 发射区；`src/ir/**` 零改动，`x64_ir.c` 无需改动。
   - 环境变量语义用统一的「用户态覆写表 + 子进程 envp 合并」实现，Linux/Darwin 共用同一套生成逻辑与符号，避免 Darwin 调 libc `setenv`、Linux 另写一套导致语义分叉；Darwin 只在 `CreateProcessA` 动态导入 `_posix_spawn`（`-l system`），其余垫片全用 raw syscall（`select`/`gettimeofday`）。
   - `CreateProcessA` 在两端统一经 `/bin/sh -c <cmdline>` 执行（与 Linux 现状同形），`posix_spawn` 返回 0 判成功；`WaitForSingleObject`/`GetExitCodeProcess` 沿用现有 `wait4(7)` 与 `__matum_last_exit` 通路（实测可对 posix_spawn 的 pid 工作）。
   - `Sleep`/`GetTickCount`/`GetLastError` 用最小可用语义实现（不引入额外动态导入），`FindFirstFileA/FindNextFileA/FindClose/CreatePipe/SetHandleInformation/TerminateProcess/CopyFileA` 维持现状桩，按「编译→运行」最小闭包留待后续切片。
3. **兼容性与影响面**
   - 不变：Windows MASM/COFF 产物（`backend_masm.c` 未动，`gas_*` 改动不参与 Windows 发射）；`src/ir/**`、CLI、语法、既有 `compiler_pkg` 20 条断言与其它套件期望；`-l system` 对无导入静态 Mach-O 逐字节无影响（sha256 已实测相等）。
   - 改变：macOS 生成的程序文本新增 `SetEnvironmentVariableA`/`GetTickCount` 等垫片与 `.data` 槽位（未调用 `CreateProcessA` 的程序仍是静态 Mach-O）；调用 `CreateProcessA` 的 macOS 程序（`compiler/` 包、`sys_exec`）变为 libSystem 动态导入 Mach-O（`__stubs`/`__got` + LC_DYLD_INFO_ONLY eager bind）；Linux 生成的静态二进制中垫片区文本与 `.data` 增大，且 `CreateProcessA` 子进程 envp 改走合并表。
   - 预期转绿：`compiler_pkg/build_pkg` 及纯运行用例（预计 `parse_hello`、`parse_self_realloc`、`lex_err_string`、`parse_err_syntax`、`build_pkg_tatum`、`err_must_use`、`err_static_assert`、`dump_ast`、`cli_help`、`cli_unknown_opt` 共 11/20；以实测为准）；新增 `shim_env_roundtrip` 1 条。需 `win64` 工具链与自举固定点的其余 `compiler_pkg` 用例仍归 MAC-10/11。
   - `sys_exec/exec_and_io` 不属于本卡转绿目标：其命令写死 Windows `cmd /c` 语义，POSIX `/bin/sh -c` 下期望值不成立；`CreateProcessA` 落地后其失败原因从「子进程无法创建」变为「夹具命令语义」，属夹具平台化（MAC-03/04），本卡不改断言、如实记入 `status.md`。
   - 风险：① Linux 实跑未验证（本机无 Linux）：`gas_file_trailer` 改动需在后续 Linux CI 复验，本卡登记未验证面；② 动态导入路径依赖 tatum-link `-l system`/`-l system` 的 TAPI stub 解析（本机探针通过）；③ `FindFirstFileA` 等仍为桩，`compiler/src/main.mtm` 的临时目录清理会重试若干次后退出（不影响构建/解析），在 risks 登记。
4. **被否决方案与理由**
   - **否决 A：照搬 Linux 垫片用 raw `fork(2)`+`execve(59)` 实现 Darwin `CreateProcessA`。** 实测 Darwin raw `fork(2)` 返回 `ENOSYS(78)`，会永远走失败路径；不可用。
   - **否决 B：用 raw `posix_spawn(244)` 直接实现 `CreateProcessA`（不动态链接）。** 探针按 libc 签名调用返回 0 却不产子进程，等待结果与子进程退出码不符（`ps` 得 0、`ps2` 得 20 而非 5）；内核入口参数约定不能从本机可靠推断，且不能伪造成功；改用已验证可用的 libSystem `_posix_spawn` 动态导入。
   - **否决 C：Darwin 侧 `SetEnvironmentVariableA` 直接调 libc `setenv`（动态导入），Linux 另写静态版。** Linux 静态 ELF 无 libc 链接，仍需用户态实现；两端语义分叉且 `GetEnvironmentVariableA` 与子进程 envp 需分别适配；改为两端共用覆写表 + envp 合并。
   - **否决 D：无条件让所有 macOS 可执行文件引用 `_posix_spawn` 走动态链接。** 会把所有静态 Mach-O 变成动态镜像，扩大 `compiler_pkg` 之外全部执行类套件的加载面风险；改为仅在 `call CreateProcessA` 出现时发射动态调用，其余保持静态（`-l system` 已在无导入时实测无字节影响）。
   - **否决 E：一次补全全部 Win32 surface（`FindFirstFileA` 目录枚举、`CreatePipe` 管道、`SetHandleInformation` 等）。** 超出本卡「编译→运行」最小闭包，且涉及目录项布局/管道内核语义，范围与风险过大；按计划逐符号补并登记剩余缺口。
   - **否决 F：`GetTickCount` 用 `rdtsc`/全局计数器，`Sleep` 用忙等循环。** `rdtsc` 非毫秒口径且不确定，忙等占 CPU；分别用 `gettimeofday`（Linux 96 / Darwin 116）与 `nanosleep(35)`/`select(93)` 系统调用。
5. **验证方式与期望值来源**
   - 红阶段（改前，已记录）：
     - `PATH=<tatum release bin>:$PATH MATUM_LIB_PATH=$PWD/src/lib ./build/debug/matumc --manifest compiler/matum.toml -o /tmp/...` → `tatum-link: error[LK005]: undefined symbol 'SetEnvironmentVariableA'`（日志原文）。
     - 静态核对 `compiler/src/*.mtm` 的 `extern function` 全集与 trailer `global` 表：`SetEnvironmentVariableA`、`GetTickCount` 缺失。
     - 新增 `compiler_pkg/shim_env_roundtrip` 预期红：先用 `matumc -o` 编译该临时 `.mtm` 应同样报 `LK005 undefined symbol 'SetEnvironmentVariableA'`。
   - 绿阶段（改后）：
     - `python3 tools/build.py`、`python3 tools/build.py -c release` 成功；
     - `PATH=<tatum release bin>:$PATH ./build/debug/matumc --manifest compiler/matum.toml -o /tmp/mprobe8/cp_test` 退出 0，`file /tmp/mprobe8/cp_test` 为 `Mach-O 64-bit executable x86_64`；运行 `/tmp/mprobe8/cp_test tests/basics/HelloWorld.mtm` 输出 `17\n9\n1\n1`（与 `tests/compiler_pkg/test.py` `parse_hello` 期望一致）；
     - `PATH=<tatum release bin>:$PATH MATUM_LIB_PATH=$PWD/src/lib python3 tools/test.py --compiler build/debug/matumc --category compiler_pkg`：`build_pkg` 通过，记录 `compiler_pkg` 实际通过数（预期 ≥11/20，逐条对照 test.py 既有期望文本）；新增 `shim_env_roundtrip` 通过；
     - `CreateProcessA` 手工探针（临时 `.mtm`，不入库）：调用 `CreateProcessA(null, "/bin/sh -c 'exit 7'", ...)` + `WaitForSingleObject` + `GetExitCodeProcess` 打印退出码 7；环境继承探针：`SetEnvironmentVariableA("MATUM_SHIM_X", "ok")` 后经 `CreateProcessA` 执行 `/bin/sh -c 'echo $MATUM_SHIM_X'` 输出 `ok`；记录命令与输出原文；
     - 全量 `python3 tools/test.py --compiler build/debug/matumc` 对照 MAC-07 基线 668 PASS / 79 FAIL：确认 `compiler_pkg` 改善且其它套件无退化（`sys_exec` 仍按夹具语义失败，单独注明）；结果写入 `status.md` §2.1；
     - 确定性：对 `/tmp/mprobe8/cp_test` 连续两次构建比对产物 sha256（固定点/确定性检查不因新增动态导入破坏）；
     - 文档门禁五项独立全绿：`check_docs`、`doc_version --check`、`gen_ai_index --check`、`check_context_budget`、`gen_docs_site --check`（`verify.py --docs-only` 因工作区含代码改动按设计拒绝，记录原文）；
     - 未验证面：Windows/Linux 本机不可构建/运行；以 `backend_masm.c` 零改动、Linux 发射区代码审查与后续 CI 复验替代，如实写入 `status.md` 与任务卡。
   - 期望值来源：`tests/compiler_pkg/test.py` 既有断言（`build_pkg` exit=0、`parse_hello` 期望 `17\n9\n1\n1` 等）；`/bin/sh -c 'exit 7'` 退出码 7 与 `echo $VAR` 输出（POSIX shell 语义）；`posix_spawn` 返回 0 成功、写入 `pid_t`（SDK 头文件与 `dyn_spawn.s` 探针实测）；Darwin syscall 号来自 SDK `sys/syscall.h`（`select=93`、`gettimeofday=116`）；Linux x86_64 syscall 号（`gettimeofday=96`、`nanosleep=35`）来自 Linux x86_64 系统调用表（本机无 Linux，代码审查）；`tatum-link -l system` 解析行为来自 tatum 文档 §11.4、`macho64_e2e.py` 动态夹具与本机探针（`dyn_spawn` 输出 `spawned-ok`、`-l system` 静态哈希 `c004b9f7…` 不变）。

## 测试计划（先于实现填写）

- 新增断言：`tests/compiler_pkg/test.py` 的 `compiler_pkg/shim_env_roundtrip`（用 `compiler` 编译并运行临时 `.mtm`，断言 `SetEnvironmentVariableA` 写入/读取/删除与 `GetEnvironmentVariableA` 返回长度，期望输出 `shim-ok\n0`；删除墓碑路径在同一用例内以「删除后读取返回 0」覆盖）。
- 复用既有断言：`compiler_pkg/build_pkg`、`parse_hello`、`parse_self_realloc`、`lex_err_string`、`parse_err_syntax`、`build_pkg_tatum`、`dump_ast`、`cli_help`、`cli_unknown_opt`、`err_must_use`、`err_static_assert`；全量套件对照基线不退化。
- 负向/边界（手工探针记录，不入库）：`CreateProcessA` 空命令/失败返回 0、`SetEnvironmentVariableA` 删除后 `GetEnvironmentVariableA` 返回 0、`MATUM_SHIM_X` 仅对子进程生效且不污染父进程外部环境；`Sleep(0)` 立即返回；`GetTickCount` 单调非零（连续两次调用差值 ≥0）。
- 不可本机验证：Linux 静态垫片实跑、Windows 回归（以代码审查与零改动替代并登记未验证面）。

## 验收

- [x] 红阶段证据记录（`LK005 undefined symbol 'SetEnvironmentVariableA'` 原文与符号缺失清单）
- [x] 补齐 `SetEnvironmentVariableA`、`GetTickCount`、`Sleep`、`GetLastError` 与 Darwin/ Linux `CreateProcessA`（Darwin 走 `_posix_spawn`）
- [x] `macos_asm.c` 链接追加 `-l system`，静态无导入产物哈希不变
- [x] `matumc --manifest compiler/matum.toml` 在 macOS 构建成功且产物可运行（`parse_hello` 期望输出）
- [x] `compiler_pkg` 由 0/20 提升并记录实际通过数；新增 `shim_env_roundtrip` 通过
- [x] `CreateProcessA` 子进程退出码 7 与环境继承探针证据（命令+输出原文）
- [x] 全量对照 MAC-07 基线无意外退化，结果写入 `status.md` §2.1
- [x] 五项文档门禁全绿；`status.md`/`risks.md`/`development-log.md` 本卡各一轮 `+0.1`
- [x] 未验证面（Linux/Windows）与剩余 Win32 垫片缺口写入 `status.md` 与 `risks.md`
- [x] 提示音：done / attention

## 需要同步的文档

- [x] `docs/plan/status.md`（+0.1：§1 MAC-08 条、§2 未验证面、§2.1 基线刷新、归档最旧快照）
- [x] `docs/plan/risks.md`（+0.1：更新 RISK-28 与新增剩余垫片缺口风险）
- [x] `docs/plan/development-log.md`（+0.1：接收归档快照）
- [x] `.ai/bug-log.md`（新增缺陷条目）
- [x] `.ai/task-cards/TC-0188-mac08-win32-shims-darwin.md`、`.ai/task-cards/INDEX.md`
- [x] `.ai/sessions/SESSION-20261227-15.md`、`.ai/sessions/INDEX.md`

## 实际改动 / 偏离项（完成后填写）

- 改动：`backend_gas.c` 共用 `gas_emit_env_shims`（32 槽覆写表+删除墓碑+envp 合并）；Linux `CreateProcessA` 合并 envp、目录错误码、`Sleep(nanosleep 35)`、`GetTickCount(gettimeofday 96)`、`GetLastError`；Darwin `_start` 改 `rdi/rsi/rdx`+`and rsp,-16`、`CreateProcessA` 条件发射 `_posix_spawn`、`Sleep(select 93)`、`GetTickCount(gettimeofday 116)`；`macos_asm.c` 加 `-l system`；新增 `shim_env_roundtrip`。
- 证据：红 `LK005 undefined symbol 'SetEnvironmentVariableA'`；绿 构建/Release 通过，产物运行 `HelloWorld` 输出 `17/9/1/1`，Release 两次构建 sha256 `35fdd95d…`，探针 `spawn 1/0/7`、`envp 1/7/115/104/107/0/1/0`、`envchild2 X=ok`、`envdel H=[]`、`misc 1/1/0/0/183`，`-l system` 有无同哈希 `db32dd1f…`；`compiler_pkg` 12/21；全量 683 PASS/65 FAIL（748 例，102.0s），较基线增 15（`compiler_pkg` +12；`abi` HEAD 独立复跑一致非本卡引入）。
- 版本/门禁：status 0.175、risks 0.19、development-log 0.4、TC Done；索引/站点重建，五项门禁全绿（详细命令与探针原文见 SESSION-20261227-15）。
- 偏离/未决：`darwin_code_header` 入口参数修正为实测必需（原致 exit 139）；归档 TC-0173/0174/0178 共 3 条；Linux/Windows 未实跑；7 垫片空桩 BUG-077/RISK-29；未提交。提示音 done/attention。
