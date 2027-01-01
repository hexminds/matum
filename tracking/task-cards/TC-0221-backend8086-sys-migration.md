---
card_id: TC-0221
title: 迁移 backend_8086.mtm 标准流、环境变量与文件读取至 std.sys
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

继续推进 `ADR-0055` S2 编译器源码迁移，将 `compiler/src/backend_8086.mtm` 中不依赖新原语面的 6 个 Win32 `extern` 迁至 `std.sys`：

- 移除 `GetStdHandle`、`WriteFile`：`b86_write_fd` 改用 `sys::std_handle(sys::StdStream::OUT / ERR)` + `sys::write_file`；
- 移除 `GetEnvironmentVariableA`：`b86_getenv` 改用 `sys::env_get(name, out, cap - 1)` 并保证 NUL 结尾；
- 移除 `CreateFileA`、`ReadFile`、`CloseHandle`：`b86_read_bin` 改用同文件 `b86_write_all` 已使用的 `sys::sys_file_open_read` / `sys_file_read` / `sys_file_close`。

## 依据（原文引用）

- `docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` 决策 1/6：`compiler/src/` 只通过 `std.sys` 访问 OS。
- `TC-0219` / `TC-0220`：`sys::env_get`（预留 1 字节并补 NUL）与 `sys::write_file(sys::std_handle(...))` 已在 `main.mtm` / `pkg_meta.mtm` 验证通过。
- `compiler/src/backend_8086.mtm:1620`：`b86_write_all` 已采用 `sys::sys_file_open_write` / `sys_file_write` / `sys_file_close`。

## 变更级别与理由

L2：修改自举编译器模块 `compiler/src/backend_8086.mtm`（影响 L2 固定点产物），无公开 API/IR/CLI 变更。

## 允许改动的文件（白名单）

- `compiler/src/backend_8086.mtm`
- `.ai/task-cards/TC-0221-backend8086-sys-migration.md`
- `.ai/sessions/SESSION-20261229-10.md`

## 明确禁止

- 不修改 `src/lib/sys.mtm`、`compiler/src/codegen_x64.mtm`、测试断言。
- 不在本卡迁移 `GetFileAttributesA` / `DeleteFileA`（待 `std.sys` 补字节路径/元数据原语后单卡处理）。

## 设计方案（五要素）

1. **改动点与文件**：仅改 `compiler/src/backend_8086.mtm`：删除 6 个 Win32 `extern`，改写 `b86_write_fd`、`b86_getenv`、`b86_read_bin`。
2. **技术取向**：复用 `sys::std_handle`、`sys::write_file`、`sys::env_get` 及同文件已用的 `sys::sys_file_*` 读取路径（`backend_8086.mtm` Win32 extern 由 8 减至 2）。
3. **兼容性与影响面**：`b86_write_fd` 仅映射 `-11`/`-12`（全文件调用点实测均为 `-12`）；`b86_getenv` 传 `cap - 1` 并在成功与失败分支均写 NUL，返回 `0` 表示未找到/越界，与原语义一致；`b86_read_bin` 保持 `70000` 缓冲上限与 `null` 错误返回语义。
4. **被否决方案及理由**：否决强行迁 `GetFileAttributesA`/`DeleteFileA`——其调用点传入的是 `pointer(byte)` 路径而非 `String`，留待统一补充字节路径/元数据原语的 S2 卡。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 全绿（覆盖 `rom8086` 双端套件与 L2 12 模块固定点）。

## 验收

- [x] `compiler/src/backend_8086.mtm` 仅保留 `GetFileAttributesA` 与 `DeleteFileA` 两个 Win32 `extern`。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **887/887**、Wall 147.3s；L2 12 模块固定点 `8D56EDF0ED2E7D9046B831DA7CC6DB056EE366067EC8D80755175721679B0905`；L2 **693/693**、Wall 171.2s → `VERIFY OK`）。
- [x] `.ai/sessions/SESSION-20261229-10.md` 记录完成情况与验证结果。
