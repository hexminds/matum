---
id: TC-0323
title: CM-11 第七切片：从 codegen_x64.mtm 无环抽离 codegen_i128.mtm（128 位整数字面量解析与运算发射）
status: Done
level: L2
created: 2026-12-31T20:34:00+08:00
owner: funnyddq
related: [TC-0164, TC-0311, TC-0318, TC-0319, TC-0320, TC-0321, TC-0322, CM-11]
---

# TC-0323 — CM-11 第七切片：无环抽离 `codegen_i128.mtm`

## 1. 背景与目标

`TC-0322` 已抽离 `compiler/src/codegen_inline_asm.mtm`，`compiler/src/codegen_x64.mtm` 降至 `11,712` 行。其中 `i128_suffix_uns` / `mul_hi_u64` / `parse_u128_span`（`68` 行）与 `emit_i128_mul_code` ～ `emit_i128_literal`（`112` 行）组成完整的 128 位整数解析与代码发射子系统，且仅依赖 `diag`、`asm_buf`、`codegen_abi` 与标签序号计数器 `label_seq`。本卡将其无环抽离为 `compiler/src/codegen_i128.mtm`。

## 2. 五要素设计方案

1. **改动点与白名单文件**
   - 新增：`compiler/src/codegen_i128.mtm`
   - 修改：`compiler/matum.toml`（登记 `codegen_i128`，共 23 模块）、`compiler/src/codegen_x64.mtm`（迁出 128 位解析与发射函数并保留薄转发）、`tests/compiler_pkg/test.py`（23 模块自举清单）
   - 记录：`.ai/task-cards/TC-0323-cm11-extract-codegen-i128.md`、`.ai/sessions/SESSION-20261231-33.md`、`gen_ai_index.py` 生成文件
2. **技术取向**
   - `compiler/src/codegen_i128.mtm` 仅依赖 `diag`、`asm_buf`、`codegen_abi`，对 `codegen_ctx`、`ast`、`lexer`、`codegen_x64.mtm` **零反向依赖**；
   - 导出：`i128_check_suffix_uns`、`i128_parse_u128_span`、`i128_emit_mul`、`i128_emit_shl`、`i128_emit_shr`、`i128_emit_divmod`、`i128_emit_literal`；
   - 需要生成内部标签的函数直接接收 `label_seq: pointer(i32)`，避免依赖 `CodegenCtx`；
   - `codegen_x64.mtm` 保留薄转发函数，所有既有调用点与生成汇编逐字节不变。
3. **兼容性与影响面**
   - 公开 CLI、IR、汇编输出、诊断文案逐字节不变；
   - `compiler/` 从 22 模块增至 23 模块；
   - `driver.mtm` 零改动。
4. **被否决方案及理由**
   - *让 `codegen_i128` 依赖 `codegen_ctx` 以复用 `new_label`*：否决，`new_label` 仅是 `label_seq` 自增，传 `pointer(i32)` 更轻且保持叶子依赖。
   - *同时迁入 `emit_data_section`*：否决，`emit_data_section` 依赖 `codegen_ctx`、`el_glob_is_extern`、`ab_glob_sym` 等状态，留待后续切片单独处理。
5. **验证方式与期望值来源**
   - `python tools/verify.py --bootstrap`：
     - 文档/版本/索引/预算/站点门禁全部通过；
     - L2 23 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe` SHA256 一致；
     - C11 全量与 L2 全量除已知沙箱 `git` 权限限制外全绿（`datatypes`、`compiler_pkg` 等重点确认）。

## 3. 验收标准

- [x] `compiler/src/codegen_i128.mtm` 已创建并登记入 `compiler/matum.toml`，依赖 DAG 严格无环（仅依赖 `diag`、`asm_buf`、`codegen_abi`）。
- [x] `codegen_x64.mtm` 行数实质下降（`11,712 → 11,566`，`-146` 行）。
- [x] `tests/compiler_pkg/test.py` 已更新为 23 模块自举清单。
- [x] L2 23 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe`（SHA256 `AECB688AAB2AAFA352359403D791922739140D9964985CF1AD5B49EA34300707`）已达成；C11 Release 全量 `59/60` 套件 `1120/1127`（`datatypes 49/49`、`compiler_pkg 41/41`）、L2 全量 `59/60` 套件 `860/867`（`datatypes 49/49`、`compiler_pkg 41/41`），两侧仅 `git 1/8` 失败（沙箱 `sh.exe` 权限限制）。
