---
card_id: TC-0217
title: 扩容 L2 StructReg.m_* 表上限 512→2048，修复跨模块 payload-enum sret 丢失（BUG-111）
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

根治 `BUG-111`：`compiler/matum.toml` 多模块构建（含 `src/lib/sys.mtm`、`sys_win.mtm`、`core.mtm`）共含 **1,074 个函数定义**，超出 `compiler/src/codegen_x64.mtm` 中 `StructReg.m_*` 表的硬编码上限 **`512`**（`sr.m_count < 512` 静默丢弃后续函数）。导致 `sys::write_file` 未被导入 `cg.fn_*`，`mono_refresh_dep_sigs` 无法刷新其 `Result(i64, SysError)` 的 `sret` 元数据，`bootstrap/driver.asm` 调用 `write_file` 时漏传隐藏 `sret` 指针（将 `handle=1` 放进 `rcx` → `0xC0000005`）。

修复后：
- `StructReg.m_*` 容量从 `512` 扩至 `2048`（`cg.fn_*` 已为 `8192`）；
- `sys::write_file` 进入 `cg.fn_*` 并由既有 `mono_refresh_dep_sigs` 刷新 `sret` 签名；
- `bootstrap/driver.asm` 的 `out_bytes`/`err_bytes` 调用 `write_file` 时正确分配并传入隐藏 `sret` 指针；
- `os_primitives_l2`（16 条）、`unsafe_l2`（7 条）与 `python tools/verify.py --bootstrap` 全绿，解除 `TC-0215` / `TC-0216` 阻塞。

## 依据（原文引用）

- 实测函数统计（`compiler/src/*.mtm` + `src/lib/{sys,sys_win,core}.mtm`）：`ast 66 + backend_8086 84 + codegen_x64 413 + diag 13 + lexer 12 + main 76 + parser 72 + pkg_fetch 58 + pkg_meta 84 + pkg_verify 29 + tokens 45 + sys 64 + sys_win 58 + core 0 = 1074`。
- `compiler/src/codegen_x64.mtm:494-509`：`sr.m_*` 全部 `malloc(512 * 4)`；第 `1834` 与 `1898` 行以 `sr.m_count < 512` 静默截断。
- 单模块对照探针（`repro_manifest_sret.py`，函数总数 < 512）：`l2_stage1.exe --manifest` 构建运行 `let _ = sys::write_file(sys::std_handle(sys::StdStream::OUT), buf, n);` 正常输出 `b'A\n'`，退出码 0。

## 变更级别与理由

L2：修改自举前端 `compiler/src/codegen_x64.mtm`（影响 L2 固定点产物），无公开 API/IR/CLI 变更。

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`
- `.ai/bug-log.md`（修复后将 `BUG-111` 置 `Fixed`）
- `.ai/task-cards/TC-0215-sys-legacy-shim.md`、`TC-0216-manifest-sys-import-alias.md`、`TC-0217-structreg-method-cap-2048.md`
- `.ai/sessions/SESSION-20261229-06.md`（回填收口结果）

## 明确禁止

- 不修改 `src/lib/sys.mtm`、`src/ir/`、`src/platform/`。
- 不修改或放宽任何测试断言。
- 不顺手改 `BUG-109`（若仍独立存在则继续保留 `Open`）。

## 设计方案（五要素）

1. **改动点与文件**：仅改 `compiler/src/codegen_x64.mtm`：`struct_reg_init` 中 13 个 `sr.m_*` 数组（`m_sidx`/`m_offs`/`m_lens`/`m_must_use`/`m_panic_handler`/`m_ph_mod`/`m_exp_off`/`m_exp_len`/`m_call_abi`/`m_ret_sidx`/`m_ret_ptr_depth`/`m_ret_type`/`m_ret_elem_size`）由 `malloc(512 * 4)` 改为 `malloc(2048 * 4)`；第 `1834` 与 `1898` 行上限判断由 `sr.m_count < 512` 改为 `sr.m_count < 2048`。
2. **技术取向**：最小容量扩容，完全复用既有 `mono_refresh_dep_sigs`（`BUG-032 / TC-0124`）机制，不引入新数据结构或旁路。
3. **兼容性与影响面**：仅增加堆上 `StructReg` 約 78 KB 内存（13 × 1536 × 4 字节），远小于 `cg.fn_*` 既有 `8192` 上限；不影响单模块或无泛型程序语义。
4. **被否决方案及理由**：
   - 否决临时将 `main.mtm` 改为 `sys::sys_file_write`：仅规避 `BUG-111`，后续 S2 迁移其它模块仍会因 `512` 上限丢失跨模块函数签名（包括 `sret`、`must_use`、`call_abi`）。
   - 否决本卡顺手改成动态扩容：涉及 `realloc` 与多处同步更新，超出根治 `BUG-111` 最小范围。
5. **验证方式与期望值来源**：
   - 红阶段（已取证）：`bootstrap/l2_stage3.exe --compile` 与 `os_primitives_l2`/`unsafe_l2` 23 条全部 `0xC0000005`；`driver.asm` 中 `call write_file` 未传 `sret`。
   - 绿阶段：`python tools/bootstrap.py --mode l2 --no-build` 固定点一致且 `driver.asm` 的 `out_bytes`/`err_bytes` 在 `call write_file` 前发射 `lea rax, [rbp - ...]` 并将 `handle` 移入 `rdx`、`buf` 移入 `r8`、`count` 移入 `r9`；`python tools/test.py -c os_primitives,unsafe,std_sys` 80/80 PASS；`python tools/verify.py --bootstrap` 全绿。

## 验收

- [x] `bootstrap/driver.asm` 的 `out_bytes PROC` / `err_bytes PROC` 调用 `write_file` 时正确传 `sret`（`rcx = lea [rbp - 32]`, `rdx = handle (1/2)`, `r8 = buf`, `r9 = count`）。
- [x] `python tools/test.py -c os_primitives,unsafe,std_sys` 80/80 PASS。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **887/887**、Wall 94.4s；L2 12 模块固定点 `D8666D5611F8B9CC211C933ED6459D02DE5AFF80B3095D1E8F438C5931EE5CE6`；L2 **693/693**、Wall 94.2s → `VERIFY OK`）。
- [x] `.ai/bug-log.md` 中 `BUG-111` 标 `Fixed`；`TC-0215`、`TC-0216`、`TC-0217` 均置 `Done`。
