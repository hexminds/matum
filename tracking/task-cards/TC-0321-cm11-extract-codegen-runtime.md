---
id: TC-0321
title: CM-11 第五切片：从 codegen_x64.mtm 无环抽离 codegen_runtime.mtm（运行时 helper 发射）
status: Done
level: L2
created: 2026-12-31T20:22:00+08:00
owner: funnyddq
related: [TC-0263, TC-0311, TC-0318, TC-0319, TC-0320, CM-11]
---

# TC-0321 — CM-11 第五切片：无环抽离 `codegen_runtime.mtm`

## 1. 背景与目标

`TC-0320` 已抽离 `compiler/src/codegen_mono.mtm`，`compiler/src/codegen_x64.mtm` 降至 `12,718` 行。其中 `emit_runtime_helpers`（`654` 行）是除 `emit_expr`/`emit_unit_mod` 外最大的独立函数，且仅依赖 `asm_buf` 与两个目标标志位（`g_linux_x64`、`g_darwin_x64`）。本卡将其无环抽离为 `compiler/src/codegen_runtime.mtm`。

## 2. 五要素设计方案

1. **改动点与白名单文件**
   - 新增：`compiler/src/codegen_runtime.mtm`
   - 修改：`compiler/matum.toml`（登记 `codegen_runtime`，共 21 模块）、`compiler/src/codegen_x64.mtm`（迁出 `emit_runtime_helpers` 并保留薄转发）、`tests/compiler_pkg/test.py`（21 模块自举清单）
   - 记录：`.ai/task-cards/TC-0321-cm11-extract-codegen-runtime.md`、`.ai/sessions/SESSION-20261231-31.md`、`gen_ai_index.py` 生成文件
2. **技术取向**
   - `compiler/src/codegen_runtime.mtm` 仅依赖 `asm_buf`，对 `codegen_x64.mtm` 及其他模块**零反向依赖**；
   - 导出 `public unsafe function rt_emit_helpers(ab: pointer(asm_buf::AsmBuf), linux_x64: i32, darwin_x64: i32): void`，通过参数传入目标标志位，避免引入全局状态副本；
   - 内部将 `ab_str`/`ab_ch` 等替换为 `asm_buf::buf_*`；
   - `codegen_x64.mtm` 保留 `emit_runtime_helpers(ab)` 薄转发至 `codegen_runtime::rt_emit_helpers(ab, g_linux_x64, g_darwin_x64)`；
   - 零语义变化、零行为变化，生成的汇编与之前逐字节一致。
3. **兼容性与影响面**
   - 公开 CLI、IR、汇编输出、诊断文案逐字节不变；
   - `compiler/` 从 20 模块增至 21 模块；
   - `driver.mtm` 零改动。
4. **被否决方案及理由**
   - *在 `codegen_runtime.mtm` 内维护独立 `g_linux_x64`/`g_darwin_x64` 副本*：否决，重复状态易失步；直接作为形参传递更纯净且无副作用。
   - *同时迁入 `emit_data_section`*：否决，`emit_data_section` 依赖 `codegen_ctx`、`ab_glob_sym` 与 `parse_hex_cp`，单独保留 `codegen_runtime.mtm` 仅依赖 `asm_buf` 更加内聚低风险。
5. **验证方式与期望值来源**
   - `python tools/verify.py --bootstrap`：
     - 文档/版本/索引/预算/站点门禁全部通过；
     - L2 21 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe` SHA256 一致；
     - C11 全量与 L2 全量 `0 failed`。
   - 检查 `codegen_x64.mtm` 行数下降（`12,718 → 12,069`）。

## 3. 验收标准

- [x] `compiler/src/codegen_runtime.mtm` 已创建并登记入 `compiler/matum.toml`，依赖 DAG 严格无环（仅依赖 `asm_buf`）。
- [x] `codegen_x64.mtm` 行数实质下降（`12,718 → 12,069`，`-649` 行）。
- [x] `tests/compiler_pkg/test.py` 已更新为 21 模块自举清单。
- [x] L2 21 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe`（SHA256 `9A9C5683281ECC8FDBD1DE54FDF8453997CDC1BCA9E2A35E732789EFD93D0683`）已达成；C11 Release 全量 `59/60` 套件 `1120/1127`（`compiler_pkg 41/41`）、L2 全量 `59/60` 套件 `860/867`（`compiler_pkg 41/41`），两侧仅 `git` 套件 `1/8` 失败（实锤沙箱 `sh.exe` `NtCreateDirectoryObject` `0xC0000022` 权限限制）。
