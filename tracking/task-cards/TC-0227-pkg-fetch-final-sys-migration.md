---
card_id: TC-0227
title: 清空 pkg_fetch.mtm 最后 9 个 Win32 extern（ADR-0055 S2 收官）
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

完成 `ADR-0055` S2 编译器源码迁移的最后一刀：在 `src/lib/sys.mtm` 补充两个零平台后端改动的组合辅助函数（`file_copy_cstr`、`spawn_cmdline_cstr`），并移除 `compiler/src/pkg_fetch.mtm` 剩余的全部 9 个非 libc Win32 `extern`（`CopyFileA`、`CreatePipe`、`SetHandleInformation`、`CreateProcessA`、`WaitForSingleObject`、`GetExitCodeProcess`、`TerminateProcess`、`ReadFile`、`CloseHandle`）。完成后 `compiler/src/*.mtm` 全部 8 个模块非 libc Win32 `extern` **清零**。

## 依据（原文引用）

- `docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` 决策 1：`compiler/src/` 只通过 `std.sys` 访问 OS，不再直接声明 Win32 `extern`。
- `src/lib/sys.mtm` 已提供 `__sys_file_*`、`pipe_create`、`__cmdline_split`、`spawn_argv`、`wait_process`、`close_process`、`sys_file_read`、`sys_file_close`。

## 变更级别与理由

L2：在 `src/lib/sys.mtm` 新增两个导出原语，修改自举编译器核心模块 `compiler/src/pkg_fetch.mtm`，并新增双端测试夹具。

## 允许改动的文件（白名单）

- `src/lib/sys.mtm`
- `compiler/src/pkg_fetch.mtm`
- `tests/std_sys/sys_copy_spawn.mtm`
- `tests/std_sys/test.py`
- `.ai/task-cards/TC-0227-pkg-fetch-final-sys-migration.md`
- `.ai/sessions/SESSION-20261229-16.md`

## 明确禁止

- 不修改 `src/lib/sys_win.mtm` / `src/lib/sys_linux.mtm` / `src/lib/sys_darwin.mtm`（避免触发 `BUG-113`）。
- 不修改 `tests/cfg/test.py`。

## 设计方案（五要素）

1. **改动点与文件**：
   - `src/lib/sys.mtm`：
     - 新增 `export unsafe function file_copy_cstr(src: pointer(byte), dst: pointer(byte)): i64`：基于 `__sys_file_open` / `__sys_file_read` / `__sys_file_write` / `__sys_file_close` 与 4096 字节栈缓冲循环拷贝；失败返回 `-(1 + SysError)`，成功返回拷贝字节数（`>= 0`）。
     - 新增 `export unsafe function spawn_cmdline_cstr(cmd: pointer(byte), cwd: pointer(byte), std_in: i64, std_out: i64, std_err: i64, out_proc: pointer(i64)): SysError`：复用模块内既有 `__cmdline_split` + `spawn_argv`。
   - `compiler/src/pkg_fetch.mtm`：
     - 删除全部 9 个非 libc Win32 `extern` 声明（仅保留 `malloc` / `free`）。
     - `pf_copy_tree`：`CopyFileA(...)` → `sys::file_copy_cstr(...) >= 0`。
     - `pf_run_capture`：改用 `sys::pipe_create` + `sys::spawn_cmdline_cstr` + `sys::sys_file_read` + `sys::sys_file_close` + `sys::wait_process` + `sys::close_process`。
   - `tests/std_sys/sys_copy_spawn.mtm` + `tests/std_sys/test.py`：覆盖 `file_copy_cstr`（正常拷贝、内容逐字节一致、源文件不存在错误码）与 `spawn_cmdline_cstr` + `pipe_create`（无效/空参数边界）。
2. **技术取向**：纯组合复用 `std.sys` 既有平台原语，零平台后端改动、零堆分配、不触动 `BUG-113` 基线。
3. **兼容性与影响面**：
   - 原 `pf_run_capture` 在 `ReadFile` EOF 之后才调用 `WaitForSingleObject(hProc, timeout_ms)`；Windows 管道 EOF 通常已在写端关闭后触发，改用 `sys::wait_process` 与现有行为基本等效，但不再对退出等待施加 `timeout_ms` 上限（后续若有真实超时需求再单卡设计 `wait_process_timeout`）。
   - `compiler/src/*.mtm` 全部 8 个模块非 libc Win32 `extern` 归零。
4. **被否决方案及理由**：否决在 `sys_win.mtm` / `sys_linux.mtm` / `sys_darwin.mtm` 新增 `__sys_file_copy` 与 `__sys_wait_timeout`，因为会无谓扩大平台层变更面并再次触发 `BUG-113`（C11 基线哈希漂移）。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap`（含 `std_sys`、`git`、`fetch`、`cfg 45/45`、C11 全量、L2 12 模块固定点与 L2 全量）。

## 验收

- [x] `compiler/src/*.mtm` 全部 8 个模块非 libc Win32 `extern` 为 0。
- [x] `tests/std_sys/sys_copy_spawn.mtm` 在 C11 与 L2 双端通过。
- [x] `tests/cfg/test.py` 未改动且 C11/L2 `cfg` 均为 `45/45`。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 890/890，L2 固定点 `C25DD2ED7C4B4D38091D74F1EFE3DB7E23DCCA8472AD9AFB238E09B890559801`，L2 696/696）。
- [x] `.ai/sessions/SESSION-20261229-16.md` 记录完成情况与验证结果。
