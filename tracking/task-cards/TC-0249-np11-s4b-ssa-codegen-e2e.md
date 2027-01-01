---
card_id: TC-0249
title: NP-11 / ADR-0029 S4b：受控开关 --ssa-codegen（优化后 SSA 降级接入 x64_emit_program 端到端运行）
level: L3
status: Done
created: 2026-12-30T02:09:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0249 — NP-11 / ADR-0029 S4b：受控开关 --ssa-codegen（优化后 SSA 降级接入 x64_emit_program 端到端运行）

## 1. 目标与背景

承接 `TC-0248`（NP-11 S4a 元数据补全的 `ssa_lower_to_ir_with_meta()` 与 `--ssa-lower`），迈出从「观察器」到「真实代码生成」的第一步：
- 新增受控实验开关 **`--ssa-codegen`**（默认关闭，不改变现行默认代码生成路径）；
- 在开启 `--ssa-codegen` 时，对 `irgen_get_ssa()` 执行：
  1. `ssa_validate_program()` 校验；
  2. `ssa_optimize_program()` 优化（常量传播/折叠、叶子内联、分支折叠、不可达块清理、DCE）并复验；
  3. `ssa_lower_to_ir_with_meta(ssa, ir)` 降级；
  4. 将降级结果实际送入 `x64_emit_program()` 生成目标汇编、汇编链接并真实运行验证退出码与输出。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/codegen.h` / `src/codegen.c`：新增 `codegen_set_ssa_codegen(int enabled)`；在 `codegen_generate()` 中，当 `g_ssa_codegen` 为真时使用优化后 SSA 降级产出的 `IrProgram` 送入 `x64_emit_program()`（按需补齐 `x64_ir.c` 暴露出的 lowering 缺口）。
   - `src/main.c`：新增 `--ssa-codegen` CLI 开关。
   - `src/ir/ssa.c`（按实测结果最小修补）：修复端到端 `x64_emit_program()` 编译/运行暴露的 lowering 缺口（例如缺失 `IR_LOCAL_DECL` 或 `IR_CALL` 符号名等）。
   - `tests/ir_ssa/test_ssa_codegen.mtm` + `tests/ir_ssa/test.py`：新增端到端编译运行验证（或 `run` 型用例）断言 SSA 优化代码生成路径产出可执行文件并运行返回预期值。
   - `.ai/task-cards/TC-0249-*.md`、`.ai/sessions/SESSION-20261230-09.md`、`.ai/STATUS.md`。

2. **技术取向**
   - **默认零风险**：`--ssa-codegen` 默认关闭；开启时走完整 `SSA -> opt -> validate -> lower_with_meta -> x64_emit_program`。
   - **实证驱动**：直接用真实 `.mtm` 程序编出 `.exe` 运行校验，暴露什么缺口就精准补什么，不做猜测性重写。

3. **兼容性与影响面**
   - 默认编译路径、`--ssa*` 观察器输出、`compiler/src/` 固定点全部零影响。

4. **被否决方案及理由**
   - **否决**：直接把默认编译路径切到 SSA 路径。
     - **理由**：尚有预置模块复杂特性（如 sret、聚合局部量、全量 46 套件）未经 SSA 代码生成回归验证；受控开关 `--ssa-codegen` 先跑通闭环并定位剩余缺口更稳妥。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release`；
   - `.\build\release\matumc.exe --ssa-codegen -o <tmp.exe> tests\ir_ssa\test_ssa_codegen.mtm && <tmp.exe>` 实测退出码与预期一致；
   - `python tools/test.py -c ir_ssa` 全绿；
   - `python tools/gen_ai_index.py && python tools/verify.py --gates-only` → `VERIFY OK（gates-only）`。

## 3. 验收标准

- [x] `--ssa-codegen` CLI 开关可用，默认编译路径零变化；
- [x] `tests/ir_ssa/test_ssa_codegen.mtm` 经 `--ssa-codegen` 端到端编译、链接并运行返回预期结果（`EXIT=42`）；
- [x] `tests/ir_ssa` 全绿（**22/22 PASS**），`compiler/src/` 零改动。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案。
- 2026-12-30：实现 `--ssa-codegen` 并完成首次端到端 SSA 优化代码生成运行验证，期间暴露并修复/守卫两处真实问题：
  1. `src/ir/ssa.c`：`matum_L%d` 在汇编层为全程序唯一标签空间，改为跨函数单调递增 `next_global_label` 消除 `SY001 duplicate symbol 'matum_L0'`。
  2. `src/codegen.c`：新增 `codegen_splice_ssa_funcs()` 按函数安全替换（swap 所有权、平移 `label_bias`），避开预置库重载函数同名冲突，并守卫非 void 函数的空 `IR_RET`（暴露 `irgen.c` 尚未双发射 `IRV_GLOBAL` 全局变量读取）。
- 2026-12-30：验证证据：
  - `python tools/build.py -c release`：通过（`0s` 增量编译）。
  - `.\build\release\matumc.exe --ssa-codegen -o build\tmp_ssa_codegen.exe tests\ir_ssa\test_ssa_codegen.mtm` → `COMPILE_EXIT=0`、`RUN_EXIT=42`。
  - `python tools/test.py -c ir_ssa`：**22/22 PASS（`6.1s`）**。
