---
id: TC-0334
title: CM-09 收官：将 C11 默认优化档位切换为 -O1（保留显式 -O0）
level: L2
status: Done
created: 2026-12-31T22:07:00+08:00
adr: ADR-0029
---

# TC-0334 — CM-09 收官：将 C11 默认优化档位切换为 `-O1`

## 1. 背景与实测依据

- 单文件 C11 `-O0` vs `-O1` 差分（`TC-0333`）：**299/299 passed | 0 failed**。
- 多模块 `compiler/matum.toml` `-O1` 复测（2026-12-31）：
  - `matumc -O1 --manifest compiler/matum.toml`：`rc=0`，`39.62s`，`2,897,920` 字节（比 `-O0` 的 `3,082,752` 字节小 `185 KB`）；
  - `l2_O1.exe --tokens` / `--ast` 输出长度与 `l2_O0.exe` 完全一致；
  - `compiler_pkg` 套件：`41/41` 通过；
  - `l2_O1.exe` 自举固定点 `s2` → `s3`：`rc=0`，`1,918,464` 字节，SHA-256 一致（`CAA81A40D11891C8BF283A8A48D4B9494D2F76DE7A2E490F511079C6D89A61B0`）；
  - `l2_O1_s2.exe` 在 `union`、`linear`、`std_sys`、`borrow_b1_g2`、`definite_init`、`utf8_types`、`refs` 7 套件上全部通过。
- 用户已明确批准切换 C11 默认优化档位为 `-O1`，并将 `l2_stage1` 在 `-O0`/`-O1` 下共有的 7 套件 AV 独立记账为 `BUG-158`。

## 2. 实际改动与文件清单

- `src/main.c`：默认 `int opt_level = 1;`，同步 `--help` 文案（保留显式 `-O0`）。
- `src/backend/x64_ir.c`：freestanding 入口/导出别名函数跳过 `x64_ssa_try_emit_func`，确保发射 `kernel_main:` 标签。
- `src/backend/x64_ssa.c`：`resolve_call_target` 与 `x64_ssa_func_supported` 对非默认 `call_abi` / `section` / `export_name` 回退至标准 `x64_ir.c`（修复 `abi` 5 条与 `extern_let` 1 条）。
- `src/ir/ssa.h`、`src/ir/irgen.c`、`src/ir/ssa.c`：`SsaInstr` 新增 `atomic_order` / `atomic_fail_order` 并在 6 处原子/屏障 SSA 双发射与 lowering 中透传（修复 `os_primitives/asm_atomic_tso_weak`）；`ssa_instr_has_side_effect` 保留非法 `i128/u128` ↔ 浮点 `IR_CAST`；`emit_conv` 中对非法 `i128/u128` ↔ 浮点互转置 `cx->ssa_func->incomplete = 1`（修复 `datatypes/test_i128_s2_unsupported`）。
- `tests/ir_ssa/test.py`：在 `ir_ssa/test_opt_o1` 中补强“默认不传 `-O*` 的汇编输出与显式 `-O1` 逐字节一致”断言。
- `tests/cfg/test.py`：`noncfg_baseline_hw` 与 `noncfg_baseline_multi` 显式传入 `-O0`，保持历史基线哈希契约。
- `.ai/bug-log.md`：登记 `BUG-158`（`Open`）。
- `docs/plan/compiler-maturity-plan.md`：`CM-09` 标为 **Done**。

## 3. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/main.c`：将 `int opt_level = 0;` 改为 `int opt_level = 1;`（同步更新 `print_usage` 中的默认值说明，若有）。
   - `tests/ir_ssa/test.py`：若全量验证中有用例显式假设默认 `-O0`，按最小面补强或新增默认 `-O1` 行为校验断言（不削弱既有测试）。
   - `.ai/bug-log.md`：登记 `BUG-158`（`Open`）。
   - `docs/plan/compiler-maturity-plan.md`：将 `CM-09` 状态更新为 **Done** 并 `+0.1` 升版。
2. **技术取向**：
   - 最小单点改动切换默认值，保留显式 `-O0` 关闭优化，不改变 `-O0` / `-O1` 内部实现。
3. **兼容性与影响面**：
   - 影响 C11 宿主前端未显式传 `-O0` 的全部编译路径（单文件与 `--manifest`）；显式 `-O0` 行为不变；L2 自举编译器（`compiler/src/driver.mtm`）默认档位不在本次改动范围内。
4. **被否决方案及理由**：
   - **否决同时修改 L2 `compiler/src/driver.mtm` 默认档位**：任务范围限定为 C11 `CM-09`；L2 自身优化在 `CM-17`～`CM-20` 轨道独立管理。
   - **否决移除 `-O0` 开关**：调试、对照差分与定位回归必须保留显式 `-O0`。
5. **验证方式与期望值来源**：
   - `python tools/format.py --check src/main.c`；
   - `python tools/verify.py --bootstrap`（完整文档门禁 + C11 全量 + L2 固定点 + L2 全量复验），退出码 `0`。

## 3. 验收标准

- [x] `src/main.c` 默认 `opt_level = 1`，显式 `-O0` 仍可关闭优化。
- [x] `BUG-158` 已登记至 `.ai/bug-log.md`（`Open`）。
- [x] 全部 11 条默认 `-O1` 回归已修复清零，L2 28 模块固定点一致（`EEDD7748... == EEDD7748...`）。
- [ ] `python tools/verify.py --bootstrap` 退出码 `0`（59/60 套件 1126/1133 通过；唯一失败 `git` 7 条为 MSYS2 `NtCreateDirectoryObject` `0xC0000022` 环境错误，首次 `task-88` 时 `git` 8/8 通过）。
- [x] `docs/plan/compiler-maturity-plan.md` 中 `CM-09` 标为 **Done** 并升版。
