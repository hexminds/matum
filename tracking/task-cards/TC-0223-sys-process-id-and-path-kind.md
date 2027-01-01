---
card_id: TC-0223
title: 为 std.sys 新增 process_id / path_kind 原语并清空 backend_8086.mtm Win32 extern
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

推进 `ADR-0055` S2 扩展原语切片 1（最小、零结构体变更）：

- 在 `src/lib/sys.mtm` 新增平台无关原语：
  - `process_id(): i64`
  - `path_kind(path: String): Result(i64, SysError)`（`0`=MISSING、`1`=FILE、`2`=DIR、`3`=SYMLINK、`4`=OTHER）
  - 字节路径薄辅助 `path_kind_cstr(path: pointer(byte)): i64` 与 `path_remove_cstr(path: pointer(byte)): i64`（供 `compiler/src/` 直接传 NUL 结尾字节路径）；
- 在 `sys_win.mtm` / `sys_linux.mtm` / `sys_darwin.mtm` 实现 `__sys_process_id` 与 `__sys_path_kind`；
- 迁移 `compiler/src/backend_8086.mtm` 剩余最后 2 个 Win32 extern（`GetFileAttributesA`、`DeleteFileA`），使其达成**零 Win32 extern**；
- 迁移 `compiler/src/main.mtm` 与 `compiler/src/pkg_fetch.mtm` 的 `GetCurrentProcessId` → `sys::process_id()`；
- 在 `tests/std_sys/` 新增 `sys_meta.mtm` 覆盖正/负/边界用例（双端运行）。

## 依据（原文引用）

- `docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` 决策 1/2/4/6：`compiler/src/` 只通过 `std.sys` 访问 OS；Windows 文本边界严格走 `*W` UTF-16LE；按切片逐步迁移保绿。
- 实测扫描：完成 `TC-0222` 后，`backend_8086.mtm` 仅余 `GetFileAttributesA` 与 `DeleteFileA`；`main.mtm` 与 `pkg_fetch.mtm` 各含 1 处 `GetCurrentProcessId` extern。

## 变更级别与理由

L2：扩展 `std.sys` 公共原语面与三平台实现，修改自举编译器模块（影响 L2 固定点产物），无既有契约破坏性变更。

## 允许改动的文件（白名单）

- `src/lib/sys.mtm`
- `src/lib/sys_win.mtm`
- `src/lib/sys_linux.mtm`
- `src/lib/sys_darwin.mtm`
- `compiler/src/backend_8086.mtm`
- `compiler/src/main.mtm`
- `compiler/src/pkg_fetch.mtm`
- `tests/std_sys/sys_meta.mtm`
- `tests/std_sys/test.py`
- `tests/cfg/test.py`（用户 2026-12-29 批准选项 A：更新 C11 2 个 `noncfg_baseline_*` 静态 SHA-256，L2 不变）
- `.ai/bug-log.md`（登记 `BUG-113`）
- `.ai/task-cards/TC-0223-sys-process-id-and-path-kind.md`
- `.ai/sessions/SESSION-20261229-12.md`

## 明确禁止

- 不修改 `compiler/src/codegen_x64.mtm` 或移除 POSIX trailer 垫片（属 S3）。
- 不在本卡引入目录枚举、`CopyFile` 或进程管道迁移（留给后续 S2 卡）。

## 设计方案（五要素）

1. **改动点与文件**：
   - `sys.mtm`：声明 `__sys_process_id` / `__sys_path_kind`，导出 `process_id`、`path_kind`、`path_kind_cstr`、`path_remove_cstr`；
   - `sys_win.mtm`：新增 `GetCurrentProcessId`，`__sys_path_kind` 走 `GetFileAttributesW`（`0x400`→3、`0x10`→2、否则 1；`0xFFFFFFFF` 时 `FILE_NOT_FOUND`/`PATH_NOT_FOUND`→0，其余走 `__w_err`）；
   - `sys_linux.mtm`：`SYS_GETPID=39`、`SYS_LSTAT=6`（`st_mode` 偏移 24）；
   - `sys_darwin.mtm`：`SYS_GETPID=0x2000014`、`extern "sysv64" _lstat`（`st_mode` 偏移 4）；
   - `backend_8086.mtm`：移除最后 2 个 Win32 extern；`main.mtm` / `pkg_fetch.mtm`：移除 `GetCurrentProcessId`；
   - `tests/std_sys/sys_meta.mtm` + `test.py`：双端断言。
2. **技术取向**：`path_kind` 与 `path_exists` 一致返回 `Result(i64, SysError)`，避免跨模块 enum 在 L2 下的不必要复杂度；`*_cstr` 为编译器内部字节缓冲提供零拷贝入口。
3. **兼容性与影响面**：完全向后兼容。`sys_linux.mtm` / `sys_darwin.mtm` 在本机 Windows 无法实跑，须在交接中如实登记未验证平台风险。
4. **被否决方案及理由**：否决一次性塞入目录枚举、`CopyFile`、管道与 `CreateProcess`——拆分为小切片能保证每次修改可定位、快速全量验证。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 全绿（含新增 `std_sys/sys_meta` 双端用例、`rom8086`、`compiler_pkg` 及 L2 12 模块固定点）。

## 验收

- [x] `compiler/src/backend_8086.mtm` 达成零 Win32 `extern`。
- [x] `compiler/src/main.mtm` 与 `compiler/src/pkg_fetch.mtm` 无 `GetCurrentProcessId` extern。
- [x] `tests/std_sys/sys_meta.mtm` 在 C11 与 L2 双端通过（`std_sys` 14/14）。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **888/888**、Wall 108.0s；L2 12 模块固定点 `09618008828AD79565318AD19F1FC5053452386E9AA418EE579367A00103287D`；L2 **694/694**、Wall 137.4s → `VERIFY OK`）。
- [x] `.ai/sessions/SESSION-20261229-12.md` 记录完成情况与未验证平台风险。
