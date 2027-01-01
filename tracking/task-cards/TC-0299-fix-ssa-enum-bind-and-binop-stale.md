---
id: TC-0299
title: CM-09 S2：修复无负载枚举局部变量未绑定 SSA 及 lower_binop 未双发射时残留 ssa_last 缺陷
level: L2
status: Done
created: 2026-12-31T09:53:00+08:00
adr: ADR-0029
---

# TC-0299 — 修复无负载枚举 SSA 绑定与 `lower_binop` 残留 `cx->ssa_last`

## 1. 现象与根因

在 26 个语言套件（204 个独立 `.mtm` 程序）的 `-O0` vs `-O1` 差分验证中捕获 1 处真实错误码回归：
- `datatypes/test_enum2.mtm`：`-O0` 返回 `1113`，`-O1` 返回 `1112`。

根因定位到 `src/ir/irgen.c` 两处：
1. `lower_var_decl`（`AST_ENUM_VARIANT` 分支，`L6218`）：`let c: Color = Color::RED;` 对无负载枚举局部变量只发射线性 `IR_STORE`，未调用 `ssa_bind_local` 绑定 SSA 值（带负载枚举亦未置 `incomplete = 1`）。
2. `lower_binop`（浮点路径 `L3626` 与整数/枚举路径 `L3664`）：当操作数 `ssa_a`/`ssa_b` 无效导致未发射 SSA `IR_BINOP` 时，缺少 `else if (cx->ssa_on)` 清理逻辑，使 `cx->ssa_last` 残留右操作数 `ssa_b`（`Color::RED` 的值 `0`），进而令 `if (c == Color::RED)` 生成 `br RED` 并被常量折叠为恒假分支。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：
     - `lower_var_decl` 的 `AST_ENUM_VARIANT` 分支：无负载枚举调用 `ssa_bind_local` 绑定 `tag` 常量；带负载枚举置 `cx->ssa_func->incomplete = 1`。
     - `lower_binop` 浮点与整数/枚举路径：补齐 `else if (cx->ssa_on)` 分支，清空 `cx->ssa_last = ssa_invalid()` 并置 `cx->ssa_func->incomplete = 1`。
   - `tests/ir_ssa/test.py`：新增 `ir_ssa/test_opt_o1_enum` 回归断言（`-O1` 运行 `tests/datatypes/test_enum2.mtm` 返回 `1113` 且 `--ssa-opt` 折叠正确）。
2. **技术取向**：
   - 最小根因修复，零新 IR 指令、零新运行时 helper。
3. **兼容性与影响面**：
   - 仅影响 C11 前端 SSA 双发射与 `-O1` / `--ssa-codegen` / `--ssa-regalloc-codegen`；默认 `-O0` 零影响。
4. **被否决方案及理由**：
   - **否决只修 `lower_var_decl` 不补 `lower_binop` 防御 `else`**：若其他非标量/未绑定操作数进入 `lower_binop`，残留 `cx->ssa_last` 会再次引发静默错算，必须双处同时封口。
5. **验证方式与期望值来源**：
   - `datatypes/test_enum2.mtm` 在 `-O0` 与 `-O1` 下均返回 `1113`；
   - 26 套件 `-O0` vs `-O1` 差分脚本 `passed=204, failed=0`；
   - `python tools/verify.py` 退出码 `0`。

## 3. 验收标准

- [x] `datatypes/test_enum2.mtm` 在 `-O1` 下返回 `1113`。
- [x] 26 套件 `-O0` vs `-O1` 差分验证 0 failed（`passed=204, failed=0, skipped=203`）。
- [x] `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 退出码 `0`（60 suites | 1128/1128 passed | 0 failed，`Total time: 105.76s`）。
