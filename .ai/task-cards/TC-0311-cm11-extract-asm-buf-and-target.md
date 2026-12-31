---
id: TC-0311
title: CM-11 第一切片：从 codegen_x64.mtm 抽离 asm_buf.mtm 与 codegen_target.mtm
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T17:40:00+08:00
related: [TC-0263, CM-11]
---

# TC-0311 — CM-11 第一切片：抽离 `asm_buf.mtm` 与 `codegen_target.mtm`

## 1. 背景与目标

`compiler/src/codegen_x64.mtm` 当前为 **18,356 行（824 KB）**，同时承载了汇编文本缓冲、目标平台转换器（Linux / Darwin MASM→Tatum 转换与 Win64 兼容垫片）、单态化、结构体/函数注册表与 x64 代码发射。按 `docs/plan/compiler-maturity-plan.md` 中 **CM-11**（无前置依赖，且是 `CM-18`/`CM-19`/`CM-20` 的前置）的要求，延续 `TC-0263`（抽离 `sema_mem.mtm`）的既有模式，先以零风险、纯结构重构的方式拆出两块完全无反向依赖的模块：

1. `compiler/src/asm_buf.mtm`（约 70 行）：公开 `AsmBuf`、`asm_buf_init`、`asm_buf_free`、`ab_reserve`、`ab_ch`、`ab_str`、`ab_span`，供 `codegen_target`、`codegen_x64`、`driver` 及后续 `CM-18` 窥孔发射模块共享。
2. `compiler/src/codegen_target.mtm`（约 2,330 行）：迁入 `is_linux_shim_sym`、`emit_linux_win64_shims`、`line_starts_with`、`line_ends_with`、`find_sub_in_line`、`emit_line_strip_ptr`、`convert_masm_to_linux`、`is_darwin_shim_sym`、`emit_darwin_win64_shims`、`convert_masm_to_darwin`。

> **范围红线**：纯结构重构，不改变任何语言语义、诊断文案或目标汇编字节输出；不改 C11 前端（`src/`）；不顺手修改转换逻辑或优化代码。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单

- 新增 `compiler/src/asm_buf.mtm`（`namespace compiler::asm_buf;`），仅依赖 `stdio` 与 `malloc`/`realloc`/`free` extern。
- 新增 `compiler/src/codegen_target.mtm`（`namespace compiler::codegen_target;`），仅依赖 `stdio`、`tokens`、`asm_buf`。
- 修改 `compiler/src/codegen_x64.mtm`：
  - 新增 `use compiler::asm_buf;` 与 `use compiler::codegen_target;`；
  - 移除原 `AsmBuf` 定义、`asm_buf_init`/`asm_buf_free`/`ab_*` 实现（保留 4 个私有单行转发 `ab_reserve`/`ab_ch`/`ab_str`/`ab_span`，避免大面积改动 1,500+ 行调用点）；
  - 将类型与生命周期调用 `AsmBuf` → `asm_buf::AsmBuf`、`asm_buf_init`/`asm_buf_free` → `asm_buf::asm_buf_init`/`asm_buf::asm_buf_free`；
  - 移除原 `L14897–L17226` 目标转换与 Win64 垫片实现，2 处调用点改为 `codegen_target::convert_masm_to_darwin` 与 `codegen_target::convert_masm_to_linux`。
- 修改 `compiler/src/driver.mtm`：
  - 新增 `use compiler::asm_buf;`；
  - 将 7 处 `codegen_x64::AsmBuf` / `asm_buf_init` / `asm_buf_free` 更新为 `asm_buf::*`。
- 修改 `compiler/matum.toml`：
  - 注册 `[[module]] name = "asm_buf"` 与 `[[module]] name = "codegen_target"`；
  - 在 `codegen_x64` 与 `driver` 的 `deps` 中补齐对应依赖。
- 修改 `tests/compiler_pkg/test.py`：
  - 在 `self_modules` 中（`codegen_x64.mtm` 之前）加入 `asm_buf.mtm` 与 `codegen_target.mtm`。

### 2.2 技术取向

- 严格保持单向无环依赖（I-01）：
  `tokens` ← `codegen_target` → `asm_buf`；`codegen_x64` → `{asm_buf, codegen_target, sema_mem, ...}`；`driver` → `{asm_buf, codegen_x64, ...}`。
- 在 `codegen_x64.mtm` 保留 `ab_reserve`/`ab_ch`/`ab_str`/`ab_span` 4 个私有薄转发函数，控制 diff 最小化且不影响后续 `CM-18` 逐步直接迁移。

### 2.3 兼容性与影响面

- L2 自举模块数由 12 增至 14（`tools/bootstrap.py` 已按 `compiler/matum.toml` 动态统计，无需改动）。
- `codegen_x64.mtm` 体积由 18,356 行降至约 15,960 行（减少约 2,400 行，约 13%）。
- 对用户程序、命令行接口、汇编输出与 C11 前端零行为变化。

### 2.4 被否决方案及理由

- **否决方案 1：将 `ab_*` 原样复制一份进 `codegen_target.mtm`。**
  理由：会造成双份 `AsmBuf` 缓冲实现与类型名割裂，违背单一事实源，且未来 `CM-18` 窥孔发射模块仍需共享 `AsmBuf`。
- **否决方案 2：将 `codegen_target.mtm` 依赖 `codegen_x64.mtm`。**
  理由：会形成 `codegen_x64 ↔ codegen_target` 循环依赖，违反单向管线与多模块 DAG 校验。
- **否决方案 3：在本卡一次性把 `mono_*` 与 `StructReg` 也全部拆出。**
  理由：`mono_*` 与 `StructReg` 对 `CodegenCtx` 耦合更深，应作为 `CM-11` 后续独立切片推进，以保持单卡可回滚与固定点验证清晰。

### 2.5 验证方式与期望值来源

- `python tools/verify.py --bootstrap` 退出码 `0`：
  - 文档/索引/预算/站点门禁通过；
  - C11 全量测试（含 `compiler_pkg`）0 Failed；
  - L2 14 模块二进制固定点一致（`l2_stage2.exe == l2_stage3.exe`）；
  - L2 全量测试（含 `compiler_pkg`）0 Failed。

## 3. 验收标准

- [x] `compiler/src/asm_buf.mtm` 与 `compiler/src/codegen_target.mtm` 独立编译并通过 `compiler/matum.toml` DAG 校验，无循环依赖；
- [x] `compiler/src/codegen_x64.mtm` 不再包含 `AsmBuf` 结构体定义与 Linux/Darwin 目标转换/Win64 垫片实现；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`。

## 4. 实施与验证记录

- **执行变动**：
  - 新增 `compiler/src/asm_buf.mtm`（69 行，公开 `AsmBuf`、`asm_buf_init`、`asm_buf_free`、`buf_reserve`、`buf_ch`、`buf_str`、`buf_span`）；注：为规避 L2 自举前端在 `codegen_x64.mtm` 局部转发包装名与被调模块同名时的自递归栈溢出（`0xC00000FD`），`asm_buf.mtm` 公开缓冲写入函数命名为 `buf_reserve`/`buf_ch`/`buf_str`/`buf_span`。
  - 新增 `compiler/src/codegen_target.mtm`（2,337 行，迁入 Linux/Darwin MASM→Tatum 转换器与 Win64 兼容垫片，公开 `convert_masm_to_linux`/`convert_masm_to_darwin`）。
  - `compiler/src/codegen_x64.mtm`：18,356 → 15,972 行（减少 2,384 行，约 13%）。
  - 同步更新 `compiler/matum.toml`、`compiler/src/driver.mtm`、`tests/compiler_pkg/test.py`。
- **实测验证（`python tools/verify.py --bootstrap`，退出码 `0`，总耗时 `183.39s`）**：
  - L2 15 模块二进制固定点：`l2_stage2.exe == l2_stage3.exe`（SHA256: `090EC025CB868B0981C105F5CDF36AF88487021F213435EE91A3175335B67479`）
  - `test (release)`：`60 suites | 1121/1121 passed | 0 failed`（含 `compiler_pkg 35/35`）
  - `test (L2)`：`60 suites | 861/861 passed | 0 failed`（含 `compiler_pkg 35/35`）
