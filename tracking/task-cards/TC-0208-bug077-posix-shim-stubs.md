---
card_id: TC-0208
title: BUG-077 POSIX Win32 兼容垫片 7 个空桩补齐（目录枚举/管道/复制/终止）
level: L2
status: Done
completed: 2026-12-28
owner: funnyddq
created: 2026-12-28
related_fr: [FR-20, FR-21, NFR-03]
related_adr: [ADR-0054]
related_task: [TC-0188, TC-0200, TC-0204]
---

# TC-0208 BUG-077 POSIX Win32 兼容垫片 7 个空桩补齐

## 目标

把 C11 前端 `src/backend/backend_gas.c` 中 Linux `gas_file_trailer` 与 Darwin `darwin_file_trailer` 末尾的 7 个 Win32 兼容垫片从空桩替换为真实 POSIX 语义实现，使 `compiler/` 包（及任意 Matum 程序）在 POSIX 宿主下可用的 Win32 surface 完整：

| 符号 | 当前桩 | 目标语义 |
| --- | --- | --- |
| `FindFirstFileA` | 恒返回 `-1` | `open` + `getdirentries64`（Darwin）/`getdents64`（Linux），填充 320 字节 `WIN32_FIND_DATAA`，返回槽句柄（`slot+1`）或 `-1` |
| `FindNextFileA` | 恒返回 `0` | 继续枚举下一目录项，成功 `1` / 结束 `0` |
| `FindClose` | 恒返回 `0` | `close` + 释放槽位，成功 `1` / 无效句柄 `0` |
| `CreatePipe` | 恒返回 `0` | Darwin `pipe(42)` 双返回值（rax/rdx）；Linux `pipe(22)` 写 `int[2]`；写回两个 `usize` 句柄（fd），成功 `1` |
| `SetHandleInformation` | 恒返回 `0` | `fcntl(F_GETFD/F_SETFD)` 把 `HANDLE_FLAG_INHERIT(1)` 映射为 `FD_CLOEXEC`，返回 `1`/`0` |
| `TerminateProcess` | 恒返回 `0` | `kill(pid, SIGKILL)`（Darwin 37 / Linux 62），失败写 `__matum_last_error`，成功 `1` |
| `CopyFileA` | 恒返回 `0` | `open/read/write/close` 4096 字节分块拷贝，`failIfExists` 时 `O_EXCL`，成功 `1`/失败 `0` 并写 `__matum_last_error` |

同时逐符号补 `tests/compiler_pkg` 探针断言（红→绿证据），`BUG-077` 置 `Fixed`、更新 `RISK-29`；不新增 `skip`、不删除/放宽任何既有用例。实现中如确认 C11 `CreateProcessA` 未对接 `STARTF_USESTDHANDLES`（管道 stdio 重定向）属另一缺口，仅记账（`BUG-090`），不在本卡顺手改。

## 依据（原文引用）

- `.ai/bug-log.md` `BUG-077`：
  - 位置：「`src/backend/backend_gas.c` 的 Linux `gas_file_trailer` 与 Darwin `darwin_file_trailer` 末尾垫片区：`FindFirstFileA` 返回 `-1`；`FindNextFileA`/`FindClose`/`CreatePipe`/`SetHandleInformation`/`TerminateProcess`/`CopyFileA` 返回 `0`」；
  - 建议修法：「按符号逐个补最小语义并各补 1 条断言（沿用 `shim_env_roundtrip` 的临时 `.mtm` 编译运行模式）：`FindFirstFileA/FindNextFileA/FindClose` 需在 Darwin `getdirentries64`/`open` 或 `fdopendir` 语义与 `WIN32_FIND_DATAA` 布局间做映射；`CreatePipe`/`SetHandleInformation` 用 `pipe(2)`（Darwin/Linux raw syscall 号分别核对 SDK `sys/syscall.h` 与 Linux x86_64 表）或用户态缓冲实现；`TerminateProcess` 用 `kill`；`CopyFileA` 用读写循环 + `unlink`/`chmod`」。
- `docs/plan/risks.md` `RISK-29`：「POSIX（Darwin/Linux）Win32 兼容垫片仍有空桩……每补一个符号需同步补 1 条断言（沿用本卡 `shim_env_roundtrip` 模式）」。
- FR-20：「macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受：Tatum `macho64` + Darwin 运行时），按 `plan/macos-hosted-target-plan.md` 的 `MAC` 切片实施中，未落地前不宣称可用」；FR-21 平台抽象；NFR-03。
- ADR-0054 决策 6：「`compiler/src/main.mtm` 与 `codegen_x64.mtm` 增加按宿主选择 Darwin 目标的分支；L2 12 模块固定点与 `tools/verify.py --bootstrap` 在 macOS 上必须全绿」；决策 7：「禁止新增 `skip`」。
- 同宿主义语义参照：`compiler/src/codegen_x64.mtm` `emit_darwin_win64_shims` 的 `CopyFileA`/`FindFirstFileA`/`FindNextFileA`/`FindClose`/`CreatePipe` 实现（`TC-0200` / `BUG-083` 已实测通过）；`docs/plan/status.md` §2 登记 `BUG-077`/`RISK-29` 为剩余 POSIX 垫片缺口。
- `AGENTS.md` §4（确定性、内存、错误处理、L2 护栏）与 §5（先红后绿、断言校验具体值）。
- 本机实测（2026-12-28，macOS 11.7.11 x86_64，SDK `sys/syscall.h`）：`SYS_open=5`、`SYS_read=3`、`SYS_write=4`、`SYS_close=6`、`SYS_pipe=42`、`SYS_fcntl=92`、`SYS_kill=37`、`SYS_getdirentries64=344`；`struct dirent` 偏移实测 `d_reclen@16`、`d_namlen@18`、`d_type@20`、`d_name@21`（`DT_DIR=4`、`DT_REG=8`、`DT_LNK=10`）；`/tmp` 实测 `getdirentries64` 记录长度 32～80 字节（最大名 255 时约 280 字节）。

## 变更级别与理由

**L2（不需要新 ADR）**：改 `src/backend/backend_gas.c` 两个 POSIX trailer 的运行时垫片并跨 `tests/compiler_pkg/test.py` 新增检查；属「补齐既有 Win32 surface 在 POSIX 下的既定语义」（缺陷修复），不改语言语义、IR 契约（`src/ir/**` 零改动）、CLI、公开接口、门禁判定，不新增依赖/目标平台；`ADR-0054`（Accepted）已授权 macOS/Darwin 运行时补齐。

## 加载的上下文

- [x] `AGENTS.md`、`docs/process/task-card.md`、`docs/process/tdd-policy.md`
- [x] `docs/03-requirements.md` FR-20/FR-21/NFR-03、`docs/07-traceability.md`、`docs/adr/0054-macos-x86-64-hosted-target.md`
- [x] `.ai/bug-log.md` `BUG-077`、`.ai/task-cards/TC-0188-*.md`、`TC-0200-*.md`、`TC-0204-*.md`、`docs/plan/risks.md` `RISK-29`、`docs/plan/macos-hosted-target-plan.md` §4 `MAC-08`
- [x] `src/backend/backend_gas.c`（`gas_file_trailer` 619-1184、`darwin_file_trailer` 1374-1957 的全量垫片区与 `.data` 布局）
- [x] `compiler/src/codegen_x64.mtm` 13941-14366（L2 Darwin 版 `CopyFileA`/`__mtm_df_fill`/`FindFirstFileA`/`FindNextFileA`/`FindClose`/`CreatePipe` 实现）
- [x] `compiler/src/main.mtm` 275-385、`compiler/src/pkg_fetch.mtm` 180-243/357-439、`compiler/src/pkg_verify.mtm` 390-450（调用方对 `WIN32_FIND_DATAA` 偏移 0/44、`.`/`..` 过滤与管道句柄的用法）
- [x] `tests/compiler_pkg/test.py`（`_matum_cbytes`、`is_posix_shim`、`add_check` 模式）
- [x] SDK `sys/syscall.h`、`dirent.h` 实测偏移与 syscall 号；Linux x86_64 系统调用表（`open=2/read=0/write=1/close=3/pipe=22/getdents64=217/fcntl=72/kill=62`，本机无 Linux 仅代码审查）

## 允许改动的文件（白名单）

- `src/backend/backend_gas.c`（仅 `gas_file_trailer` 的 Linux POSIX 垫片区、`darwin_file_trailer` 的 Darwin 垫片区及两处 `.bss`/`.data` 槽位；非垫片发射器不动）
- `compiler/src/codegen_x64.mtm`（**范围补充一**：仅 `emit_darwin_win64_shims` 的 `SetHandleInformation`/`TerminateProcess` 两个 L2 Darwin 空桩，使 `verify.py --bootstrap` 的 L2 全量复验能通过新增探针；**范围补充二**：修复 TC-0205 遗留的 L2 回归 `BUG-091`——本单元 `extern` 声明与跨单元 `extern` 声明（共享 `StructReg` 的 `ed_*` 签名表）缺失返回类型，导致 `expr_type_tag` 对 `realloc`/`malloc` 调用回落 `TY_I32()`、`cast(pointer(i32), ...)` 被插入 `movsxd rax, eax` 截断 64 位指针，新增 `ext_decl_ret_type`/`ext_decl_ret_sidx`/`ed_*` 与 `extern_decl_index`/`sr_extern_decl_index` 查询按声明返回类型解析；不动 L2 其它逻辑与固定点结构）
- `tests/compiler_pkg/test.py`（新增 4 条垫片探针检查 `shim_find_file_enum`/`shim_pipe_handle_info`/`shim_copy_file`/`shim_terminate_process`）
- `tests/scripts/bochs_caps.py`、`tests/rom8086/test.py`（**范围补充三**：修复 TC-0207 遗留的 macOS Bochs 2.7 回归 `BUG-092`——`SAFE_LOG_LINES` 按平台去掉非 Windows 不支持的 `warn:` 行，`bochs_guard` 按平台断言，以解除 `verify.py --bootstrap` 的 C11 全量阻塞）
- `.ai/bug-log.md`（`BUG-077` 置 `Fixed` 并补验证记录；如确认新增缺口登记 `BUG-090`；汇总表更新）
- `.ai/task-cards/TC-0208-bug077-posix-shim-stubs.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-18.md`、`.ai/sessions/INDEX.md`
- `.ai/STATUS.md`、`docs/site/`（生成物）
- `docs/plan/risks.md`（`RISK-29` 更新/关闭，+0.1）
- `docs/07-traceability.md`（FR-20 引用补 TC-0208，+0.1）

## 明确禁止

- 不改 Windows MASM/COFF 后端（`src/backend/backend_masm.c`、`backend_8086.c`）、`src/ir/**`、`src/main.c`、`src/platform/**`、`tools/**`、`compiler/matum.toml`；`compiler/src/codegen_x64.mtm` 仅限 `emit_darwin_win64_shims` 的 `SetHandleInformation`/`TerminateProcess` 两处空桩与 `BUG-091` 的 extern 声明返回类型记录（范围补充见白名单）。
- 不改 C11 `CreateProcessA` 的管道 stdio 对接（另记账 `BUG-090`，不在本卡实现）；不实现 `CopyFileA` 的权限/时间戳复制、不实现 `SetHandleInformation` 的其余位。
- 不引入 libSystem 动态导入（不调用 `opendir`/`readdir`/`closedir` 等）；保持 Darwin 产物静态 Mach-O（`CreateProcessA` 条件动态化现状不变）。
- 不新增 `skip`、不删用例、不放宽断言、不改 `verify.py` 门禁、不按进程名杀进程、不碰兄弟仓 `tatum`。
- 未获用户明确授权不执行 `git add`/`git commit`/`git push`。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**
   - `src/backend/backend_gas.c`（Darwin `darwin_file_trailer`）：
     - 新增内部助手 `__matum_dfind_fill`：`edi=slot`、`rsi=&WIN32_FIND_DATAA`；从 `.data` 的 `__matum_dfind_fd[16]`（存 `fd+1`，0 为空槽）、`__matum_dfind_off[16]`、`__matum_dfind_len[16]`、`__matum_dfind_base[16]`、`__matum_dfind_buf[16*1024]` 读状态；缓冲耗尽时 `getdirentries64(fd, buf, 1024, &base[slot])`（`rax=0x2000158`，第 4 参 `r10`）重填；按 `d_reclen@16` 步进、`d_namlen@18`/`d_type@20`/`d_name@21` 填充：`d_type==4`→`0x10`、`==10`→`0x400`、其余→`0x80`；先 320 字节清零，写 attr@0 与 `cFileName@44`（截断 259 + NUL）；耗尽/错误返回 0 并写 attr=0、name `"."`。
     - `FindFirstFileA`：栈缓冲复制并规范化模式（截断 ≤1019，去尾部 `*` 与 `/`/`\` 分隔符），找空槽，`open(dir, O_RDONLY, 0)`（`rax=0x2000005`），失败取 errno 写 `__matum_last_error` 返回 `-1`；成功存 `fd+1`、清 off/len/base、调用 `__matum_dfind_fill`，返回 `slot+1`。
     - `FindNextFileA`：校验句柄 1..16 后调用 `__matum_dfind_fill`；`FindClose`：`close(6)` 并清槽返回 1/0。
     - `CreatePipe`：校验两个出参非零，`pipe(42)` 双返回值写 `*phRead=rax`、`*phWrite=rdx`；失败写 errno 返回 0。
     - `SetHandleInformation`：`fcntl(fd, F_GETFD=1, 0)`（`rax=0x200005C`）校验句柄；`mask & 1 == 0` 直接返回 1；否则按 `flags & 1` 清/置 `FD_CLOEXEC(1)` 后 `F_SETFD=2`；失败写 errno 返回 0。
     - `TerminateProcess`：`kill(pid, SIGKILL=9)`（`rax=0x2000025`），成功 1，失败写 errno 返回 0。
     - `CopyFileA`：4096 字节栈缓冲分块 `open(5)/read(3)/write(4)/close(6)`；源 `O_RDONLY=0`，目标 `O_WRONLY|O_CREAT|O_TRUNC=0x601`（`failIfExists` 时或 `0x800`），mode `0x1A4`；失败路径保存 errno、关闭已开 fd、写 `__matum_last_error` 返回 0；成功清 `__matum_last_error=0` 返回 1。
     - `.data` 末尾新增上述 5 个 `__matum_dfind_*` 槽（沿用「BSS 并入 .data」约定，`resq`/`resd`/`resb`）。
   - `src/backend/backend_gas.c`（Linux `gas_file_trailer`）：与 Darwin 同结构、同符号名/同槽位，替换为 Linux 系统调用与错误约定（`open=2`/`read=0`/`write=1`/`close=3`/`pipe=22`/`getdents64=217`/`fcntl=72`/`kill=62`；错误 `rax<0` 取 `neg` 写 errno；`pipe` 经 `rdi=int fds[2]` 返回 0/负值；`linux_dirent64` 布局 `d_reclen@16`/`d_type@18`/`d_name@19`；`.bss` 新增同组槽位）。
   - `tests/compiler_pkg/test.py`：沿用 `_matum_cbytes` 与临时 `.mtm` 编译运行模式，新增 4 条自定义检查（Python 侧准备/清理临时目录、文件与符号链接不涉及；Windows 走真实 Win32 API 同断言）：
     - `compiler_pkg/shim_find_file_enum`：Python 创建 `<build>/_cp_shim_enum_<pid>/`，内含 `a.txt` 与子目录 `sub`；探针用 `FindFirstFileA("<dir>/<sep>*", fd)` 枚举，跳过 `name[0]=='.'`，统计普通文件 1、目录 1、名字 `a.txt`/`sub` 各命中 1，`FindClose(h)!=0`；另断言缺失目录的 `FindFirstFileA` 返回 `-1`。输出 `shim-enum-ok files=1 dirs=1`。
     - `compiler_pkg/shim_pipe_handle_info`：`CreatePipe` 成功 → `SetHandleInformation(hr, 1, 0)` 非零 → `WriteFile(hw, "pipe", 4)` 成功且写入数 4 → `CloseHandle(hw)` → `ReadFile(hr, buf, 16)` 得 4 字节 `pipe` → `CloseHandle(hr)`；POSIX 追加断言无效句柄（`999999`）的 `SetHandleInformation` 返回 0。输出 `shim-pipe-ok`。
     - `compiler_pkg/shim_copy_file`：Python 写源文件内容 `copy-src-42\n`；探针 `CopyFileA(src,dst,0)!=0`、`CopyFileA(src,dst,1)==0`（目标已存在必须失败）；Python 核对目标文件内容与源逐字节一致。输出 `shim-copy-ok`。
     - `compiler_pkg/shim_terminate_process`：POSIX 分支经 `CreateProcessA(null, "exec sleep 30", ...)` 创建子进程 → `TerminateProcess(hProc, 1)!=0` → `WaitForSingleObject(hProc, 1000)` 回收 → `CloseHandle`；另断言无效 pid（`2147483647`）返回 0。Windows 分支仅断言无效句柄返回 0（不派生外部命令）。输出 `shim-term-ok`。
   - 文档/台账：`.ai/bug-log.md`（`BUG-077` `Fixed` + 证据 + 新增 `BUG-090` 若确认）、`docs/plan/risks.md`（`RISK-29`）、`docs/07-traceability.md`、本卡、会话、索引、站点。

2. **技术取向**
   - **raw syscall 零动态导入**：沿用 `backend_gas.c` 两端「纯系统调用、零 libc 静态链接」口径；Darwin 不用 `opendir/readdir`（L2 在 TC-0200 已确认 Tatum 不接受 `$INODE64` 符号后缀），目录枚举走 `getdirentries64` 自建 16 槽状态，保持未调用 `CreateProcessA` 的静态 Mach-O 不变。
   - **与 L2 `emit_darwin_win64_shims` 语义对齐**：同样的 320 字节 `WIN32_FIND_DATAA`（attr@0：目录 `0x10`/符号链接 `0x400`/普通 `0x80`，name@44）、同样 16 槽、句柄即 fd；L2 已实测通过 `checksum`/`fetch`/`git`/`registry` 调用方语义，C11 移植时只换寄存器约定（SysV `rdi/rsi/rdx/rcx/r8/r9`）与 syscall 号/错误约定。
   - **每槽 1024 字节 dirent 缓冲**：实测 Darwin 目录项 32～80 字节、最长名约 280 字节，1024 可容纳至少 1 条且耗尽自动重填；较 L2 的 4096×16 降低 Darwin `.data` 零填充增量到 16 KiB。
   - **错误码一致**：失败把 errno 写入 `__matum_last_error`（与 `DeleteFileA`/`CreateDirectoryA`/`RemoveDirectoryA` 同口径，供 `GetLastError()` 与清理循环判定）；成功清零返回 1。
   - **`SetHandleInformation` 语义映射**：`HANDLE_FLAG_INHERIT` ↔ `FD_CLOEXEC` 互逆，通过 `fcntl` 真实生效（`pf_run_capture` 对读端调 `(mask=1, flags=0)` 即设 CLOEXEC，后续 `CreateProcessA` 管道对接的前置）。

3. **兼容性与影响面**
   - Windows：`backend_masm.c` 路径零改动，Windows C11 产物（真实 Win32 API）逐字节不变；新增探针在 Windows 上走真实 Win32 API，断言与 POSIX 同值（无效句柄/PID、`failIfExists`、`.` 过滤均按 Win32 文档语义成立），需 Windows `python tools/verify.py --bootstrap` 复核。
   - macOS：所有 C11 产物的 trailer 文本与 `.data` 增大（约 16 KiB 零填充 + 数百行汇编文本）；未调用 `CreateProcessA` 的产物仍为静态 Mach-O（新增实现不引用 libSystem）；既有 760+ 用例断言不变，预期全绿；L2 固定点由 L2 前端自编译产出，C11 改动仅改变 `l2_stage1`（C11 编译产物）的垫片文本，不改变其语义输出，固定点预期不变（实跑确认）。
   - Linux：`gas_file_trailer` 同构实现按系统调用表代码审查，本机无 Linux 宿主，未实跑（登记未验证面，待 Linux CI 复验）；Linux 产物语义与 Darwin 同构。
   - 不改 `src/ir/**`（I-02）、CLI、公开契约、IR 契约、测试框架与门禁。

4. **被否决方案及理由**
   - **否决 A：Darwin 用 libSystem `opendir/readdir/closedir` 实现目录枚举。** 引入动态导入（所有引用 `FindFirstFileA` 的产物变为动态 Mach-O），且 TC-0200 已实测 Tatum 不接受 macOS dirent 符号 `$INODE64` 后缀；违背后端零 libc 口径。
   - **否决 B：只补 Darwin trailer，Linux 端保留空桩。** `BUG-077` 位置与 `RISK-29` 同时覆盖 Darwin/Linux；只修一半不能置 `Fixed`，Linux 调用方仍无目录/管道/复制能力。
   - **否决 C：改调用方绕开这些 Win32 API（如在 `compiler/src/` 增加 POSIX 分支）。** 扩大范围且破坏 Win32 surface 双前端/双平台一致；探针也无法检验垫片真实语义。
   - **否决 D：沿用「返回 0/1 的成功桩」满足 `rf_run_capture` 忽略返回值的现状。** `BUG-077` 明确要求逐符号真实语义；成功桩会让探针与后续 `CreateProcessA` 管道对接建立在假语义上。
   - **否决 E：把 `CreatePipe`/`SetHandleInformation` 与 `CreateProcessA` 管道 stdio 对接合并本卡实现。** 超出 `BUG-077` 7 符号清单，且 `CreateProcessA` 的 `_posix_spawn_file_actions_*` 需新增 libSystem 动态导入与 `si` 解析，属独立缺口；按红线 4 记账 `BUG-090` 另卡处理。

5. **验证方式与期望值来源**
   - 红阶段（先写探针、未改实现）：`python3 tools/build.py` 后 `python3 tools/test.py --compiler build/debug/matumc -c compiler_pkg` → 既有 22 条通过 + 新增 4 条 FAIL（`FindFirstFileA` 返回 `-1`、`CreatePipe` 返回 0、`CopyFileA` 返回 0、`TerminateProcess` 返回 0）；记录命令与实际输出。
   - 绿阶段：实现后重跑同命令 → **26/26**（4 条探针输出与期望逐字符一致，`CopyFileA` 目标内容 Python 核对一致）；随后 `python3 tools/verify.py --bootstrap` → 文档/协作门禁全过、Release 构建通过、C11 全量 0 FAIL、L2 12 模块固定点 OK、L2 全量复验 0 FAIL → `VERIFY OK`；两次 `python3 tools/bootstrap.py --mode l2` 固定点 SHA-256 一致。
   - 期望值来源：Win32 API 文档语义（`FindFirstFileA`/`FindNextFileA`/`FindClose`/`CreatePipe`/`SetHandleInformation`/`TerminateProcess`/`CopyFileA`）；L2 `emit_darwin_win64_shims`（`TC-0200` 已实测）；`compiler/src/{main,pkg_fetch,pkg_verify}.mtm` 的字段偏移与过滤约定；探针的固定期望输出 `shim-enum-ok files=1 dirs=1`/`shim-pipe-ok`/`shim-copy-ok`/`shim-term-ok` 与退出码 0。
   - Linux 侧：本机不可执行，按 Linux x86_64 系统调用表与 `linux_dirent64` 布局代码审查；登记未验证面。

## 测试计划（先于实现填写）

- 新增 / 修改的用例（`tests/compiler_pkg/test.py`）：`compiler_pkg/shim_find_file_enum`、`compiler_pkg/shim_pipe_handle_info`、`compiler_pkg/shim_copy_file`、`compiler_pkg/shim_terminate_process`；不改既有 22 条。
- 红阶段命令与预期失败：`python3 tools/build.py && python3 tools/test.py --compiler build/debug/matumc -c compiler_pkg` → 新增 4 条 FAIL、既有 22 条 PASS。

## 验收

- [x] 红阶段：先写用例并看到 4 条新增检查失败（改前 `shim_find_file_enum` exit=1、`shim_pipe_handle_info` exit=1、`shim_copy_file` exit=1 且目标未生成、`shim_terminate_process` exit=3）
- [x] 绿阶段：实现后 `python3 tools/test.py --compiler build/debug/matumc -c compiler_pkg` 26/26，记录通过数
- [x] `python3 tools/verify.py --bootstrap` 通过；两次 `python3 tools/bootstrap.py --mode l2` 固定点一致
- [x] `python3 tools/gen_ai_index.py` 与 `python3 tools/gen_docs_site.py` 已更新索引/站点
- [x] 受控文档已 `--bump` 且本卡只升一轮（`docs/plan/risks.md`、`docs/07-traceability.md`）
- [x] `BUG-077` 置 `Fixed`、`RISK-29` 更新/关闭；新增缺口（如有）已记账
- [ ] 提示音：done
- [ ] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `docs/07-traceability.md`（FR-20 补 TC-0208，+0.1）
- [x] `docs/plan/risks.md`（RISK-29，+0.1，0.21→0.22）
- [x] `.ai/bug-log.md`（`BUG-077` Fixed、汇总表；新增 `BUG-090`/`BUG-091`/`BUG-092`）
- [x] `.ai/sessions/SESSION-20261228-18.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`

## 实际改动 / 偏离项（完成后填写）

- `src/backend/backend_gas.c`：Linux `gas_file_trailer` 与 Darwin `darwin_file_trailer` 7 个垫片按设计方案实现（目录枚举 16 槽 + 1024 缓冲、`pipe`、`fcntl`、`kill`、分块 `CopyFileA`），两端各新增 5 个 `__matum_dfind_*` 数据槽；Linux 侧按 x86_64 系统调用表与 `linux_dirent64` 布局代码审查，本机无 Linux 未实跑。
- `compiler/src/codegen_x64.mtm`：`emit_darwin_win64_shims` 的 `SetHandleInformation`/`TerminateProcess` 空桩补齐；`expr_type_tag` 对 `extern` 声明调用按声明返回类型解析（`CodegenCtx.ext_decl_ret_*` + `StructReg.ed_*` 跨单元签名表 + `extern_decl_index`/`sr_extern_decl_index`，`BUG-091`）。
- `tests/compiler_pkg/test.py`：新增 1d 段 4 条探针（`run_shim_probe` + `shim_find_file_enum`/`shim_pipe_handle_info`/`shim_copy_file`/`shim_terminate_process`），不改既有 22 条。
- 偏离/范围补充三（`BUG-092`）：`tests/scripts/bochs_caps.py` 的 `SAFE_LOG_LINES` 按平台分支（非 Windows 去掉 Bochs 2.7 不支持的 `warn:` 行），`tests/rom8086/test.py` 的 `bochs_guard` 同步按平台断言；`rom8086` 17/17、`x64_os` 8/8 恢复通过。
- 新登记：`BUG-090`（C11 POSIX `CreateProcessA` 忽略 `STARTF_USESTDHANDLES`，Open）、`BUG-091`（TC-0205 L2 extern 调用指针截断回归，Fixed）、`BUG-092`（TC-0207 macOS Bochs 2.7 `warn:` 回归，Fixed）。
- 新增 4 条探针在 C11 与 L2 编译器下均通过；`compiler_pkg` 26/26、`memory` L2 15/15、`rom8086`+`x64_os` 25/25；L2 固定点两次 SHA-256 一致 `996B327BE1C95AA6AC41CA2BDE1FB18F667E66734194EC1CB4F8F0278E8B9E70`；`verify.py --bootstrap` 结果见会话交接与 `.ai/STATUS.md`。
