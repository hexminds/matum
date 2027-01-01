---
id: TC-0322
title: CM-11 第六切片：从 codegen_x64.mtm 无环抽离 codegen_inline_asm.mtm（内联汇编校验与发射）
status: Done
level: L2
created: 2026-12-31T20:28:00+08:00
owner: funnyddq
related: [TC-0263, TC-0311, TC-0318, TC-0319, TC-0320, TC-0321, CM-11]
---

# TC-0322 — CM-11 第六切片：无环抽离 `codegen_inline_asm.mtm`

## 1. 背景与目标

`TC-0321` 已抽离 `compiler/src/codegen_runtime.mtm`，`compiler/src/codegen_x64.mtm` 降至 `12,068` 行。其中 `asm_is_alpha` ～ `emit_inline_asm`（`361` 行）是完全自包含的内联汇编语法校验与渲染 pass，仅依赖 `asm_buf`、`diag`、`tokens` 与 `stdio` 字符串辅助函数，对 `codegen_ctx`、`ast`、`codegen_x64.mtm` 均无依赖。本卡将其无环抽离为 `compiler/src/codegen_inline_asm.mtm`。

## 2. 五要素设计方案

1. **改动点与白名单文件**
   - 新增：`compiler/src/codegen_inline_asm.mtm`
   - 修改：`compiler/matum.toml`（登记 `codegen_inline_asm`，共 22 模块）、`compiler/src/codegen_x64.mtm`（迁出 `asm_is_*`/`asm_eq_ci`/`emit_inline_asm` 并保留 `emit_inline_asm` 薄转发）、`tests/compiler_pkg/test.py`（22 模块自举清单）
   - 记录：`.ai/task-cards/TC-0322-cm11-extract-codegen-inline-asm.md`、`.ai/sessions/SESSION-20261231-32.md`、`gen_ai_index.py` 生成文件
2. **技术取向**
   - `compiler/src/codegen_inline_asm.mtm` 仅依赖 `diag`、`tokens`、`asm_buf` 与 `import "stdio"`，对 `codegen_ctx`、`ast`、`codegen_x64.mtm` **零反向依赖**；
   - 导出 `public unsafe function iasm_emit(ab: pointer(asm_buf::AsmBuf), src: pointer(byte), start: i32, text_len: i32, line: i32): void`；
   - 内部将 `ab_str`/`ab_ch`/`ab_span` 替换为 `asm_buf::buf_str`/`asm_buf::buf_ch`/`asm_buf::buf_span`；
   - `codegen_x64.mtm` 保留 `emit_inline_asm(cg, np)` 薄转发至 `codegen_inline_asm::iasm_emit(cg.ab, cg.src, np.text_off, np.text_len, np.line)`；
   - 零语义变化、零行为变化，生成的汇编与诊断文案逐字节一致。
3. **兼容性与影响面**
   - 公开 CLI、IR、汇编输出、诊断文案逐字节不变；
   - `compiler/` 从 21 模块增至 22 模块；
   - `driver.mtm` 零改动。
4. **被否决方案及理由**
   - *同时迁出 `emit_data_section`*：否决，`emit_data_section` 依赖 `codegen_ctx`、`ab_glob_sym` 与 `parse_hex_cp`，与内联汇编发射职责不同；分开抽离保持 `codegen_inline_asm` 仅依赖基础模块。
   - *让 `codegen_inline_asm` 直接接收 `CodegenCtx` 与 `AstNode`*：否决，会引入对 `codegen_ctx`/`ast`/`lexer` 的不必要耦合，直接传 `(ab, src, start, text_len, line)` 更简洁纯净。
5. **验证方式与期望值来源**
   - `python tools/verify.py --bootstrap`：
     - 文档/版本/索引/预算/站点门禁全部通过；
     - L2 22 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe` SHA256 一致；
     - C11 全量与 L2 全量 `0 failed`（若沙箱 `git` 权限限制重现则单独核验并原样记录）。
   - 检查 `codegen_x64.mtm` 行数下降（`12,068 → 11,713` 附近）。

## 3. 验收标准

- [x] `compiler/src/codegen_inline_asm.mtm` 已创建并登记入 `compiler/matum.toml`，依赖 DAG 严格无环（仅依赖 `diag`、`tokens`、`asm_buf`）。
- [x] `codegen_x64.mtm` 行数实质下降（`12,068 → 11,712`，`-356` 行）。
- [x] `tests/compiler_pkg/test.py` 已更新为 22 模块自举清单。
- [x] L2 22 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe`（SHA256 `888279D6882DBFE30175B036BE2A74758C59348234AE6A871C738B3C61F529D2`）已达成；C11 Release 全量 `59/60` 套件 `1120/1127`（`asm 13/13`、`compiler_pkg 41/41`）、L2 全量 `59/60` 套件 `860/867`（`asm 13/13`、`x64_os 8/8`、`compiler_pkg 41/41`），两侧仅 `git` 套件 `1/8` 失败（沙箱 `sh.exe` 权限限制，与本次重构无关）。
