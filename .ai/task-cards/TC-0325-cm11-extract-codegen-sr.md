---
id: TC-0325
title: "CM-11 第九切片：从 codegen_x64.mtm 无环抽离 codegen_sr.mtm（StructReg 符号、导出与字符串函数表查询注册）"
status: Done
level: L2
created: 2026-12-31T20:55:00+08:00
owner: funnyddq
related:
  - CM-11
  - TC-0324
  - TC-0323
  - TC-0319
---

# TC-0325 — CM-11 第九切片：无环抽离 `codegen_sr.mtm`

## 1. 背景与目标

`CM-11` 第八切片（`TC-0324`）已将 `codegen_data.mtm` 无环抽离，`codegen_x64.mtm` 降至 `11,324` 行（24 模块）。本切片继续抽离纯 `StructReg` 符号/导出/字符串返回函数表查询与注册函数，零反向依赖 `ast` / `lexer` / `tokens` / `codegen_x64.mtm`。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 新增 `compiler/src/codegen_sr.mtm`（命名空间 `compiler::codegen_sr`，`csr_` 前缀导出）：
     - `csr_register_str_fn` / `csr_is_str_fn`
     - `csr_register_sym` / `csr_find_sym` / `csr_extern_decl_index`
     - `csr_sym_is_cross_mod` / `csr_sym_is_cross_mod_src` / `csr_sym_owner_mod`
     - `csr_st_is_cross_mod_struct` / `csr_find_sym_in_mod` / `csr_sym_is_ambiguous`
     - `csr_register_export_sym` / `csr_find_export_name`
   - 更新 `compiler/matum.toml`：新增 `codegen_sr` 模块（`deps = ["diag", "asm_buf", "codegen_ctx"]`），并加入 `codegen_x64.deps`（共 25 模块）。
   - 更新 `compiler/src/codegen_x64.mtm`：`use compiler::codegen_sr;` 并将上述函数替换为薄转发，保留原有内部调用签名。
   - 更新 `tests/compiler_pkg/test.py`：在 `self_modules` 中加入 `codegen_sr.mtm`。
2. **技术取向**：严格保持 `StructReg` 行为与诊断文案逐字一致；`csr_register_export_sym` 直接复用 `asm_buf::buf_str`/`buf_span` 与 `diag::diag_error_raw`。
3. **兼容性与影响面**：`driver.mtm` 与公开 CLI 零改动；输出汇编逐字节不变；L2 自举固定点须保持 `l2_stage2.exe == l2_stage3.exe`。
4. **被否决方案及理由**：
   - 方案 B：把上述函数直接并入 `codegen_ctx.mtm`。否决理由：`codegen_ctx.mtm` 定位是结构体布局与动态容量底座（数据定义 + 扩容原语），混入符号碰撞/导出重名诊断/字符串返回表语义会使其膨胀为杂物模块；独立 `codegen_sr.mtm` 边界更清晰。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 退出码 `0`（或显式核对任何并发夹具抖动），25 模块 L2 固定点通过，C11 与 L2 全量测试通过。

## 3. 验收标准

- [x] `compiler/src/codegen_sr.mtm` 仅依赖 `diag`、`asm_buf`、`codegen_ctx`，对 `ast` 与 `codegen_x64.mtm` 零反向依赖。
- [x] `compiler/src/codegen_x64.mtm` 仅保留薄转发，不保留重复逻辑。
- [x] `native L2 bootstrap OK (25 modules, binary fixed point)`。
- [x] 文档/版本/索引/预算/站点门禁全绿。

## 4. 验证记录

- `python tools/verify.py --bootstrap`（退出码 `0`，`Total time: 165.55s`，`VERIFY OK`）：
  - 文档/版本/索引/预算/站点门禁全 PASS（`check_docs` 0 error / 0 warning、`doc_version` 127 locked docs checked、`gen_ai_index` 3 ok、`check_context_budget` ok、`docs_site` 0 error）；
  - `build (release)` PASS；
  - L2 25 模块二进制固定点：`native L2 bootstrap OK (25 modules, binary fixed point)`（`l2_stage2.exe == l2_stage3.exe`，SHA256 `CCB238A747A85CCDAA184CFE151A073C0FFF24310CC5146BF4402C822997A2B4`，`stage1 15.64s` / `stage2 16.44s` / `stage3 13.29s` / total `45.38s`）；
  - C11 Release 全量：`60/60 suites | 1127/1127 passed | 0 failed`（`wall 39.8s`）；
  - L2 全量：`60/60 suites | 867/867 passed | 0 failed`（`wall 67.2s`，`git 8/8` PASS）。
