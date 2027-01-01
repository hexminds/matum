---
id: TC-0319
title: CM-11 第三切片：从 codegen_x64.mtm 抽离 codegen_ctx.mtm（StructReg 与 CodegenCtx 底座）
status: Done
level: L2
created: 2026-12-31T19:55:00+08:00
owner: funnyddq
related: [TC-0263, TC-0311, TC-0318, CM-11]
---

# TC-0319 — CM-11 第三切片：抽离 `codegen_ctx.mtm`

## 1. 背景与目标

`TC-0318` 已完成 `CM-11` 第二切片（抽离 `codegen_abi.mtm` 与 `codegen_types.mtm`，`codegen_x64.mtm` 降至 15,825 行）。`SESSION-20261231-28` 已明确下一步前置：先将 `StructReg` 与 `CodegenCtx` 底座抽离为独立模块 `compiler/src/codegen_ctx.mtm`，解除后续拆出 `codegen_mono.mtm`（~2,250 行单态化 pass）的循环依赖。

## 2. 五要素设计方案

1. **改动点与白名单文件**
   - 新增：`compiler/src/codegen_ctx.mtm`
   - 修改：`compiler/matum.toml`、`compiler/src/codegen_x64.mtm`、`compiler/src/driver.mtm`（仅更新 6 处 `codegen_x64::StructReg` → `codegen_ctx::StructReg` 并 `use compiler::codegen_ctx;`）、`tests/compiler_pkg/test.py`（19 模块自举清单）、`docs/plan/compiler-maturity-plan.md`
   - 记录：`.ai/task-cards/TC-0319-cm11-extract-codegen-ctx.md`、`.ai/sessions/SESSION-20261231-29.md`、`gen_ai_index.py` 生成文件
2. **技术取向**
   - 将 `StructReg`、`CodegenCtx`、`struct_reg_init`、`sr_register_lib_mod`、`sr_mod_is_lib`、`struct_reg_free`、`sr_intern`、`sr_ensure_*_cap`（8 组并行池扩容）、`sr_eq`、`sr_register_import_alias`、`sr_register_import_edge` 迁入 `compiler/src/codegen_ctx.mtm`；
   - `codegen_ctx.mtm` 仅依赖 `diag`、`lexer`、`ast`、`asm_buf`，对 `codegen_x64.mtm` 零反向依赖，DAG 严格无环；
   - 导出辅助函数统一采用 `ctx_` 前缀，在 `codegen_x64.mtm` 保留同名薄转发函数，避免 `TC-0311` 同名自递归风险（`0xC00000FD`）；
   - `codegen_x64.mtm` 内将 `StructReg` / `CodegenCtx` 类型引用替换为 `codegen_ctx::StructReg` / `codegen_ctx::CodegenCtx`。
   - **零语义变化、零行为变化**。
3. **兼容性与影响面**
   - 公开 CLI、IR、汇编输出、诊断文案逐字节不变；
   - `driver.mtm` 仅 6 处类型注解改为 `codegen_ctx::StructReg`，原有函数调用继续走 `codegen_x64` 导出转发；
   - `compiler/` 从 18 模块增至 19 模块，同步更新 `tests/compiler_pkg/test.py`。
4. **被否决方案及理由**
   - *继续把 `StructReg` 与 `CodegenCtx` 留在 `codegen_x64.mtm` 并通过指针擦除（`pointer(byte)`）拆分 `mono_*`*：否决，会丧失全部字段类型检查并大幅增加维护成本与隐蔽 UB 风险。
   - *在 `codegen_ctx.mtm` 导出与 `codegen_x64.mtm` 薄转发同名的 `sr_*` / `struct_reg_*` 函数*：否决，会触发同名自递归栈溢出（`TC-0311` 教训）。
5. **验证方式与期望值来源**
   - 必跑 `python tools/verify.py --bootstrap`，期望：
     - 全部文档/版本/索引/预算/站点门禁通过；
     - L2 19 模块固定点 `l2_stage2.exe == l2_stage3.exe` SHA256 一致；
     - C11 全量与 L2 全量 `0 failed`（若沙箱 `git` 并发抖动按实测如实记录并单独复跑）。
   - 记录 `compiler/src/codegen_x64.mtm` 拆分前后精确行数对比。

## 3. 验收标准

- [x] `compiler/src/codegen_ctx.mtm` 已创建并登记入 `compiler/matum.toml`。
- [x] `codegen_x64.mtm` 与 `driver.mtm` 已复用 `codegen_ctx::StructReg` / `codegen_ctx::CodegenCtx`，无重复定义，`codegen_x64.mtm` 行数实质下降（`15,825 → 15,113`，`-712` 行）。
- [x] `tests/compiler_pkg/test.py` 已更新为 19 模块自举清单。
- [x] L2 19 模块固定点 `l2_stage2.exe == l2_stage3.exe`（SHA256 `15F4C8C86F76051AF60D29E30C65BFE7A4E9EF03A7CA871734BBE9DE23B36F0C`）已达成；`python tools/verify.py --bootstrap` 与 L2 全量复验结果已实测记录（仅 `git` 套件受当前宿主/沙箱 MSYS2 `sh.exe` `0xC0000022` 权限限制失败 `1/8`，其余 `59/60` 套件及 `compiler_pkg 41/41` 全绿）。
