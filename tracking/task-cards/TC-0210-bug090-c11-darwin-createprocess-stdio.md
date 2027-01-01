---
card_id: TC-0210
title: BUG-090 C11 Darwin CreateProcessA 对接 STARTF_USESTDHANDLES 管道重定向
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-20, FR-21, NFR-03]
related_adr: [ADR-0054]
related_task: [TC-0208, TC-0200]
---

# TC-0210 BUG-090 C11 Darwin CreateProcessA 对接 STARTF_USESTDHANDLES

## 目标

把 C11 前端 `src/backend/backend_gas.c` 的 Darwin `CreateProcessA` 从「忽略 `STARTUPINFOA`」补齐为与 L2 Darwin `emit_darwin_win64_shims` 对齐的语义：当 `lpStartupInfo` 非空且 `dwFlags & STARTF_USESTDHANDLES(0x100)` 时，用 libSystem `_posix_spawn_file_actions_*` 把 `hStdInput/hStdOutput/hStdError`（`si+80/88/96`）`dup2` 到子进程 `0/1/2`，使 `CreatePipe` + `SetHandleInformation` + `CreateProcessA` 管道捕获（`rf_run_capture` 模式）在 C11 macOS 产物上可用。

同时逐路径补 1 条 `tests/compiler_pkg` 探针（stdout 捕获 + stderr 捕获），`BUG-090` 置 `Fixed`；不新增 `skip`、不删除/放宽既有用例。

## 依据（原文引用）

- `.ai/bug-log.md` `BUG-090`：
  - 位置：「`src/backend/backend_gas.c` 的 Linux `gas_translate_child`（约 877 行起 `fork+execve /bin/sh -c`）与 Darwin `_posix_spawn` 实现（约 2057 行起）」；
  - 现象：「C11 两端 `CreateProcessA` 只取 `cmdline` 与 `PROCESS_INFORMATION*`，不解析 `STARTUPINFOA` 的 `dwFlags & STARTF_USESTDHANDLES`（`hStdInput/hStdOutput/hStdError`），`_posix_spawn` 也传 `file_actions=NULL`；`rf_run_capture` 一类『`CreatePipe` + `SetHandleInformation` + 重定向子进程输出』调用方在 C11 产物上读不到子进程输出（L2 Darwin 实现已对接）」；
  - 建议修法：「Linux 子进程 `fork` 后 `dup2` 三路句柄再 `execve`；Darwin 在 `_posix_spawn` 前后用 `_posix_spawn_file_actions_init/adddup2`（已有 libSystem 动态导入路径）接线；补一条 `rf_run_capture` 风格的管道捕获探针」。
- 同宿主义语义参照：`compiler/src/codegen_x64.mtm` `CreateProcessA`（约 13762-13872 行，TC-0200 / BUG-083 已实测）：`si+60 & 0x100` → `_posix_spawn_file_actions_init` + `_posix_spawn_file_actions_adddup2(si+80,0)/(si+88,1)/(si+96,2)` → `_posix_spawn` → `_posix_spawn_file_actions_destroy`。
- 调用方：`compiler/src/pkg_fetch.mtm:369-396`（`CreatePipe` → `SetHandleInformation(out_read,1,0)` → `STARTUPINFOA cb=104,dwFlags=0x100,hStdInput=in_read,hStdOutput/hStdError=out_write` → `CreateProcessA(..., bInheritHandles=1, ..., &si, &pi)`）。
- `src/platform/macos/macos_asm.c:125-128`：macOS 链接固定带 `-l system`，新增 `_posix_spawn_file_actions_*` 动态符号无需改平台层。
- `ADR-0054`（Accepted）：授权 Darwin 运行时/Win32 垫片在 macOS 宿主补齐。
- `AGENTS.md` §4（确定性、内存、错误处理）、§5（先红后绿、断言校验具体值）。

## 变更级别与理由

**L2（不需要新 ADR）**：改 `src/backend/backend_gas.c` Darwin `CreateProcessA` 垫片并跨 `tests/compiler_pkg/test.py` 新增检查；属「补齐既有 Win32 surface 在 Darwin 下的既定语义」（`BUG-090` 缺陷修复），不改语言语义、IR 契约（`src/ir/**` 零改动）、CLI、公开接口、门禁判定；`ADR-0054` 已授权。Linux 侧 `gas_translate_child` 本轮按用户指示不实跑、不改。

## 加载的上下文

- [x] `AGENTS.md`、`docs/process/task-card.md`、`docs/process/tdd-policy.md`
- [x] `docs/03-requirements.md` FR-20/FR-21/NFR-03、`docs/plan/macos-hosted-target-plan.md`、`docs/adr/0054-macos-x86-64-hosted-target.md`
- [x] `.ai/bug-log.md` `BUG-090`、`BUG-077`、`TC-0208` 卡与会话 `SESSION-20261228-18`
- [x] `src/backend/backend_gas.c`：Darwin `CreateProcessA`（2057-2109）、`darwin_code_header`（1754-1760）、`CreatePipe`/`SetHandleInformation`（2462-2536）、`gas_translate_child`（877 起，仅对照）
- [x] `compiler/src/codegen_x64.mtm` 13762-13872（L2 Darwin `CreateProcessA` 参照）
- [x] `compiler/src/pkg_fetch.mtm` 360-400（`rf_run_capture` 调用形态）、`tests/compiler_pkg/test.py` 1d 段垫片探针模式（`run_shim_probe`/`_matum_cbytes`）

## 允许改动的文件（白名单）

- `src/backend/backend_gas.c`（仅 `darwin_code_header` 的 extern 声明、`darwin_file_trailer` 的 Darwin `CreateProcessA` 实现；**范围补充一**：Linux `gas_file_trailer` 的 `CreateProcessA` 同步以 raw `dup2(33)` 对接 `STARTF_USESTDHANDLES`，保持新探针在 Linux 宿主不回归——按系统调用表代码审查、本机未实跑；Linux 其它垫片不动）
- `tests/compiler_pkg/test.py`（新增 1 条垫片探针 `shim_create_process_stdio`）
- `.ai/bug-log.md`（`BUG-090` 置 `Fixed` 并补验证记录；汇总表更新）
- `.ai/task-cards/TC-0210-bug090-c11-darwin-createprocess-stdio.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261229-01.md`、`.ai/sessions/INDEX.md`
- `.ai/STATUS.md`、`docs/site/`（生成物）
- `docs/07-traceability.md`（FR-20 引用补 TC-0210，+0.1）

## 明确禁止

- 不改 `src/ir/**`、`src/main.c`、`src/platform/**`、`tools/**`、`compiler/**`、`src/backend/backend_masm.c`、`backend_gas.c` 的 Linux trailer 与 `gas_translate_child`。
- 不实现 `lpCurrentDirectory`（cwd）重定向、`bInheritHandles` 校验、`STARTF_USESHOWWINDOW` 等 `BUG-090` 之外的 Win32 语义；发现缺口只记账。
- 不新增 `skip`、不删用例、不放宽断言、不改 `verify.py` 门禁、不按进程名杀进程、不碰兄弟仓 `tatum`。
- 未获用户明确授权不执行 `git add`/`git commit`/`git push`。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**
   - `src/backend/backend_gas.c` `darwin_code_header`：在既有 `extern _posix_spawn` 旁补 `extern _posix_spawn_file_actions_init` / `_posix_spawn_file_actions_adddup2` / `_posix_spawn_file_actions_destroy`（链接已固定 `-l system`）。
   - `src/backend/backend_gas.c` Darwin `CreateProcessA`：入口按 SysV 取 `rsi=cmdline`、`[rsp+144]=lpStartupInfo`（第 9 参）、`[rsp+152]=lpProcessInformation`（第 10 参）；保留 `__matum_child_envp` envp 逻辑；栈帧 80 字节：`[rsp]=file_actions`（8 字节，先清零）、`[rsp+8]=pid`、`[rsp+16..47]=argv{/bin/sh,-c,cmdline,NULL}`。`r14=si` 非空且 `dword [r14+60] & 0x100` 时：`init(&fa)` → `adddup2(si+80→0)`、`adddup2(si+88→1)`、`adddup2(si+96→2)`（任一步非 0 走失败并 destroy）；随后 `lea rdx,[rsp]` 传 file_actions（未初始化时 `[rsp]=0`，与 L2 同形）、`_posix_spawn(pid, /bin/sh, fa, NULL, argv, envp)`；保存返回值后若已 init 则 `destroy`；成功写 `pi[0]=pid`、`pi[8]=0` 返回 1，失败返回 0。
   - `tests/compiler_pkg/test.py` 1d-5：新增探针 `shim_create_process_stdio`（沿用 `run_shim_probe`）：两次 `CreatePipe` 捕获运行（① `printf out-ok` 只重定向 stdout 到管道、`hStdError=GetStdHandle(-12)`；② `printf err-ok >&2` 只重定向 stderr 到管道、`hStdOutput=GetStdHandle(-11)`），`STARTUPINFOA` 以 `byte[104]` 清零后 `dereference(cast(pointer(u32), addr+60))=0x100`、`dereference(cast(pointer(usize), addr+80/88/96))` 填句柄，`SetHandleInformation(hw,1,1)` 置可继承（Windows 需要，POSIX 映射为清 CLOEXEC），`CreateProcessA(..., bInheritHandles=1, ...)` → 父进程 `CloseHandle(hw)` → `WaitForSingleObject(pi[0],5000)` → `ReadFile` 读管道 → 逐字节比对 `out-ok\n`/`err-ok\n` 并校验 `got==7`；末尾 `println("shim-stdio-ok")` 返回 0。Windows 走真实 Win32 API 同断言。
   - 文档/台账：`.ai/bug-log.md`、`docs/07-traceability.md`（+0.1）、本卡、会话、索引、站点。
2. **技术取向**：沿用 Darwin 已有 raw syscall + 按需 libSystem 动态符号口径（不新增动态库）；`_posix_spawn_file_actions_*` 与 L2 `emit_darwin_win64_shims` 同 API、同 `STARTUPINFOA` 偏移（flags@60、handles@80/88/96）；句柄即 fd；未使用 `CreateProcessA` 的产物不受影响（该函数仅由 `darwin_file_trailer` 发射，链接参数已带 `-l system`）。
3. **兼容性与影响面**：Windows `backend_masm.c` 零改动；Linux 路径零改动；L2 Darwin `CreateProcessA` 零改动（已对接，探针应同时通过）；C11 Darwin 仅在 `STARTUPINFOA` 显式置 `STARTF_USESTDHANDLES` 时改变子进程 stdio 行为，未置位时行为与现状逐字节路径一致（`file_actions` 传零指针）；产物仍为 Mach-O（`-l system` 既有行为，无新增导入库）。
4. **被否决方案及理由**
   - **否决 A：在 `rf_run_capture`/调用方加 POSIX 分支绕开 CreateProcessA。** 破坏 Win32 surface 双平台一致，且探针无法验证垫片自身语义；`compiler/` 包在 C11 产物上仍不可用。
   - **否决 B：用 fork/execve 手写重定向替代 `_posix_spawn_file_actions`。** Darwin 上 raw `fork` 已实测 ENOSYS（TC-0188 记录），libSystem `_posix_spawn` 是既有唯一可用路径。
   - **否决 C：同时补 `lpCurrentDirectory`（cwd）重定向与 `bInheritHandles` 校验。** 超出 `BUG-090` 范围，且 C11 Darwin `CreateProcessA` 现有调用方未依赖 cwd（`sys_exec` 走 `cmd /c` 形态差异另账）；按红线 4 不扩大。
5. **验证方式与期望值来源**
   - 红阶段：`python3 tools/test.py --compiler build/debug/matumc -c compiler_pkg` → **26 PASS / 1 FAIL**（新增 `shim_create_process_stdio` FAIL；其中探针初稿变量名 `match` 为语言保留字，编译失败——已改名 `same`，属探针自身修正）
   - 绿阶段：实现后同命令 `compiler_pkg` 27/27；L2 编译器 `python3 tools/test.py --compiler bootstrap/l2_s3/l2_stage3 -c compiler_pkg` 同绿；`python3 tools/verify.py --bootstrap` → `VERIFY OK`（C11 全量 + L2 12 模块固定点 + L2 全量 0 FAIL）。
   - 期望值来源：Win32 `STARTUPINFOA`/`STARTF_USESTDHANDLES` 文档语义；L2 Darwin `CreateProcessA` 已实测行为（TC-0200）；`pkg_fetch.mtm` 的 `rf_run_capture` 调用形态；`out-ok\n` 与 `err-ok\n` 为 `/bin/sh -c "printf ..."` 的确定输出。

## 测试计划（先于实现填写）

- 新增：`compiler_pkg/shim_create_process_stdio`（stdout 捕获 + stderr 捕获，Windows/POSIX 同断言）。
- 红阶段命令与预期失败：`python3 tools/build.py && python3 tools/test.py --compiler build/debug/matumc -c compiler_pkg` → 新增 1 条 FAIL、既有 26 条 PASS。

## 验收

- [x] 红阶段：`shim_create_process_stdio` FAIL（26/27，记录命令与失败数）
- [x] 绿阶段：实现后 `compiler_pkg` 27/27（C11 debug 与 L2 编译器）
- [x] `python3 tools/verify.py --bootstrap` 输出 `VERIFY OK`（L2 全量 616 PASS / 0 FAIL）
- [x] `BUG-090` 置 `Fixed`，`docs/07-traceability.md` 已 `--bump`（一次 +0.1）
- [x] `gen_ai_index.py` / `gen_docs_site.py` 已更新
- [ ] 提示音：done

## 实际改动 / 偏离项（完成后填写）

- `src/backend/backend_gas.c`：
  - `darwin_code_header` 增加 `extern _posix_spawn_file_actions_init/_adddup2/_destroy`；
  - Darwin `CreateProcessA` 重写：核对 SysV 参数偏移（第 9 参 `lpStartupInfo` `[rsp+144]`、第 10 参 `lpProcessInformation` `[rsp+152]`，5 推 + 80 字节栈帧保持 16 字节对齐）；`si+60 & 0x100` 时 `init` + 三路 `adddup2(si+80/88/96 → 0/1/2)`，`_posix_spawn` 后 `destroy`，失败保留返回 0 语义；
  - 范围补充一（Linux）：`CreateProcessA` 增 `push r14` 保存 `lpStartupInfo`（`[rsp+56]`）并同步 `lpProcessInformation` 偏移到 `[rsp+64]`，子进程 `fork` 后按 `STARTF_USESTDHANDLES` 做三路 `dup2(33)`；Linux 侧未在宿主实跑。
- `tests/compiler_pkg/test.py`：新增 1d-5 `shim_create_process_stdio`（stdout 捕获 `printf out-ok` / stderr 捕获 `printf err-ok >&2` 各一轮，`GetStdHandle` 取标准句柄，Windows/POSIX 同断言）。
- 验证：`compiler_pkg` 27/27（C11 debug，100.7s；L2 `bootstrap/l2_s3/l2_stage3`，55.9s）。`verify.py --bootstrap` 结果见会话交接与 `.ai/STATUS.md`。
