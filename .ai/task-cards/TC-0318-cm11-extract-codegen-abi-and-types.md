---
id: TC-0318
title: CM-11 第二切片：从 codegen_x64.mtm 抽离 codegen_abi.mtm 与 codegen_types.mtm
status: Done
level: L2
created: 2026-12-31T19:35:00+08:00
owner: funnyddq
related: [TC-0263, TC-0311, CM-11]
---

# TC-0318 — CM-11 第二切片：抽离 `codegen_abi.mtm` 与 `codegen_types.mtm`

## 1. 背景与目标

`TC-0311` 已完成 `CM-11` 第一切片（抽离 `asm_buf.mtm` 与 `codegen_target.mtm`，`codegen_x64.mtm` 18,356→15,972 行，后经小幅功能合入现为 16,004 行）。按 `docs/plan/compiler-maturity-plan.md` 中 `CM-11` 目标，本卡继续抽离两个无反向依赖的纯基础模块：

1. `compiler/src/codegen_abi.mtm`：目标默认 ABI 配置与查询、SysV 寄存器名映射、`ab_int` 整数文本输出、Win64 `push_live_rax`/`push_live_rdx` 16 字节相位压栈辅助；
2. `compiler/src/codegen_types.mtm`：类型标签常量 `TY_*`、聚合身份编码 `AGG_*`、标量/整数/浮点/宽度谓词、`match_tag_is_scalar`、`tup_name_is_tuple` 以及 `volatile`/`atomic`/`linear` 内建名分类器。

## 2. 五要素设计方案

1. **改动点与白名单文件**
   - 新增：`compiler/src/codegen_abi.mtm`、`compiler/src/codegen_types.mtm`
   - 修改：`compiler/matum.toml`、`compiler/src/codegen_x64.mtm`、`tests/compiler_pkg/test.py`、`docs/plan/compiler-maturity-plan.md`
   - 记录：`.ai/task-cards/TC-0318-cm11-extract-codegen-abi-and-types.md`、`.ai/sessions/SESSION-20261231-28.md`、`gen_ai_index.py` 生成文件
2. **技术取向**
   - 保持 `codegen_x64.mtm` 局部薄转发函数（或直接以不同命名导出避免 `TC-0311` 同名自递归风险），**零语义变化、零行为变化**；
   - `codegen_abi.mtm` 仅依赖 `ast` 与 `asm_buf`；`codegen_types.mtm` 仅依赖 `tokens`；二者对 `codegen_x64.mtm` 零反向依赖，DAG 严格无环；
   - `abi_is_nondefault` 接收 `darwin_x64: i32` 参数（而非直接跨模块读取 `g_darwin_x64` 全局变量），保持 L2 跨模块无 `public let` 的既有约束。
3. **兼容性与影响面**
   - 公开 CLI、IR、汇编输出、诊断文案均**逐字节不变**；
   - `driver.mtm` 无需改动（`set_default_abi`/`get_default_abi` 仍由 `codegen_x64` 导出并转发至 `codegen_abi`）；
   - `compiler/` 从 16 模块增至 18 模块，`tests/compiler_pkg/test.py` 需同步列出新模块或确认自动发现清单。
4. **被否决方案及理由**
   - *本卡直接强拆 `mono_*` 单态化 pass*：否决，因 `mono_*` 当前在 53 处直接依赖 `CodegenCtx` 与 `StructReg`（定义在 `codegen_x64.mtm`），直接拆分会制造循环依赖；应先抽离纯基础模块与 `StructReg`/`CodegenCtx` 底座再独立拆分 `mono_*`。
   - *在 `codegen_abi.mtm` 中导出 `ab_int` / `abi_effective` 等与 `codegen_x64.mtm` 薄转发同名的符号*：否决，会重现 `TC-0311` 踩过的同名自递归栈溢出（`0xC00000FD`）；统一使用 `abi_cfg_*` / `cty_*` 前缀或直接以无转发方式调用。
5. **验证方式与期望值来源**
   - 必跑 `python tools/verify.py --bootstrap`，期望：
     - 全部文档/版本/索引/预算/站点门禁通过；
     - L2 18 模块固定点 `l2_stage2.exe == l2_stage3.exe` SHA256 一致；
     - C11 全量与 L2 全量 `0 failed`，退出码 `0`。
   - 记录 `compiler/src/codegen_x64.mtm` 拆分前后精确行数对比。

## 3. 验收标准

- [x] `compiler/src/codegen_abi.mtm` 与 `compiler/src/codegen_types.mtm` 已创建并登记入 `compiler/matum.toml`。
- [x] `codegen_x64.mtm` 已改为复用上述两个模块，行数实质下降（`16,004 → 15,825`）且无重复定义。
- [x] L2 18 模块固定点 `l2_stage2.exe == l2_stage3.exe`（SHA256 `E46F92190F76DAA06BA04B592597D98EF345058EDAFEE38C4FA66475B62D48A9`）已达成。
- [x] 同步发现并修复真实存量缺陷 **BUG-154**（`src/lib/sys_win.mtm:719-720` 的 `wcmd` 从 `u16[2048]` 扩至 `u16[4096]`）。
