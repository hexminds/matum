---
card_id: TC-0263
title: 将 L2 compiler/src/codegen_x64.mtm 中的内存安全静态分析 pass 抽离为独立模块 compiler/src/sema_mem.mtm
status: Done
level: L2
owner: funnyddq
created: 2026-12-30T06:02:00+08:00
---

# TC-0263 抽离 L2 内存安全静态分析模块 `compiler/src/sema_mem.mtm`

## 1. 任务目标

按 `docs/plan/memory-model-plan.md` §3.2 暗礁 1 建议，在 **M3（XOR 独占 + B1/V1/R1 + G1～G3）** 开工前，将 `compiler/src/codegen_x64.mtm` 中约 990 行纯前端内存安全静态分析 pass（`check_local_escape`、`check_linear_decls`、`check_definite_init` 及其全部 `esc_*` / `lin_*` / `di_*` 私有辅助函数与 `EscapeCtx` / `DiCtx` 结构）抽离为独立模块 `compiler/src/sema_mem.mtm`，解除静态语义分析与 x64 发射代码的文件级耦合，保持行为与诊断文案 100% 等价。

> **范围红线**：纯结构重构，不改变任何语言语义、诊断文案或目标代码行为；不改 C11 前端（`src/`）；不提前实施 M3 规则；不碰 `docs/` 中无关文档。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 新增 `compiler/src/sema_mem.mtm`（`namespace compiler::sema_mem;`），依赖 `diag`、`tokens`、`lexer`、`ast`（不反向依赖 `codegen_x64`）：
     - 公开上下文 `public struct SemaCtx { src, tl, pool, prog_idx, sr_names, sr_st_offs, sr_st_lens, sr_st_count }`；
     - 迁入 `EscapeCtx`、`DiCtx`、`esc_*`、`lin_*`、`di_*` 全部实现与局部零堆诊断缓冲 `sm_mb_*`（固定 `byte[512]`）；
     - 公开三个入口：`check_local_escape(sc, fn_idx)`、`check_linear_decls(sc, prog)`、`check_definite_init(sc, fn_idx)`。
   - 修改 `compiler/src/codegen_x64.mtm`：
     - 新增 `use compiler::sema_mem;`；
     - 移除原 9287–10275 行内存安全静态分析代码；
     - 在原 2 处调用点（`emit_func` 与 `emit_unit_mod`）构造轻量 `SemaCtx` 并转发至 `sema_mem::check_*`。
   - 修改 `compiler/matum.toml`：
     - 注册 `[[module]] name = "sema_mem"`（`deps = ["diag", "tokens", "lexer", "ast"]`，`sources = ["src/sema_mem.mtm"]`）；
     - 在 `codegen_x64` 与 `driver` 的 `deps` 中加入 `"sema_mem"`。
   - 修改 `tools/bootstrap.py` 与 `tests/compiler_pkg/test.py`：
     - `tools/bootstrap.py` 中 L2 模块数文案由 `12` 改为按 `compiler/matum.toml` 动态统计（当前 `13`）；
     - `tests/compiler_pkg/test.py` 中 `self_modules` 列表加入 `compiler/src/sema_mem.mtm`（位于 `codegen_x64.mtm` 之前）。
2. **技术取向**：
   - 保持 `codegen_x64 → sema_mem` 单向无环依赖（I-01）；
   - 通过 `SemaCtx` 传递 `sr_names`/`sr_st_offs`/`sr_st_lens`/`sr_st_count` 只读视图，使 `is_agg` 判定在无模块循环的前提下兼容本地与跨模块导入结构体；
   - 诊断字符串拼接改为模块私有固定栈缓冲 `byte[512]`，消除对 `codegen_x64::AsmBuf` 的依赖与多余堆分配。
3. **兼容性与影响面**：
   - 仅影响 L2 自举编译器内部模块划分（12 → 13 模块）；
   - 对用户程序语义、诊断文案、汇编输出与 C11 前端零行为变化。
4. **被否决方案及理由**：
   - **让 `sema_mem` 直接 `use compiler::codegen_x64;` 访问 `CodegenCtx`**：会形成 `codegen_x64 ↔ sema_mem` 循环依赖，违反单向管线与多模块 DAG 校验；
   - **把 `check_*` 全部搬进 `main.mtm`**：会让 `driver` 承担语义分析职责且无法复用 `emit_func` 的逐函数调用时机，违背模块职责边界。
5. **验证方式与期望值来源**：
   - 既有全部测试套件（含 `tests/refs/`、`tests/definite_init/`、`tests/errdefer/`、`tests/linear/`、`tests/compiler_pkg/`）零改动全绿；
   - `python tools/verify.py --bootstrap` 退出码 `0`（含文档/协作门禁、C11 全量、L2 13 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe`、L2 全量 0 Failed）。

## 3. 验收标准

- [x] `compiler/src/sema_mem.mtm` 独立编译并通过 `compiler/matum.toml` DAG 校验，无循环依赖；
- [x] `compiler/src/codegen_x64.mtm` 不再包含 `EscapeCtx`、`DiCtx`、`esc_*`、`lin_*`、`di_*` 定义，体积缩减 990 行（17058 → 16091 行）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（L2 13 模块固定点 `89BE6565AA4363CB0AFFC5D6FE9F7C89A1C999AC6C36D0EF5140E51B86AF538A` 一致、C11 957/957 与 L2 730/730 0 Failed）。
