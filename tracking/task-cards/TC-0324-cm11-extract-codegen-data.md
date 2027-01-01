---
id: TC-0324
title: CM-11 第八切片：从 codegen_x64.mtm 无环抽离 codegen_data.mtm（数据段发射、内置 extern 判定与 MASM 关键字判定）
status: Done
level: L2
created: 2026-12-31T20:47:00+08:00
owner: funnyddq
related: [TC-0311, TC-0318, TC-0319, TC-0320, TC-0321, TC-0322, TC-0323, CM-11]
---

# TC-0324 — CM-11 第八切片：无环抽离 `codegen_data.mtm`

## 1. 背景与目标

`TC-0323`（`537d862`）已完成 `CM-11` 第七切片（抽离 `codegen_i128.mtm`），`compiler/src/codegen_x64.mtm` 降至 `11,566` 行。其中：
- `emit_data_section`（`L10102-L10300`，`199` 行）
- `is_builtin_extern`（`L10301-L10332`，`32` 行）
- `is_masm_kw_sym`（`L3914-L3939`，`26` 行）

组成独立的数据段发射与符号判定子簇，不依赖 `ast`、`parser`、`sema_mem`、`emit_expr`、`emit_stmt` 等前端/表达式层状态，适合作为 `CM-11` 第八切片无环抽离为 `compiler/src/codegen_data.mtm`。

## 2. 五要素设计方案

1. **改动点与白名单文件**
   - 新增：`compiler/src/codegen_data.mtm`
   - 修改：`compiler/matum.toml`（登记 `codegen_data`，共 24 模块）、`compiler/src/codegen_x64.mtm`（迁出函数体并保留薄转发）、`tests/compiler_pkg/test.py`（24 模块自举清单）
   - 记录：`.ai/task-cards/TC-0324-cm11-extract-codegen-data.md`、`.ai/sessions/SESSION-20261231-34.md`、`gen_ai_index.py` 生成文件
2. **技术取向**
   - `compiler/src/codegen_data.mtm` 仅依赖 `tokens`、`asm_buf`、`codegen_abi`、`codegen_types`、`codegen_ctx`，对 `ast`、`codegen_x64.mtm` **零反向依赖**；
   - 所有导出统一加 `cd_` 前缀避免 L2 非清单模式同名碰撞（沿用 `TC-0323` 教训）：
     - `cd_is_masm_kw_sym(src, off, len)`
     - `cd_is_builtin_extern(src, off, len, is_lib)`
     - `cd_emit_data_section(cg, is_posix, glob_is_extern)`
   - `cd_emit_data_section` 所需的 `span_eq`、`hex_digit_val`/`parse_hex_cp`、`sym_is_cross_mod`/`ab_glob_sym` 以模块内私有 `cd_*` 辅助实现，消除对 `codegen_x64.mtm` 内部函数的反向调用；
   - `is_posix` 与 `el_glob_is_extern` 由调用方传入，避免访问模块级全局变量；
   - `codegen_x64.mtm` 保留 `emit_data_section`、`is_builtin_extern`、`is_masm_kw_sym` 薄转发，所有既有调用点与生成汇编逐字节不变。
3. **兼容性与影响面**
   - 公开 CLI、IR、汇编输出、诊断文案逐字节不变；
   - `compiler/` 从 23 模块增至 24 模块；
   - `driver.mtm` 零改动。
4. **被否决方案及理由**
   - *同时抽离 `volatile`/`atomic`（`L5284-L5550`）*：否决，它们直接调用 `emit_expr`、`expr_ptr_depth`、`expr_base_type_tag` 等，会造成循环依赖。
   - *将 `parse_hex_cp` 从 `codegen_x64.mtm` 一并删除*：否决，`decoded_str_len` 仍调用 `parse_hex_cp` 与 `hex_digit_val`，本卡保持最小改动面。
5. **验证方式与期望值来源**
   - `python tools/verify.py --bootstrap`：
     - 文档/版本/索引/预算/站点/`clang_format` 门禁全部通过；
     - L2 24 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe` SHA256 一致；
     - C11 全量与 L2 全量测试通过（若环境存在沙箱限制则如实记录）。

## 3. 验收标准

- [x] `compiler/src/codegen_data.mtm` 已创建并登记入 `compiler/matum.toml`，依赖 DAG 严格无环（仅依赖 `tokens`、`asm_buf`、`codegen_abi`、`codegen_types`、`codegen_ctx`）。
- [x] `codegen_x64.mtm` 行数实质下降（`11,566 → 11,324`，`-242` 行），既有 `emit_data_section`/`is_builtin_extern`/`is_masm_kw_sym` 行为逐字节一致。
- [x] `tests/compiler_pkg/test.py` 已更新为 24 模块自举清单。
- [x] L2 24 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe` 达成（SHA256 `1527165BAF569E2441671697EE1B15A3E92E8611FC9580CE352A93805032B481`）；C11 全量 `60/60 | 1127/1127 | 0 failed`，L2 全量并发下 `59/60 | 866/867`（仅 `git/core_config_override` 并发偶发失败，单跑 `git` 套件 `8/8 PASS`）。
