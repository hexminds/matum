---
card_id: TC-0220
title: 迁移 pkg_meta.mtm 标准流写入至 std.sys（清空 Win32 extern）
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

继续推进 `ADR-0055` S2 编译器源码迁移，清空 `compiler/src/pkg_meta.mtm` 中的全部 Win32 `extern` 声明：

- 移除 `extern function GetStdHandle` 与 `extern function WriteFile`；
- 将 `pm_write_fd(fd, buf, len)` 改为通过 `sys::std_handle(sys::StdStream::OUT / ERR)` 与 `sys::write_file` 写入标准流。

## 依据（原文引用）

- `docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` 决策 1/6：`compiler/src/` 只通过 `std.sys` 访问 OS，不再各自 `extern` Win32；S2 阶段将 `pkg_meta.mtm` 等文件的 Win32 依赖迁到 `std.sys`。
- 实测扫描：全仓所有 `pm_write_*` 调用点传入的 `fd` 仅 `-11`（stdout）与 `-12`（stderr）。
- `TC-0216`：清单模式下已自动为每个含 `import "sys"` 的编译单元（含 `pkg_meta.mtm`）登记 `"sys"` import alias。

## 变更级别与理由

L2：修改自举编译器模块 `compiler/src/pkg_meta.mtm`（影响 L2 固定点产物），无公开 API/IR/CLI 变更。

## 允许改动的文件（白名单）

- `compiler/src/pkg_meta.mtm`
- `.ai/task-cards/TC-0220-pkg-meta-sys-stdio.md`
- `.ai/sessions/SESSION-20261229-09.md`

## 明确禁止

- 不修改 `src/lib/sys.mtm`、`compiler/src/codegen_x64.mtm`、测试断言。
- 不在本卡顺手迁移 `pkg_verify.mtm` / `backend_8086.mtm` / `main.mtm` / `pkg_fetch.mtm`（留给后续 S2 卡）。

## 设计方案（五要素）

1. **改动点与文件**：仅改 `compiler/src/pkg_meta.mtm`：删除 `GetStdHandle`/`WriteFile` 的 `extern` 声明，改写 `pm_write_fd`。
2. **技术取向**：沿用 `compiler/src/main.mtm`（`TC-0215`）已验证的 `sys::write_file(sys::std_handle(sys::StdStream::OUT/ERR), buf, len)` 写法。
3. **兼容性与影响面**：`fd == -11` 映射 `OUT`，`fd == -12` 映射 `ERR`，其余未知 `fd` 直接返回；行为与既有全部调用点等价。`pkg_meta.mtm` 自此成为零 Win32 `extern` 的编译器模块。
4. **被否决方案及理由**：否决将 `pkg_meta.mtm` 与 `pkg_verify.mtm` 合并成一张卡——`pkg_verify.mtm` 还需 `std.sys` 目录枚举/文件元数据原语（`FindFirstFileA`/`GetFileAttributesA` 尚无对应平台无关 API），拆分可保持本卡最小且可立即验证。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 全绿（覆盖 `compiler_pkg` 等全部依赖 `pm_write_*` 输出的双端套件及 L2 12 模块固定点）。

## 验收

- [x] `compiler/src/pkg_meta.mtm` 中零 Win32 `extern` 声明。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **887/887**、Wall 92.6s；L2 12 模块固定点 `AB175FB7212BB09BC107AB15FE3A2448FDF458842B54B7D55C189A7DF8BC12D6`；L2 **693/693**、Wall 153.2s → `VERIFY OK`）。
- [x] `.ai/sessions/SESSION-20261229-09.md` 记录完成情况与验证结果。
