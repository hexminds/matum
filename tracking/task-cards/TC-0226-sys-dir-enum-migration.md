---
card_id: TC-0226
title: 新增 std.sys 目录枚举原语并清空 main/pkg_verify/pkg_fetch 全部 Find* extern
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

继续推进 `ADR-0055` S2 编译器源码迁移，在 `std.sys` 新增平台无关目录枚举原语（`dir_open_cstr` / `dir_next_cstr` / `dir_close`），并一次性移除全部 3 个编译器模块中的 9 个 `FindFirstFileA` / `FindNextFileA` / `FindClose` extern：

- `compiler/src/main.mtm`：3 → **0** 个 Win32 `extern`
- `compiler/src/pkg_verify.mtm`：3 → **0** 个 Win32 `extern`
- `compiler/src/pkg_fetch.mtm`：12 → **9** 个 Win32 `extern`

## 依据（原文引用）

- `docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` 决策 1/6：`compiler/src/` 只通过 `std.sys` 访问 OS；Windows 边界统一走 UTF-16LE（`*W`）。
- `src/lib/sys.mtm` 既有 `*_cstr` 与错误码约定：`raw >= 0` 成功，`raw < 0` 为 `-(1 + SysError)`。

## 变更级别与理由

L2：新增 `std.sys` 跨平台原语（修改 `sys.mtm` 与 3 个平台后端）并修改 3 个自举编译器模块及新增双端测试夹具。

## 允许改动的文件（白名单）

- `src/lib/sys.mtm`
- `src/lib/sys_win.mtm`
- `src/lib/sys_linux.mtm`
- `src/lib/sys_darwin.mtm`
- `compiler/src/main.mtm`
- `compiler/src/pkg_verify.mtm`
- `compiler/src/pkg_fetch.mtm`
- `tests/std_sys/sys_dir_enum.mtm`
- `tests/std_sys/test.py`
- `tests/cfg/test.py`（经用户批准选项 A，仅同步 `BUG-113` 触发的 2 个 C11 基线 SHA-256）
- `.ai/task-cards/TC-0226-sys-dir-enum-migration.md`
- `.ai/sessions/SESSION-20261229-15.md`

## 明确禁止

- 经用户 2026-12-29 明确批准选项 A，仅更新 `tests/cfg/test.py` 中因 `sys_win.mtm` 变动触发的 2 个 C11 `noncfg_baseline_*` SHA-256（L2 哈希不动）。
- 不在本卡迁移 `pkg_fetch.mtm` 的 `CopyFileA` 或管道/子进程原语。

## 设计方案（五要素）

1. **改动点与文件**：
   - `src/lib/sys.mtm`：声明 `__sys_dir_open` / `__sys_dir_next` / `__sys_dir_close` 并导出 `dir_open_cstr(path)`、`dir_next_cstr(handle, name_buf, name_cap, out_kind)`、`dir_close(handle)`。语义：自动跳过 `.` 与 `..`；`dir_next_cstr` 返回 `1`=条目、`0`=EOF、`<0`=错误；`out_kind` 为 `0`=UNKNOWN、`1`=FILE、`2`=DIR、`3`=SYMLINK。
   - `src/lib/sys_win.mtm`：`FindFirstFileW`/`FindNextFileW`/`FindClose` + 64 槽静态句柄池（每槽 `WIN32_FIND_DATAW` 592 字节，句柄返回值 `slot + 1`），`cFileName` UTF-16LE → UTF-8。
   - `src/lib/sys_linux.mtm`：`SYS_OPEN(O_RDONLY|O_DIRECTORY)` + `SYS_GETDENTS64(217)` + 32 槽缓冲池（每槽 1024 字节）。
   - `src/lib/sys_darwin.mtm`：`extern "sysv64"` `_opendir` / `_readdir` / `_closedir`（64-bit inode `struct dirent`：`d_reclen@16`、`d_type@20`、`d_name@21`）。
   - `compiler/src/{main,pkg_verify,pkg_fetch}.mtm`：删除全部 `FindFirstFileA`/`FindNextFileA`/`FindClose` extern 并改用 `sys::dir_open_cstr` / `sys::dir_next_cstr` / `sys::dir_close`；保留 `ck_walk_dir` 与 `pf_copy_tree` 原本跳过以 `.` 开头文件的行为，保留 `main.mtm` 的 `g_host_darwin != 0` 分支。
   - `tests/std_sys/sys_dir_enum.mtm` + `tests/std_sys/test.py`：覆盖目录枚举（含 UTF-8 文件名与子目录）、类型判定、不存在路径与 `null`/非法句柄边界。
2. **技术取向**：不依赖堆分配器（`std.sys` 保持零堆依赖），Windows 与 Linux 用固定槽位池支撑递归树遍历。
3. **兼容性与影响面**：`main.mtm` 与 `pkg_verify.mtm` Win32 `extern` 清零；修改 `sys_win.mtm` 预期触发 `BUG-113`（C11 `cfg/noncfg_baseline_*` SHA-256 变化），届时停手请用户决策。
4. **被否决方案及理由**：否决在 `std.sys` 中暴露通配符模式参数（如 `dir\*`），因为 POSIX 目录流无通配符语义，由平台层内部拼接 `/*` 才真正平台无关。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap`（含新增 `std_sys/sys_dir_enum` 双端回归、C11 全量、L2 12 模块固定点与 L2 全量）。

## 验收

- [x] `compiler/src/main.mtm` 与 `compiler/src/pkg_verify.mtm` 非 libc Win32 `extern` 为 0。
- [x] `compiler/src/pkg_fetch.mtm` 中 `FindFirstFileA`/`FindNextFileA`/`FindClose` 零命中。
- [x] `tests/std_sys/sys_dir_enum.mtm` 在 C11 与 L2 双端通过。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 889/889，L2 固定点 `5D324CFFEB9ECEB1361B99B75FC727AADD4D36AE6C149B891BEA312AB2A2A475`，L2 695/695）。
- [x] `.ai/sessions/SESSION-20261229-15.md` 记录完成情况与验证结果。
