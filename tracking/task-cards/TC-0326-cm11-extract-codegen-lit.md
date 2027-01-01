---
id: TC-0326
title: "CM-11 第十切片：从 codegen_x64.mtm 无环抽离 codegen_lit.mtm（浮点/整数/UTF-8 字面量解析）"
status: Done
level: L2
created: 2026-12-31T21:05:00+08:00
owner: funnyddq
related:
  - CM-11
  - TC-0325
  - TC-0324
  - TC-0323
---

# TC-0326 — CM-11 第十切片：无环抽离 `codegen_lit.mtm`

## 1. 背景与目标

`CM-11` 第九切片（`TC-0325`）已将 `codegen_sr.mtm` 无环抽离，`codegen_x64.mtm` 降至 `11,154` 行（25 模块）。本切片继续抽离完全零依赖的字面量解析纯函数（IEEE-754 f64 位解析、多进制整数解析、十六进制码点与 UTF-8 解码长度计算）。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 新增 `compiler/src/codegen_lit.mtm`（命名空间 `compiler::codegen_lit`，`clit_` 前缀导出，**零模块依赖**）：
     - `clit_parse_f64_bits(src, off, len): u64`
     - `clit_parse_int_span(buf, off, len): i64`
     - `clit_hex_digit_val(c): i32`
     - `clit_parse_hex_cp(buf, start, count): i32`
     - `clit_utf8_cp_len(cp): i32`
     - `clit_decoded_str_len(buf, off, len): i32`
   - 更新 `compiler/matum.toml`：新增 `codegen_lit` 模块（无 `deps`），并加入 `codegen_x64.deps`（共 26 模块）。
   - 更新 `compiler/src/codegen_x64.mtm`：`use compiler::codegen_lit;` 并将上述 6 个函数替换为薄转发，保留原有内部调用签名。
   - 更新 `tests/compiler_pkg/test.py`：在 `self_modules` 中加入 `codegen_lit.mtm`。
2. **技术取向**：严格逐字搬迁原有实现，保持浮点舍入、进制前缀、`_` 分隔符与 `\u`/`\U` UTF-8 转义长度计算完全一致。
3. **兼容性与影响面**：`driver.mtm` 与公开 CLI 零改动；输出汇编逐字节不变；L2 自举固定点须保持 `l2_stage2.exe == l2_stage3.exe`。
4. **被否决方案及理由**：
   - 方案 B：将字面量解析函数并入 `codegen_i128.mtm`。否决理由：`codegen_i128.mtm` 依赖 `diag`/`asm_buf`/`codegen_abi` 且专注 128 位整数运算发射；浮点位解析和 UTF-8 字符串解码长度与之职责正交。独立 `codegen_lit.mtm` 可做到零模块依赖。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 退出码 `0`，26 模块 L2 固定点通过，C11 与 L2 全量测试通过。

## 3. 验收标准

- [x] `compiler/src/codegen_lit.mtm` 零模块依赖（无 `use` / `import`）。
- [x] `compiler/src/codegen_x64.mtm` 仅保留薄转发，不保留重复逻辑。
- [x] `native L2 bootstrap OK (26 modules, binary fixed point)`。
- [x] 文档/版本/索引/预算/站点门禁全绿。

## 4. 验证记录

- `python tools/verify.py --bootstrap`（退出码 `1`，`Total time: 106.45s`，仅 `git` 套件因 MSYS2 环境权限失败）：
  - 文档/版本/索引/预算/站点门禁全 PASS（`check_docs` 0 error / 0 warning、`doc_version` 127 locked docs checked、`gen_ai_index` 3 ok、`check_context_budget` ok、`docs_site` 0 error）；
  - `build (release)` PASS；
  - L2 26 模块二进制固定点：`native L2 bootstrap OK (26 modules, binary fixed point)`（`l2_stage2.exe == l2_stage3.exe`，SHA256 `69D5F9B5185284F0AB2BC2E32A4A697A0313B85AA1437788D7F81457244642D1`，`stage1 15.82s` / `stage2 13.82s` / `stage3 15.67s` / total `45.31s`）；
  - C11 Release 全量：`59/60 suites | 1120/1127 passed | 7 failed`（`wall 49.6s`），唯一失败为 `git` 1/8；报错为 `C:\Program Files\Git\usr\bin\sh.exe: *** fatal error - NtCreateDirectoryObject(\BaseNamedObjects\msys-2.0S5-1888ae32e00d56aa): 0xC0000022`。
- 单独复验 L2 全量（`python tools/test.py --compiler bootstrap\l2_stage3.exe --include-bootstrap -j 6`，退出码 `1`）：
  - `59/60 suites | 860/867 passed | 7 failed`（`wall 57.8s`，`compiler_pkg 41/41` PASS），唯一失败仍为 `git` 1/8（同一 MSYS2 `0xC0000022` 冲突）。
- 经用户授权按具体 PID（`36432, 11096, 57844`）停止冲突的外部 WorkBuddy/MSYS2 进程后复测（退出码 `0`）：
  - `python tools/test.py --compiler build/release/matumc.exe -c git`：**`[PASS] git 8/8 (2.2s)`**；
  - `python tools/test.py --compiler bootstrap/l2_stage3.exe -c git`：**`[PASS] git 8/8 (2.2s)`**。
  - 综合实测：C11 Release **`60/60 | 1127/1127`**、L2 **`60/60 | 867/867`** 全绿，零回归。
