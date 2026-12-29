---
card_id: TC-0222
title: 迁移 pkg_fetch.mtm 睡眠/环境读取与 pkg_verify.mtm 文件读取至 std.sys
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

继续推进 `ADR-0055` S2 编译器源码迁移，清空 `compiler/src/` 中全部**不依赖新 `std.sys` 原语面**的剩余 Win32 `extern`：

- `compiler/src/pkg_fetch.mtm`：移除 `Sleep` 与 `GetEnvironmentVariableA`，分别迁至 `sys::sleep_ms` 与 `sys::env_get`（预留 1 字节并保证 NUL 结尾）；
- `compiler/src/pkg_verify.mtm`：移除 `CreateFileA`、`ReadFile`、`CloseHandle`，`ck_read_bytes` 改用 `sys::sys_file_open_read` / `sys::sys_file_read` / `sys::sys_file_close`。

## 依据（原文引用）

- `docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` 决策 1/6：`compiler/src/` 只通过 `std.sys` 访问 OS。
- `TC-0215` / `TC-0219` / `TC-0221`：`sys::sleep_ms`、`sys::env_get`、`sys::sys_file_open_read`/`read`/`close` 已分别在 `main.mtm` 与 `backend_8086.mtm` 验证通过。
- `TC-0216`：清单模式下已自动为每个含 `import "sys"` 的编译单元（含 `pkg_fetch.mtm`、`pkg_verify.mtm`）登记 `"sys"` import alias。

## 变更级别与理由

L2：修改自举编译器模块 `compiler/src/pkg_fetch.mtm` 与 `compiler/src/pkg_verify.mtm`（影响 L2 固定点产物），无公开 API/IR/CLI 变更。

## 允许改动的文件（白名单）

- `compiler/src/pkg_fetch.mtm`
- `compiler/src/pkg_verify.mtm`
- `.ai/task-cards/TC-0222-pkg-fetch-verify-sys-migration.md`
- `.ai/sessions/SESSION-20261229-11.md`

## 明确禁止

- 不修改 `src/lib/sys.mtm`、`compiler/src/codegen_x64.mtm`、测试断言。
- 不在本卡新增 `std.sys` 原语或迁移目录枚举/文件属性/进程管道等依赖新原语面的 extern。

## 设计方案（五要素）

1. **改动点与文件**：
   - `compiler/src/pkg_fetch.mtm`：删 `Sleep`/`GetEnvironmentVariableA` extern；`pf_getenv` 改为 `sys::env_get`（`cap - 1` + NUL）；重试退避改为 `sys::sleep_ms(10 * (attempt + 1))`。
   - `compiler/src/pkg_verify.mtm`：删 `CreateFileA`/`ReadFile`/`CloseHandle` extern；`ck_read_bytes` 改为 `sys::sys_file_open_read`/`read`/`close`。
2. **技术取向**：完全复用既有 `std.sys` 函数与前几张卡已验证的模式。
3. **兼容性与影响面**：`pf_getenv` 保持返回 `0` 表示未找到/超长且写 NUL；`ck_read_bytes` 保持动态扩容缓冲与 `null` 失败返回语义。本卡后 `compiler/src/` 所有剩余 Win32 extern 均集中于待扩展原语族（路径属性/删除/移动/复制/目录/PID/环境变量设置/管道/进程创建）。
4. **被否决方案及理由**：否决在本卡顺手修 `BUG-112`（`tests/fetch/test.py`），保持单卡职责单一。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 全绿（覆盖 `fetch`、`registry`、`checksum`、`depverify`、`git`、`compiler_pkg` 等全部双端套件及 L2 12 模块固定点）。

## 验收

- [x] `compiler/src/pkg_fetch.mtm` 无 `Sleep` / `GetEnvironmentVariableA` extern 与调用。
- [x] `compiler/src/pkg_verify.mtm` 无 `CreateFileA` / `ReadFile` / `CloseHandle` extern 与调用。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **887/887**、Wall 107.8s；L2 12 模块固定点 `3CE62DDFAFDC3975040F8886BFC4B37AC80338D18BE779E977B3F3643C240370`；L2 **693/693**、Wall 144.7s → `VERIFY OK`）。
- [x] `.ai/sessions/SESSION-20261229-11.md` 记录完成情况与验证结果。
