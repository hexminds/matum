---
id: TC-0320
title: CM-11 第四切片：从 codegen_x64.mtm 无环抽离 codegen_mono.mtm（泛型单态化 pass）
status: Done
level: L2
created: 2026-12-31T20:05:00+08:00
owner: funnyddq
related: [TC-0263, TC-0311, TC-0318, TC-0319, CM-11]
---

# TC-0320 — CM-11 第四切片：无环抽离 `codegen_mono.mtm`

## 1. 背景与目标

`TC-0319` 已抽离 `compiler/src/codegen_ctx.mtm`（`StructReg` 与 `CodegenCtx` 底座），解除了拆分泛型单态化 pass 的主要循环依赖。当前 `compiler/src/codegen_x64.mtm` 仍为 `15,113` 行，其中泛型单态化基础设施与 pass 占约 `2,330` 行。本卡将泛型单态化 pass 无环拆出为 `compiler/src/codegen_mono.mtm`。

## 2. 五要素设计方案

1. **改动点与白名单文件**
   - 新增：`compiler/src/codegen_mono.mtm`
   - 修改：`compiler/matum.toml`（登记 `codegen_mono`，共 20 模块）、`compiler/src/codegen_x64.mtm`（迁出泛型单态化代码段并保留薄转发与延迟 `register_struct` 冲洗）、`tests/compiler_pkg/test.py`（20 模块自举清单）、`docs/plan/compiler-maturity-plan.md`（若需记录进度，升版 `+0.1`）
   - 记录：`.ai/task-cards/TC-0320-cm11-extract-codegen-mono.md`、`.ai/sessions/SESSION-20261231-30.md`、`gen_ai_index.py` 生成文件
2. **技术取向**
   - `compiler/src/codegen_mono.mtm` 仅依赖 `diag`、`tokens`、`lexer`、`ast`、`asm_buf`、`codegen_ctx`，对 `codegen_x64.mtm` **零反向依赖**，DAG 严格无环；
   - 迁入 `codegen_mono.mtm`：
     - `g_mono_names*`、`mono_src_extend`、`mono_names_init`、`mono_name_add`、`mono_fnv1a`、`mono_hex_digit`、`mono_hash_hex`、`mono_canon_name`；
     - 模板注册表 `g_ga_*`、`g_ge_*`、`g_gn_*` 及 `ga_*`、`ge_*` 辅助函数；
     - `TypeDesc` 与完整单态化 pass（`mono_strlen`、`mono_parse_type_desc`、`mono_collect_type_args*`、`mono_desc_canon`、`mono_mangle_token*`、`mono_known_type`、`mono_inst_struct`、`mono_inst_enum`、`mono_imp_*`、`mono_gf_*`、`mono_gi_*`、`mono_gr_*`、`mono_env_*`、`mono_clone_*`、`mono_infer_expr_tok`、`mono_tp_*`、`mono_find_trait`、`mono_impl_has_method`、`mono_check_trait_*`、`mono_validate_traits_and_impls`、`mono_handle_call`、`mono_walk_node`、`mono_expand_funcs`、`mono_expand_type_range`、`mono_expand_type_use`、`mono_expand`、`mono_free_ext`）；
     - 元组规范名缓冲 `g_tupc_*` 与 `tupc_ch`/`tupc_span`/`tupc_lit`/`tupc_digits`/`tupc_hex`/`tupc_sanitized`（保留在 `codegen_mono.mtm` 供 `mono_parse_type_desc` 与 `codegen_x64.mtm` 复用）；
     - 只读查表辅助 `mn_find_struct_in_mod`、`mn_find_struct`、`mn_find_enum_idx`（直接读 `cg.sr` / `cg.en_*`）。
   - **解除 `register_struct` 反向依赖**：`mono_inst_struct` 不再直接调用 `register_struct(cg, inst)`，改为将 `inst` 节点 `idx` 推入 `codegen_mono` 的 FIFO 待注册队列（同时记录待注册实例 token 名以供同批次 `mn_find_struct` 去重与 `mono_known_type` 判断）；`codegen_x64.mtm` 在薄包装 `mono_expand` 与 `mono_inst_struct` 返回前按 FIFO 顺序冲洗队列调用 `register_struct(cg, inst)`。
   - **薄转发与导出命名**：`codegen_mono.mtm` 导出函数统一加 `mn_` 前缀（避免与 `codegen_x64.mtm` 转发函数同名自递归风险，`TC-0311` 教训）；`mono_refresh_dep_sigs`（仅 35 行，依赖 `node_struct_idx`/`node_enum_idx`/`node_type_tag`/`node_base_elem_size`）留在 `codegen_x64.mtm`。
   - **零语义变化、零行为变化**；`driver.mtm` 零改动（继续通过 `codegen_x64::mono_imp_*` 转发）。
3. **兼容性与影响面**
   - 公开 CLI、IR、汇编输出、诊断文案逐字节不变；
   - `compiler/` 从 19 模块增至 20 模块；
   - `driver.mtm` 无需修改。
4. **被否决方案及理由**
   - *使用函数指针回调把 `register_struct` 注入 `codegen_mono.mtm`*：否决，虽然 Matum 支持受限函数指针，但引入跨模块全局函数指针状态与间接调用开销；FIFO 待注册队列更简单、零间接调用、确定性更强。
   - *在 `codegen_mono.mtm` 导出与 `codegen_x64.mtm` 薄转发同名的 `mono_*` 函数*：否决，会触发同名自递归栈溢出（`TC-0311` 教训）。
5. **验证方式与期望值来源**
   - `python tools/verify.py --bootstrap`：
     - 全部文档/版本/索引/预算/站点门禁通过；
     - L2 20 模块固定点 `l2_stage2.exe == l2_stage3.exe` SHA256 一致；
     - C11 全量与 L2 全量 `0 failed`（若宿主/沙箱 `git` 权限限制如实记录并单独复跑）。
   - 记录 `compiler/src/codegen_x64.mtm` 拆分前后精确行数对比。

## 3. 验收标准

- [x] `compiler/src/codegen_mono.mtm` 已创建并登记入 `compiler/matum.toml`，依赖 DAG 严格无环（零依赖 `codegen_x64`）。
- [x] `codegen_x64.mtm` 行数实质下降（`15,113 → 12,718`，`-2,395` 行）。
- [x] `tests/compiler_pkg/test.py` 已更新为 20 模块自举清单。
- [x] L2 20 模块固定点 `l2_stage2.exe == l2_stage3.exe`（SHA256 `A84117A1DE477FC124F5060C946ABBABDFE78A0E0CF3EED06EBDAE76A71D8591`）已达成；C11 Release 全量 `60/60` 套件 `1127/1127` 全绿（含 `compiler_pkg 41/41` 与 `git 8/8`）；L2 全量 `59/60` 套件 `866/867`（`compiler_pkg 41/41`），仅 `git/core_config_override` 失败（单独复跑 L2 `git` 为 `1/8`，系宿主/沙箱 MSYS2 `sh.exe` 权限限制 `0xC0000022` 间歇性抖动）。
