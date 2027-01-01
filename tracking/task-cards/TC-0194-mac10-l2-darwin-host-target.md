---
card_id: TC-0194
title: MAC-10 L2 自举前端 Darwin 宿主目标（Tatum 语法 + Darwin Win32 垫片 + 默认目标按宿主）
level: L2
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-13, FR-20, FR-30]
related_adr: [ADR-0054, ADR-0052, ADR-0040]
related_task: [TC-0190, TC-0193]
---

# TC-0194 MAC-10 L2 自举前端 Darwin 宿主目标

## 目标

在 **Windows 与 Linux 既有行为逐字节不变** 的前提下，让 L2 自举编译器（`compiler/src/`，由 C11 `matumc --manifest compiler/matum.toml` 编出）在 macOS x86_64 宿主上默认产出可直接运行的 Mach-O 可执行文件：

- 生成路径复用既有 Win64 代码生成（Win64 ABI + 内置 `__matum_*` 运行时），在 `emit_unit_mod` 末尾把 MASM 文本转成 **Tatum 语法**（`--syntax=tatum -f macho64`），并附加 **Darwin 版 Win32 surface 垫片**（`ExitProcess`、`GetStdHandle`、`WriteFile`、`ReadFile`、`CreateFileA`、`CloseHandle`、`GetProcessHeap`、`HeapAlloc`、`HeapReAlloc`、`HeapFree`、`GetCommandLineA`、`GetEnvironmentVariableA`、`SetEnvironmentVariableA`、`CreateProcessA`（libSystem `_posix_spawn`）、`WaitForSingleObject`、`GetExitCodeProcess`、`GetFileAttributesA`、`DeleteFileA`、`CreateDirectoryA`、`RemoveDirectoryA`、`MoveFileA`、`CopyFileA`、`GetCurrentProcessId`、`Sleep`、`GetLastError`、`GetTickCount`、`FindFirstFileA`、`FindNextFileA`、`FindClose`、`CreatePipe`、`SetHandleInformation`、`TerminateProcess`）。
- 新增宿主目标 `darwin-x64`；未显式 `--target=` 时在 macOS 宿主默认选择 Darwin（运行时探测），其它宿主默认行为不变；`--target=linux-x64`、`--target=x64-freestanding`、`--target=8086-rom` 行为不变。
- 驱动侧工具链调用、路径分隔符（`/`）与临时目录清理按 Darwin 宿主收敛；Windows 仍为 `\` 与 `cmd /c` 分支字面不变。
- 验收：L2 编译器（`build/compiler_pkg_test`，C11 由 `compiler/matum.toml` 编出）在 macOS 上能把 `HelloWorld`/`fib`/`sys`/`abi`/`modern`/多文件编成 Mach-O 并真实运行得到既有期望输出；L2 自举 Stage1（`matumc --manifest`）→ Stage2 → Stage3 二进制 SHA-256 固定点一致。

> 授权依据：用户 2026-12-28「继续」（接上一轮汇报「下一步按计划是 `MAC-11`…需新开任务卡」；`MAC-11` 依赖 `MAC-10`，故先开本卡）。`TC-0193`（`MAC-04b`）已提交 `3080c57`；`TC-0192`（`MAC-04`）已提交 `5eb5a20`；`TC-0190`/`TC-0191` 已提交 `9868cee`。用户「继续」即按前例（TC-0193 时「继续开发」后 Draft→In Progress 直接开工）确认本卡五要素并开工。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-10`：「`compiler/src/main.mtm`、`compiler/src/codegen_x64.mtm`：Darwin 宿主目标、系统调用、入口、stdio、链接参数、默认目标按宿主选择」；验收「L2 编译器在 macOS 产出可运行 Mach-O；`--target=linux-x64`（或既有 Linux 目标）行为不变；`tools/bootstrap.py --mode l2` 在 macOS 跑通 12 模块固定点一致」。
- 同文件 §2.2：「L2 自举前端无 Darwin 目标——`compiler/src/main.mtm` 仅识别 `8086-rom`/`x64-freestanding`/`linux-x64`，默认汇编与链接写死 `tatum ... win64`/Linux 垫片」。
- 同文件 §7 风险：「L2 自举前端改动面大 → `MAC-10`/`MAC-11` 独立成卡，只动驱动与目标选择；每步跑 L2 固定点与 `verify.py --bootstrap`」。
- `docs/plan/status.md` §2.1：全量 46 套件 757 例 **746 PASS / 11 FAIL**；余 11 条归 `MAC-11`（`compiler_pkg` 9：`compile_run_hello`/`compile_run_fib`/`compile_run_sys`/`compile_run_abi`/`direct_o_hello`/`multifile_link`/`self_compile_fixed_point`/`compile_run_modern`/`manifest_self_build`；`l2_tmp_isolation` 2）。
- L2 现状（本机探针 2026-12-28）：`-S` 可出 700 行 Win64 MASM（`EXTERN X:PROC`、`PUBLIC main`、`.data`/`.code`、`PROC/ENDP`、`DUP(n)`、裸 `lea rcx, sym`、`ptr` 修饰）；`main.mtm` 的目标解析/`assemble_one`/`run_tatum_link`/`link_tail`/路径拼接（写死 `92`、`cmd /c`、`-lkernel32`）与 `codegen_x64.mtm` 的 Linux 三件套（`is_linux_shim_sym` 30 名、`emit_linux_win64_shims`、`convert_masm_to_linux`）位置已探明（行号见实现记录 `SESSION-20261228-06.md`）。
- C11 Darwin 参照（`backend_darwin` 1309-2009）：LC_MAIN `_start`（`rdi/rsi/rdx`、`and rsp,-16`）、syscall `rax=0x2000000+号` + `CF` 判错、`mmap(197)` 堆、`_posix_spawn` 子进程、BSS 并入 `.data`、汇编/链接用 `tatum --syntax=tatum -f macho64` + `tatum-link -e _start -l system`。Tatum 语法探针：`section`/`times`/`[rel sym]`/`ALIGN 16`/无标签 `dq` 可行；裸 `lea rcx, sym` 报 AS103 须改写 `[rel sym]`；`tatum-link` 输出确定性（两次 sha256 一致）。
- `compiler/matum.toml` 12 模块；`src/lib/sys.mtm` 仅 extern 8 个 Win32 API；`stdio.mtm` 引用由 L2 内置 `__matum_*` 运行时覆盖，不解析平台文件。

## 变更级别与理由

**L2**：新增目标选择分支与宿主探测、`compiler/src` 两文件（超过单文件/公开 CLI 行为）、生成产物格式从 COFF64/ELF64 扩到 Mach-O；`--target=darwin-x64` 属对 CLI 的**新增**选项（不破坏既有），默认目标在 macOS 上改变。`ADR-0054` 已 Accepted（路线 A 批准 macOS hosted 目标），本卡是其切片。无新不变量改动；不改 `src/`、不改 `tools/`、不改测试夹具、不改兄弟仓 `tatum`。

## 加载的上下文

- [x] `AGENTS.md`、`docs/plan/macos-hosted-target-plan.md` §2.2/§4/§7、`docs/plan/status.md` §2.1
- [x] `compiler/src/main.mtm`（路径/临时目录、`assemble_one`/`run_tatum_link`、目标解析、mode 2 主流程）
- [x] `compiler/src/codegen_x64.mtm`（Linux 目标：`set_linux_x64`、`is_linux_shim_sym`、`emit_linux_win64_shims`、`convert_masm_to_linux`、`emit_unit_mod` 尾部）
- [x] `src/backend/backend_gas.c`（`backend_darwin` 垫片与入口参考，只读）、`src/platform/macos/macos_asm.c`（只读）、`src/lib/sys.mtm`
- [x] `tests/compiler_pkg/test.py`（理解 9 条失败的期望输出与调用形态，本卡不改）

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（新增 Darwin 转换器、Darwin Win64 垫片与开关）
- `compiler/src/main.mtm`（`--target=darwin-x64`、宿主探测默认目标、Darwin 工具链/链接参数、路径分隔符与临时目录清理）
- `docs/09-operations.md`、`docs/plan/status.md`、`docs/plan/macos-hosted-target-plan.md`（如仅状态注记；正文改动按 +0.1）
- `.ai/task-cards/TC-0194-mac10-l2-darwin-host-target.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-06.md`、`.ai/sessions/INDEX.md`
- `.ai/handoff-practices.md`、`.ai/bug-log.md`（本次新结项如有）
- `docs/site/`（生成物）

## 明确禁止

- 不改 `src/**`（C11 编译器/平台层）、不改 `tests/**`、不改 `tools/**`（`tools/bootstrap.py` 的 Darwin 分支与 `compiler_pkg`/`l2_tmp_isolation` 夹具属 `MAC-11` 另卡）、不改 `compiler/matum.toml`、不改兄弟仓 `tatum`（只读；缺口按红线 11 记账）。
- 不新增任何 `skip`、不削弱既有测试断言；不为过测试改既有期望值。
- 不改 Windows/Linux 既有分支的字面命令与路径分隔符（`\`、`cmd /c`、`--syntax=masm -f win64`、`-lkernel32`、`--image-base 0x400000 -e matum_start --subsystem console` 等）：用 `if (g_target_darwin != 0)` 新分支承载，非 Darwin 路径保持原样。
- 未获用户明确授权不执行 `git add`/`git commit`/`git push`。

## 设计方案（五要素）

1. **改动点与文件**
   - `compiler/src/codegen_x64.mtm`
     - 新增 `let g_darwin_x64: i32 = 0;` 与 `public unsafe function set_darwin_x64(flag: i32): void { g_darwin_x64 = flag; }`。
     - 新增 `emit_darwin_win64_shims(ab)`（Tatum 语法，约 500 行 `ab_str` 字符串）：`_start`（`mov [rel __mtm_argc], rdi` / `argv` rsi / `envp` rdx、`and rsp, -16`、`xor rbp, rbp`、`call matum_start`，返回后 `mov edi, eax; mov eax, 0x2000001; syscall`）与 32 个 Win32 名垫片（入口按 **Win64 参数寄存器 rcx/rdx/r8/r9 + 第 5 参 `[rsp+40]`** 取值，内部转 Darwin syscall/`_posix_spawn`）：
       - 垫片语义逐条照 C11 `backend_darwin`（syscall 号与 errno→`__mtm_last_error` 映射见实现）：`ExitProcess`/`GetStdHandle`/`CreateFileA`/`ReadFile`/`WriteFile`/`CloseHandle`/`DeleteFileA`/`CreateDirectoryA`/`RemoveDirectoryA`/`MoveFileA`/`GetCurrentProcessId`/`Sleep`/`GetLastError`/`GetTickCount` 转对应 Darwin syscall（`mmap(197)` 堆 bump、`gettimeofday` 换算 ms 等）；`GetProcessHeap`→1、`HeapAlloc`→`mmap` 头 16 字节存 size、`HeapReAlloc`→新块+`rep movsb` 复制旧头、`HeapFree`→1；`GetCommandLineA`/`GetEnvironmentVariableA` 复用 Linux 垫片逻辑（标签 `__mtm_*` 无点号，envp 来自 `_start` rdx）；`SetEnvironmentVariableA`→返回 1 桩（不注入子进程 env，登记未验证面）；`CreateProcessA`→`_posix_spawn("/bin/sh -c <cmdline>")` 写 `[pi]=pid`（push rbx/r12/r13+sub 48 保证 SysV 栈对齐）；`WaitForSingleObject`→`wait4(7)` 缓存 exit code、`GetExitCodeProcess` 读缓存；`GetFileAttributesA`→stat 系调用判目录 16/文件 128（实现时由 stat(188) 改 stat64(338)，见「实际改动」）；`FindFirstFileA`→-1、`FindNextFileA`/`FindClose`/`CreatePipe`/`SetHandleInformation`/`TerminateProcess`/`CopyFileA`→空桩。
       - 数据段（Tatum，仅 `is_lib==0`）：`extern _posix_spawn`；`section .data` 内 `__mtm_sh_path`/`__mtm_sh_flag`/`__mtm_brk_cur`/`__mtm_argc/argv/envp`/`__mtm_last_exit`/`__mtm_last_error`/`__mtm_cmdline_init`/`__mtm_cmdline`（BSS 并入 `.data` 规避 `__bss` 跨页缺陷）。
     - 新增 `convert_masm_to_darwin(src_ab, out_ab, is_lib)`：逐行转换（复用 `line_starts_with`/`line_ends_with`/`find_sub_in_line`/`emit_line_strip_ptr` 思路）：
       - `END` 丢弃；`    .data` → `section .data`；`    .code` → `section .text`；
       - `EXTERN X:PROC`：`is_lib==0` 且 `is_darwin_shim_sym(X)`（同 Linux 的 30 个 + `GetTickCount`/`SetEnvironmentVariableA`，复用 `is_linux_shim_sym` 并补两名字）→ 跳过；否则 `extern X`；
       - `PUBLIC X` → `global X`；`X PROC` → `X:`；`X ENDP` → 空行；
       - 数据行：`name DB ...` → `name: db ...`；` DUP(0)`→` times N db 0`；` DUP(?)`→` times N db 0`；` DQ ` → `name: dq ...`（无标签续行 ` DQ hi` → `    dq hi` 保留）；`    ALIGN n` 原样保留（探针通过）；
       - `    lea REG, SYM`（逗号后非 `[`）→ `    lea REG, [rel SYM]`；其余指令行剥 ` ptr`；
       - 末尾 `if (is_lib == 0) { ab_str(out_ab, "extern _posix_spawn\n"); emit_darwin_win64_shims(out_ab); }`。注意 shim 的 `extern _posix_spawn` 与 Tatum 语法位置均在头部或末尾 `extern` 均合法（放头部一次）。
     - `emit_unit_mod` 末尾：
       ```matum
       if (g_darwin_x64 != 0) { ... convert_masm_to_darwin(..., is_lib); 替换 out_ab }
       else if (g_linux_x64 != 0) { 原 Linux 转换不动 }
       ```
   - `compiler/src/main.mtm`
     - 新增 `let g_target_darwin: i32 = 0;`、`let g_host_detected: i32 = 0;`。
     - 新增 `unsafe function path_sep_byte(): byte { if (g_target_darwin != 0) { return cast(byte, 47); } return cast(byte, 92); }`；`ensure_tmp_work_dir` 的补尾 `92`、`cleanup_tmp_work_dir` 的 `"\\"`/`"\\*"`、`rom8086`/`freestanding`/mode 2 的 `"\\"` 路径拼接改用该 helper（非 Darwin 仍 92）。
     - 新增 `unsafe function host_is_darwin(): i32`：`GetFileAttributesA("/System/Library/CoreServices") == cast(u32, 16)`（`extern function GetFileAttributesA` 加入 main.mtm extern 列表；该名已在 C11/L2 的 Darwin 垫片集合中）。
     - 目标解析（2172-2187）：
       - `--target=darwin-x64` → `g_target_darwin = 1; codegen_x64::set_darwin_x64(1);`
       - 未显式给 `--target=` 且 `host_is_darwin() != 0` → 同置 Darwin（在参数循环结束/开始时决定；置于参数循环后、`g_linux_asm_dialect_set` 检查前；显式 `--target=` 任一项都覆盖默认）。
       - 错误文案 supported 列表补 `darwin-x64`（新增目标属扩展；Windows/Linux 未改字面分支）。
     - `assemble_one`：在 `if (g_target_linux != 0) {...}` 前插入 `if (g_target_darwin != 0) {...}`：`tatum --syntax=tatum -f macho64 -o "<obj>" "<asm>"`，失败依次试 `../tatum/build/release/bin/tatum`、`../tatum/build-release/bin/tatum`（同 Linux 风格，无 `cmd /c`、无 `>nul`）。
     - `run_tatum_link`：新增 `if (g_target_darwin != 0) {...}` 分支：`tatum-link -e _start -l system` + `link_tail`；fallback 兄弟仓路径同上；失败打印 `error: tatum-link failed` 返回 1。
     - mode 2 `link_tail`（2531 附近）：`if (g_target_linux != 0 || g_target_darwin != 0) { tp = cmd_append_str(link_tail, 0, " -o \""); }`，Darwin 不加 image-base/subsystem。
     - `cleanup_tmp_work_dir`：Darwin 分支不依赖 `FindFirstFileA` 枚举，按已知名删除：`u0..u63 .asm/.obj`（以 `u`+十进制+`.asm`/`.obj`，最多 64 单元）、`rom8086.asm`、`freestanding.asm`，再 `RemoveDirectoryA`（失败最多 3 次短重试）；Windows 原通配清理逻辑字面不变。
     - 在启动时（参数解析后）如 `g_target_darwin != 0` 调 `codegen_x64::set_darwin_x64(1)`。
   - 文档（收口）：`docs/09-operations.md` 升版（坑表：L2 Darwin 目标转换点 `lea sym` 须 `[rel sym]`、Tatum 无点号局部标签、Darwin 下 L2 `SetEnvironmentVariableA` 不注入子进程 env 等）；`docs/plan/status.md` 升版（MAC-10 条与实测）；`docs/plan/macos-hosted-target-plan.md` 按需（`MAC-10` 行状态注记，`version` +0.1）；`.ai/handoff-practices.md`；本卡 Done；`SESSION-20261228-06.md`；索引与站点。

2. **技术取向**
   - 复用 L2 既有「Win64 代码生成 + 文本转目标语法 + Win32 surface 垫片」三段式（`convert_masm_to_linux`/`emit_linux_win64_shims` 的 Darwin 同构件），**不**改指令选择/寄存器分配/Win64 ABI；Darwin 与 Linux 的差异只在转换语法（Tatum vs NASM）、syscall 约定（`0x2000000+号`、CF 判错）、入口（LC_MAIN `rdi/rsi/rdx`）、`CreateProcessA` 用 `_posix_spawn`、BSS 并入 `.data`。
   - 垫片语义以 **C11 `backend_darwin`** 为单一参照（同一宿主上双前端行为一致，I-05）；参数寄存器按 L2 调用方实际使用的 Win64（rcx/rdx/r8/r9）。
   - 宿主探测走 `GetFileAttributesA("/System/Library/CoreServices")==16`，不读环境变量、不依赖外部命令；`--target=` 显式值始终优先。
   - 改动全部走新增分支/新增函数，非 Darwin 路径字面保持（可 diff 核对）。

3. **兼容性与影响面**
   - Windows：`host_is_darwin()` 为假（`GetFileAttributesA` 返回 `INVALID_FILE_ATTRIBUTES`），默认目标仍 Win64/MASM；`assemble_one`/`run_tatum_link`/`link_tail` 原 `else` 分支逐字节不变；`path_sep_byte()` 返回 `92`；`cleanup_tmp_work_dir` 原 `FindFirstFileA` 路径不变。需 Windows 侧 `python tools/verify.py --bootstrap` 复核（登记未验证面）。
   - Linux：默认目标未改（仍既有 Win64 默认；`--target=linux-x64` 原分支不动）；`path_sep_byte()` 返回 `92`；仅 `cleanup`/路径拼接改成 helper 调用（返回值相同）。Linux 宿主验证登记未验证面。
   - macOS：默认目标 Darwin；`--target=linux-x64` 仍可显式产出 ELF（仅汇编/链接，不可在本机运行）；`--target=x64-freestanding`/`8086-rom` 原分支不动（注意 freestanding 的 `assemble_freestanding_one` 仍 `cmd /c`；不在本卡验收，登记范围外）。
   - 风险：① `CreateProcessA` 的 `_posix_spawn` 调用需 `tatum-link -l system` 解析 `_posix_spawn`（C11 已验证同路径）；② 自举固定点要求 `tatum-link` 输出确定（探针确认两次 sha256 一致）；③ L2 编译器 `sys_exec` 通过 `/bin/sh -c` 调 `tatum`/`tatum-link`，依赖 `PATH` 含 tatum（测试框架 `prepare_env` 已注入，本机探针手动加 PATH）；④ `SetEnvironmentVariableA` 为桩，子进程不继承 L2 设置的 `TMPDIR`（清理按名删除兜底，残留风险登记）；⑤ 大段新 shim 的汇编文本需逐条实跑验证（`HelloWorld`/`fib`/`sys`/`abi`/`modern`/多文件/自举）。

4. **被否决方案与理由**
   - **否决 A：为 L2 新增一套 SysV ABI 的代码生成（照 C11 `CODEGEN_DARWIN`）。** 需改 `codegen_x64.mtm` 寄存器分配/调用约定/栈帧全部假设，双前端一致性与自举固定点风险最大；Linux 目标已证明「Win64 生成 + 目标垫片」可行，沿用同模式改动面可控。
   - **否决 B：在 macOS 上让 L2 生成 NASM 语法或换用其它汇编器。** 平台层既定为 Tatum 原生语法 + `macho64`（MAC-01/06，C11 同路）；NASM 语法的 Mach-O 支持未验证且引入第二个方言面。
   - **否决 C：在 macOS 上用 `--target=linux-x64` 产 ELF 再借虚拟机/Rosetta 运行。** 不满足「macOS 原生 Mach-O 可运行」与计划目标；且测试要求直接执行产物。
   - **否决 D：不加默认探测，只加 `--target=darwin-x64` 由夹具显式传入。** 计划 MAC-10 明确「默认目标按宿主选择」；且 `compiler_pkg` 的既有 `-o`/`-S` 调用不带 `--target`，不默认探测则无法在 MAC-11 做到「既有夹具不改字面即通过」。
   - **否决 E：让 Linux 宿主也默认 `--target=linux-x64`（一把按宿主选择）。** 会改变 Linux 既有默认目标契约与 `compiler_pkg` 在 Linux 的行为，超出本卡验收；登记为范围外（如需另开卡）。
   - **否决 F：实现 Darwin `FindFirstFileA/FindNextFileA`（opendir/readdir）以复用原清理循环。** 需引入 libSystem `opendir/readdir/closedir` 或 getdirentries 解析，面大且仅为清理目录；改按已知中间文件名删除即可满足清理目标，Windows/Linux 原循环不动。

5. **验证方式与期望值来源**
   - 红（改前，本机如实记录）：`build/compiler_pkg_test` 在 macOS 上 `-S` 可出 MASM，但 `-o`/默认模式走 `cmd /c tatum --syntax=masm -f win64` 与 `tatum-link -lkernel32` 失败；`tests/compiler_pkg` 当前 `12/21`（9 条依赖 L2 编译器产出可运行产物）；`tests/compiler_pkg/build_pkg`/`build_pkg_tatum` 现绿（`build/compiler_pkg_test` 存在）。
   - 绿（改后，本机实测）：
     - `build/debug/matumc --manifest compiler/matum.toml -o build/l2_stage1`（C11 编 L2，Stage1）成功；`build/l2_stage1 tests/basics/HelloWorld.mtm -o /tmp/.../hello` 产出 Mach-O（读头 `0xfeedfacf`、cputype `0x01000007`、filetype 2）并运行输出 `Hello, World!`；
     - 同编译器对 `fib`（期望 `13\n12\n99`）、`sys`（`14\n15\n42\n77\n88\n88`）、`abi`（`24\n8\n140\n5\n77\n109`）、`modern`（`167\n65288\n9\n16`）、多文件（`47`）逐值一致（期望取自 `tests/compiler_pkg/test.py` 原文）；
     - L2 自举固定点：`l2_stage1 --manifest compiler/matum.toml -o build/l2_stage2`，`l2_stage2 --manifest compiler/matum.toml -o build/l2_stage3`，`sha256(l2_stage2)==sha256(l2_stage3)`；
     - `--target=linux-x64` 产出仍为 ELF64（文件头 `0x7f ELF`），不回归；
     - `tests/compiler_pkg`（经 `tools/test.py -c compiler_pkg`）改后计数与红一致或更好（本卡不改夹具，预期仍 12/21，待 `MAC-11` 转绿 21/21）；全量 C11 套件无回归（对照 746/11）；
     - `python3 tools/build.py`、`python3 tools/build.py -c release` 通过；五项文档门禁全绿。
   - 期望值来源：`compiler_pkg/test.py` 的 `expect_out` 字面；C11 `backend_darwin` 的 shim 语义；本机 Tatum 语法探针；`compiler_pkg` 红计数来自 `status.md` §2.1。

## 测试计划（先于实现填写）

- 修改的用例：本卡不改 `tests/**`；用探针命令与 `tools/test.py -c compiler_pkg`（及全量回归）作为验证；`compiler_pkg` 9 条转绿属 `MAC-11`。
- 红命令：`PATH=/Users/funnyddq/src/hexminds/tatum/build/release/bin:$PATH MATUM_LIB_PATH=$PWD/src/lib python3 tools/test.py --compiler build/debug/matumc -c compiler_pkg`（预期 `12/21`，9 条 FAIL 清单见 `status.md` §2.1）。
- 绿命令：同红命令（`build_pkg`/`build_pkg_tatum` 重编 L2）；`build/debug/matumc --manifest compiler/matum.toml -o build/l2_stage1` 后按「验证方式」跑 HelloWorld/fib/sys/abi/modern/multifile + Stage1→2→3 sha256 + `--target=linux-x64` ELF 魔数探针；另跑全量 `tools/test.py --compiler build/debug/matumc`。
- 不可本机验证：Windows/Linux 宿主默认目标与分支（代码审查 + 登记 `status.md` §2）；`tools/bootstrap.py --mode l2` 的 Darwin 分支（属 `MAC-11`）；`x64-freestanding` 在 macOS 上的 `assemble_freestanding_one`（仍 `cmd /c`，不在本卡验收，登记范围外）。

## 验收

- [x] 红阶段证据记录（改前 `compiler_pkg` 12/21 与失败清单、L2 `-o` 失败首行）
- [x] L2 编译器在 macOS 默认产出 Mach-O：HelloWorld 运行 `Hello, World!`；fib/sys/abi/modern/multifile 期望逐值一致
- [x] Stage1→Stage2→Stage3 固定点：`sha256(l2_stage2)==sha256(l2_stage3)`
- [x] `--target=linux-x64` 行为不变（仍 ELF64）；非 Darwin 默认目标与命令字面未改（diff 核对）
- [x] 全量回归无新增失败（对照 746/11）；`tools/build.py` 与 `tools/build.py -c release` 通过
- [x] 文档同步（`09-operations.md` 升版、`status.md`、`macos-hosted-target-plan.md`、`handoff-practices.md`、`bug-log.md` 如适用、本卡、会话、索引、站点）
- [x] 五项文档门禁全绿

## 需要同步的文档

- [x] `docs/09-operations.md`
- [x] `docs/plan/status.md`
- [x] `docs/plan/macos-hosted-target-plan.md`（如需）
- [x] `.ai/handoff-practices.md`
- [x] `.ai/bug-log.md`（如新结项）
- [x] `.ai/task-cards/TC-0194-mac10-l2-darwin-host-target.md`、`.ai/task-cards/INDEX.md`
- [x] `.ai/sessions/SESSION-20261228-06.md`、`.ai/sessions/INDEX.md`
- [x] `docs/site/`

## 实际改动 / 偏离项（完成后填写）

**2026-12-28 完成填写**（实现后如实补记，方案主体未变）：

- **改动量**：`compiler/src/codegen_x64.mtm`（+1048/-181）、`compiler/src/main.mtm`（+145）；未改 `src/**`、`tests/**`、`tools/**`、`compiler/matum.toml`；未新增任何 skip。
- **实现要点**（详见 `SESSION-20261228-06.md`）：`codegen_x64.mtm` 新增 `g_darwin_x64`/`set_darwin_x64()`、`is_darwin_shim_sym()`（复用 Linux 30 个并补 2 个）、`emit_darwin_win64_shims()`（LC_MAIN `_start` 取参、`rax=0x2000000+号` syscall、`mmap(197)` bump 堆、`_posix_spawn`/`wait4(7)`）、`convert_masm_to_darwin()`；`main.mtm` 新增 `--target=darwin-x64`、宿主探测默认目标、`path_sep_byte()`、Darwin 工具链分支与按名清理临时文件。
- **偏离项（1 处）**：方案写 `GetFileAttributesA → stat(188)`；本机 macOS `stat(188)` 栈布局 `st_mode` 偏移不对，改用 **`stat64(338)`**（`eax=0x2000152`），同语义修正，不影响调用方契约。
- **验证证据（macOS 2026-12-28 重核）**：Mach-O 64 x86_64（魔数 `cf fa ed fe`）HelloWorld 输出 `Hello, World!` exit 0；fib/sys/abi/modern/multifile 逐值一致；stage2==stage3 `sha256=180c905b08800332b7898101942a69932793247b4bbf84d00a201cd8f27adcf8`；`--target=linux-x64` 仍 ELF64（`\177ELF\002`）；全量 46 套件 757 例 **746 PASS / 11 FAIL**，与 MAC-04b 基线逐项一致。
- **未结项 BUG**：无新台账项（`stat(188)` 布局问题实现内修正；`SetEnvironmentVariableA` 桩为登记未验证面而非缺陷）。

## 范围外

- `tools/bootstrap.py` 的 Darwin 分支（`--target=darwin-x64` 代替 `--target=linux-x64`、产物名 `l2_stage2`/`l2_stage3` 无 `.exe`）与 `tests/compiler_pkg/test.py` 9 条夹具平台化、`tests/l2_tmp_isolation/test.py` 2 条（`asm_ext` 后缀）→ `MAC-11`（新开卡）。
- `tests/x64_os_l2` 因 `bootstrap/l2_stage3.exe` 缺失的跳过 → `MAC-11`。
- `x64-freestanding` 目标下 `assemble_freestanding_one` 的 `cmd /c` 在 macOS 的适配 → 范围外，登记。
- Linux 宿主默认目标改按宿主（若需要）→ 另开卡评估。