---
card_id: TC-0224
title: 迁移 pkg_verify/main/pkg_fetch 全部 GetFileAttributesA 与 DeleteFileA 至 std.sys
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

继续推进 `ADR-0055` S2 编译器源码迁移，使用 `TC-0223` 新增的 `sys::path_kind_cstr` 与 `sys::path_remove_cstr` 清空剩余 3 个编译器模块中的全部 `GetFileAttributesA` 与 `DeleteFileA`：

- `compiler/src/pkg_verify.mtm`：移除 `GetFileAttributesA`（`checksum_tree`）；
- `compiler/src/main.mtm`：移除 `GetFileAttributesA`（`host_is_darwin`）与 5 处 `DeleteFileA`；
- `compiler/src/pkg_fetch.mtm`：移除 `GetFileAttributesA`（`pf_path_kind`）与 1 处 `DeleteFileA`。

## 依据（原文引用）

- `docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` 决策 1/6：`compiler/src/` 只通过 `std.sys` 访问 OS。
- `TC-0223`：`sys::path_kind_cstr`（`0`=MISSING、`1`=FILE、`2`=DIR、`3`=SYMLINK、`4`=OTHER、`<0`=错误）与 `sys::path_remove_cstr` 已在 C11/L2 双端验证通过。

## 变更级别与理由

L2：修改 3 个自举编译器模块（影响 L2 固定点产物），不改 `src/lib/sys*.mtm` 或公开契约。

## 允许改动的文件（白名单）

- `compiler/src/pkg_verify.mtm`
- `compiler/src/main.mtm`
- `compiler/src/pkg_fetch.mtm`
- `.ai/task-cards/TC-0224-migrate-path-kind-remove.md`
- `.ai/sessions/SESSION-20261229-13.md`

## 明确禁止

- 不修改 `src/lib/sys*.mtm`、`compiler/src/codegen_x64.mtm` 或测试断言。
- 不在本卡迁移目录枚举、`CreateDirectoryA`/`RemoveDirectoryA`、`MoveFileA`/`CopyFileA` 或管道/进程创建。

## 设计方案（五要素）

1. **改动点与文件**：仅改 `pkg_verify.mtm`、`main.mtm`、`pkg_fetch.mtm`：删除 `GetFileAttributesA`/`DeleteFileA` extern 并替换为 `sys::path_kind_cstr`/`sys::path_remove_cstr`。
2. **技术取向**：直接复用 `TC-0223` 导出接口，零新增运行时符号（因此也不会影响 `tests/cfg/test.py` 的 C11 静态基线）。
3. **兼容性与影响面**：`pf_path_kind` 保持既有返回值语义（`0` 不存在、`1` 目录、`2` 文件）；`checksum_tree` 校验 `k <= 0` 与 `k != 2`；`host_is_darwin` 保持 `> 0` 判定文件存在性。
4. **被否决方案及理由**：否决顺手改 `tests/fetch/test.py`（`BUG-112`）或 `tests/cfg/test.py`（`BUG-113`），保持本卡职责单一。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 全绿（覆盖 `checksum`、`depverify`、`fetch`、`registry`、`git`、`l2_tmp_isolation`、`compiler_pkg` 等全部双端套件与 L2 12 模块固定点）。

## 验收

- [x] `compiler/src/*.mtm` 中 `GetFileAttributesA` 与 `DeleteFileA` 代码零命中。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **888/888**、Wall 107.1s；L2 12 模块固定点 `6C34450D10A7FB6389B5B90A6F23ED8FC2912B2517BEF1575356A190AF5ED8FE`；L2 **694/694**、Wall 94.3s → `VERIFY OK`）。
- [x] `.ai/sessions/SESSION-20261229-13.md` 记录完成情况与验证结果。
