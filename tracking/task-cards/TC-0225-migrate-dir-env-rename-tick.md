---
card_id: TC-0225
title: 迁移 main 与 pkg_fetch 的目录/环境变量/重命名/时钟原语至 std.sys
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

继续推进 `ADR-0055` S2 编译器源码迁移，在 `src/lib/sys.mtm` 补齐 4 个 NUL 结尾字节缓冲转发函数（复用既有 `__sys_*` 平台原语，不改 `sys_win/sys_linux/sys_darwin`），清空 `compiler/src/main.mtm`（5 个）与 `compiler/src/pkg_fetch.mtm`（4 个）共 9 个 Win32 `extern`：

- `compiler/src/main.mtm`：移除 `SetEnvironmentVariableA`、`GetTickCount`、`GetLastError`、`CreateDirectoryA`、`RemoveDirectoryA`（剩余 3 个：`FindFirstFileA`/`FindNextFileA`/`FindClose`）；
- `compiler/src/pkg_fetch.mtm`：移除 `GetLastError`、`CreateDirectoryA`、`RemoveDirectoryA`、`MoveFileA`（剩余 12 个）。

## 依据（原文引用）

- `docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` 决策 1/6：`compiler/src/` 只通过 `std.sys` 访问 OS。
- `src/lib/sys.mtm` 既有平台无关原语：`__sys_env_set`、`__sys_dir_create`、`__sys_dir_remove`、`__sys_path_rename` 与 `sys::time_ms()`。
- 内部错误编码约定：`raw >= 0` 成功，`raw < 0` 为 `-(1 + SysError)`（`NOT_FOUND` = `-2`，`ALREADY_EXISTS` = `-3`）。

## 变更级别与理由

L2：修改 `src/lib/sys.mtm` 与 2 个自举编译器模块（影响 L2 固定点产物与 `std.sys` 导出面）。

## 允许改动的文件（白名单）

- `src/lib/sys.mtm`
- `compiler/src/main.mtm`
- `compiler/src/pkg_fetch.mtm`
- `.ai/task-cards/TC-0225-migrate-dir-env-rename-tick.md`
- `.ai/sessions/SESSION-20261229-14.md`

## 明确禁止

- 不修改 `src/lib/sys_win.mtm`、`src/lib/sys_linux.mtm`、`src/lib/sys_darwin.mtm`、`compiler/src/codegen_x64.mtm` 或测试断言（若触发 `BUG-113` 则先停下请用户决策）。
- 不在本卡迁移目录枚举（`FindFirstFileA`/`FindNextFileA`/`FindClose`）、`CopyFileA` 或管道/进程创建。

## 设计方案（五要素）

1. **改动点与文件**：
   - `src/lib/sys.mtm`：新增导出 `env_set_cstr`、`dir_create_cstr`、`dir_remove_cstr`、`path_rename_cstr`（与既有 `path_kind_cstr`/`path_remove_cstr` 同构，空指针返回 `-6`即 `INVALID_ARGUMENT`）。
   - `compiler/src/main.mtm`：删除 5 个 Win32 `extern`；`tmp_setenv_lit` 改用 `sys::env_set_cstr`；`GetTickCount()` 改为 `cast(u32, sys::time_ms())`（保持落局部变量规避 `BUG-078`）；`CreateDirectoryA` + `GetLastError() != 183` 改为 `dc < 0 && dc != -3`；`RemoveDirectoryA` + `GetLastError() == 2/3` 改为 `dr >= 0 || dr == -2`。
   - `compiler/src/pkg_fetch.mtm`：删除 4 个 Win32 `extern`；`pf_mkdir_p` / `pf_copy_tree` / `pf_remove_tree` 改用 `sys::dir_create_cstr` / `sys::dir_remove_cstr`；`commit_atomic_dir` 改用 `sys::path_rename_cstr`（失败时 `last_err` 记录 `SysError` 序号 `-mr - 1`）。
2. **技术取向**：直接复用 `ADR-0055` S1 已落地的 `__sys_*` 平台原语，避免在编译器内部重复构造 `String` 再拷贝。
3. **兼容性与影响面**：`main.mtm` 临时目录名 `.matum_masm_<pid>_<tick>` 保持 `u32` 十进制后缀；`commit_atomic_dir` 无测试断言具体 `errno` 数值。若 `tests/cfg/test.py` 的 C11 基线因 `sys.mtm` 新增导出函数变化（`BUG-113`），先停手汇报并请用户决策。
4. **被否决方案及理由**：否决在 `compiler/src/` 中先将 C 缓冲转成 `String` 再调 `dir_create`/`dir_remove`（Matum 无零拷贝 C 缓冲转 `String` 原语，且现有 `path_kind_cstr`/`path_remove_cstr` 已确立 `*_cstr` 惯例）。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 全绿（覆盖 C11 全量、L2 12 模块固定点、L2 全量）；若 `cfg/noncfg_baseline_*` 仅因 `sys.mtm` 新增函数而失配，按红线 2 停手汇报。

## 验收

- [x] `compiler/src/main.mtm` 仅余 3 个 Win32 `extern`（`FindFirstFileA`/`FindNextFileA`/`FindClose`）。
- [x] `compiler/src/pkg_fetch.mtm` 中 `GetLastError`/`CreateDirectoryA`/`RemoveDirectoryA`/`MoveFileA` 零命中。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **888/888**、Wall 133.3s；L2 12 模块固定点 `A7A7361B1A465990FF042A1B8964E3E193516FECB4D25AA17DFFE2921A513552`；L2 **694/694**、Wall 109.8s → `VERIFY OK`）。
- [x] `.ai/sessions/SESSION-20261229-14.md` 记录完成情况与验证结果。
