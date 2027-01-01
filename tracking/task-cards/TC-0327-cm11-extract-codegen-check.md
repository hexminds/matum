---
id: TC-0327
title: "CM-11 第十一切片：从 codegen_x64.mtm 无环抽离 codegen_check.mtm（panic_handler 唯一性、导出/自定义节校验与 8086-rom 目标拒绝）"
status: Done
level: L2
created: 2026-12-31T21:25:00+08:00
owner: funnyddq
related:
  - CM-11
  - TC-0326
  - TC-0325
  - TC-0324
---

# TC-0327 — CM-11 第十一切片：无环抽离 `codegen_check.mtm`

## 1. 背景与目标

`CM-11` 第十切片（`TC-0326`）已将 `codegen_lit.mtm` 无环抽离，`codegen_x64.mtm` 降至 `11,037` 行（26 模块）。本切片继续抽离单元级静态校验函数（`#[panic_handler]` 唯一性登记与归属判定、导出符号与自定义节用途一致性检查、`8086-rom` 目标特性拒绝检查）。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 新增 `compiler/src/codegen_check.mtm`（命名空间 `compiler::codegen_check`，`cck_` 前缀导出，依赖 `diag`/`tokens`/`lexer`/`ast`/`asm_buf`/`codegen_ctx`/`codegen_sr`）：
     - `cck_register_panic_handler_flag(cg, is_ph, line): void`
     - `cck_panic_entry_is_own(cg, sr, m_mod, m_off, m_len): i32`
     - `cck_check_unit_exports_and_sections(cg, is_local_sr, glob_is_extern): void`
     - `cck_target8086_check_panic(src, tl, pool): i32`
   - 更新 `compiler/matum.toml`：新增 `codegen_check` 模块并加入 `codegen_x64.deps`（共 27 模块）。
   - 更新 `compiler/src/codegen_x64.mtm`：`use compiler::codegen_check;` 并将上述 4 个函数替换为薄转发（`target8086_check_panic` 保持 `public` 签名不变）。
   - 更新 `tests/compiler_pkg/test.py`：在 `self_modules` 中加入 `codegen_check.mtm`。
2. **技术取向**：严格逐字搬迁原有实现，通过显式参数 `glob_is_extern` 解除对 `codegen_x64.mtm` 全局数组 `el_glob_is_extern` 的依赖；内部使用 `codegen_ctx::ctx_sr_eq`、`codegen_sr::csr_register_export_sym`、`asm_buf::buf_*` 与局部 `cck_span_eq`，保持零环路依赖。
3. **兼容性与影响面**：`driver.mtm` 与公开 CLI 零改动；所有诊断文案与行列号逐字不变；L2 自举固定点须保持 `l2_stage2.exe == l2_stage3.exe`。
4. **被否决方案及理由**：
   - 方案 B：把 `check_unit_abi_conflicts` 一并迁入 `codegen_check.mtm`。否决理由：`check_unit_abi_conflicts` 调用 `fn_decl_sig_equal`（依赖 `node_type_tag` 等复杂类型比较），强行搬迁会复制类型标签逻辑或引入循环依赖；留作后续切片处理。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 退出码 `0`，27 模块 L2 固定点通过，C11 与 L2 全量测试通过。

## 3. 验收标准

- [x] `compiler/src/codegen_check.mtm` 无反向依赖 `codegen_x64`。
- [x] `compiler/src/codegen_x64.mtm` 仅保留薄转发，不保留重复逻辑。
- [x] `native L2 bootstrap OK (27 modules, binary fixed point)`。
- [x] 文档/版本/索引/预算/站点门禁全绿。

## 4. 验证记录

- `python tools/verify.py --bootstrap`（退出码 `0`，`Total time: 173.07s`）：
  - 文档/版本/索引/预算/站点门禁全 PASS（`check_docs` 0 error / 0 warning、`doc_version` 127 locked docs checked、`gen_ai_index` 3 ok、`check_context_budget` ok、`docs_site` 0 error）；
  - `build (release)` PASS；
  - L2 27 模块二进制固定点：`native L2 bootstrap OK (27 modules, binary fixed point)`（`l2_stage2.exe == l2_stage3.exe`，SHA256 `F886FCB969EB62AA55F720092E153C3A95E806D10F262D2192018159761C8C5E`，`stage1 14.63s` / `stage2 15.70s` / `stage3 15.00s` / total `45.33s`）；
  - C11 Release 全量：`60 suites | 1127/1127 passed | 0 failed | wall 44.3s`；
  - L2（`bootstrap/l2_stage3.exe`）全量：`60 suites | 867/867 passed | 0 failed | wall 69.6s`。
- 体量变化：`compiler/src/codegen_x64.mtm` `11,037 → 10,888` 行（净减 149 行）；新增 `compiler/src/codegen_check.mtm` `200` 行。
