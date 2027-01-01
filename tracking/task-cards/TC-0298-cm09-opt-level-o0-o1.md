---
id: TC-0298
title: CM-09 S1：新增 -O0 / -O1 优化档位开关（默认 -O0，-O1 承载 SSA 优化与线性扫描寄存器分配发射）
level: L2
status: Done
created: 2026-12-31T09:42:00+08:00
adr: ADR-0029
---

# TC-0298 — CM-09 S1：新增 `-O0` / `-O1` 优化档位开关

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-09**，先落地可稳定验证的 `-O0` / `-O1` CLI 档位开关（暂不切换默认行为，默认保持 `-O0`）：
- `-O0`（默认）：维持现有线性 IR 发射路径，零行为变化（若显式传入 `--ssa-codegen` 或 `--ssa-regalloc-codegen`，仍按实验开关生效）。
- `-O1`：开启完整 SSA 优化与线性扫描寄存器分配发射管线（`ssa_validate_program` → `ssa_optimize_program` 含叶子内联/常量折叠/边界检查消除/不可达块清理/DCE/死块参数消除 → `ssa_lower_to_ir_with_meta` 回填 → `x64_ssa.c` 寄存器分配发射，`incomplete` 函数自动回退线性 IR）。
- 非法 `-O*` 参数（如 `-O9`、`-Ofoo`）：立即报明确错误并返回非零退出码，不静默忽略。
- 不在本卡切换默认优化档位为 `-O1`（待全量测试套件在 `-O1` 下完成差分验证后由后续切片定案）。
- 不改动 L2 自举前端（`compiler/src/`）。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/main.c`：解析 `-O0` / `-O1`（非法 `-O*` 报错退出码 `1`）；在 `print_usage` 补全选项说明；当 `opt_level >= 1` 时同步开启 `ssa_codegen = 1` 与 `ssa_regalloc_codegen = 1`。
   - `tests/ir_ssa/test_opt_o1.mtm` & `tests/ir_ssa/test.py`：新增 `-O0` / `-O1` 端到端校验（正确性、`-O1` 确定性逐字节一致、`-O1` 对常量折叠/叶子内联的汇编缩减效果、`volatile` 屏障保留、非法 `-O9` 诊断退出码）。
   - `docs/plan/compiler-maturity-plan.md`：收口时记录 CM-09 S1 进展并 `+0.1` 升版。
2. **技术取向**：
   - 复用 `src/codegen.c` 既有 `g_ssa_codegen` + `g_ssa_regalloc_codegen` 组合路径，零重复逻辑、零新 IR/后端改动。
3. **兼容性与影响面**：
   - 默认 `-O0` 与改动前逐字节一致，对存量构建与测试零影响。
   - 仅 C11 前端 CLI 新增 `-O0` / `-O1`。
4. **被否决方案及理由**：
   - **否决直接把默认档位切为 `-O1`**：CM-07 尚余部分 `incomplete` 路径与完整跨套件 `-O1` 差分验证，一步切默认风险过高；先提供显式 `-O0`/`-O1` 开关并补齐回归，再评估切换默认。
5. **验证方式与期望值来源**：
   - `ir_ssa/test_opt_o1`：`-O0` 与 `-O1` 运行输出完全一致（含常量折叠、叶子内联、循环、浮点、边界检查与 `volatile` 读取）；`-O1` 连续两次 `-S` 汇编逐字节相同；`-O1` 中 `leaf_add_const` 被内联折叠（`call @leaf_add_const` 不再出现或 `matum_fn_folded_leaf` 指令数严格小于 `-O0`）。
   - `ir_ssa/test_opt_invalid`：`-O9` 返回非零退出码并含 `unknown optimization level`。
   - `python tools/format.py --check src/main.c` 与 `python tools/verify.py` 退出码 `0`。

## 3. 验收标准

- [x] `matumc` 支持 `-O0`（默认）与 `-O1`，非法 `-O*` 明确报错。
- [x] `tests/ir_ssa/test_opt_o1.mtm` 通过正确性、`volatile` 保留、优化效果与确定性校验；`-O9` 负例通过。
- [x] `python tools/format.py --check src/main.c` 与 `python tools/verify.py` 退出码 `0`（60 suites | 1127/1127 passed | 0 failed，`Total time: 116.13s`）。
