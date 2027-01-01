---
card_id: TC-0250
title: NP-11 / ADR-0029 S4c：补齐 IRV_GLOBAL 全局变量 SSA 双发射与重载序号传递
level: L3
status: Done
created: 2026-12-30T02:15:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0250 — NP-11 / ADR-0029 S4c：补齐 IRV_GLOBAL 全局变量 SSA 双发射与重载序号传递

## 1. 目标与背景

承接 `TC-0249`（`--ssa-codegen` 端到端运行打通）暴露的两处真实缺口：
1. `src/ir/irgen.c` 的 `lower_ident` 尚未对全局变量/全局数组双发射 `IR_LOAD`（源为 `IRV_GLOBAL`），导致引用全局变量会让 `cx->ssa_last` 失效并退化为空 `IR_RET`；
2. `src/ir/ssa.c` 的 `ssa_find_meta_func()` 仅按函数名匹配，未区分重载函数序号（`sym_overload_index`）。

本卡将两处缺口一次补齐，扩大 `--ssa-codegen` 可安全替换的函数覆盖面。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ssa.h` / `src/ir/ssa.c`：
     - 新增 `ssa_value_global(SsaProgram *p, VarType type, const char *name, int is_array, int is_string)`；
     - 在 `SsaFunc` 新增 `sym_overload_index` 与 `sym_overloaded` 字段；
     - 在 `SsaInstr` 新增 `sym_overload_index` 字段；
     - `ssa_find_meta_func(meta, name, sym_overload_index)` 优先精确匹配 `(name, sym_overload_index)`，未命中时再回退按 `name` 匹配；
     - `ssa_print_program()` 对 `IR_LOAD` 打印 `lhs`；
     - `ssa_li_use()` 跳过 `IRV_GLOBAL`（不给全局符号分配寄存器活跃区间）。
   - `src/ir/irgen.c`：
     - `lower_ident` 对 `is_global_array(name)` 和标量全局变量（含 `String`）双发射 `IR_LOAD` 并更新 `cx->ssa_last`；非标量全局变量置 `cx->ssa_last = ssa_invalid()`；
     - 函数定义时向 `SsaFunc` 写入 `sym_overload_index` 与 `sym_overloaded`；
     - `IR_CALL` 双发射时向 `SsaInstr` 写入 `in->sym_overload_index`。
   - `src/codegen.c`：
     - `codegen_splice_ssa_funcs()` 在匹配 `base` 与 `ssa_ir` 函数时同步匹配 `sym_overload_index`（确保不误换同名重载）。
   - `tests/ir_ssa/test_ssa_global_and_overload.mtm` + `tests/ir_ssa/test.py`：新增端到端用例，验证 `--ssa-codegen` 下读取全局变量与调用重载函数的编译运行结果。

2. **技术取向**
   - 最小正交补全：复用现行 `IrVarKind::IRV_GLOBAL` 与 `ssa_val_to_ir()` 已有的 `IRV_GLOBAL` 降级分支；重载序号直接沿用 `irgen` 既有的 `sym_overload_index`。

3. **兼容性与影响面**
   - 默认编译路径、`compiler/src/` L2 自举前端与既有 22 条 `ir_ssa` 用例零破坏；`--ssa` 转储对 `IR_LOAD` 会更清晰地显示源符号名（`load g`）。

4. **被否决方案及理由**
   - **否决**：在 `ssa_find_meta_func()` 中按参数个数猜重载。
     - **理由**：同参不同型重载仍会冲突；传递 `irgen` 已解析的 `sym_overload_index` 符合 I-03「语义只解析一次」。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release`；
   - `python tools/test.py -c ir_ssa`（含新增 `test_ssa_global_and_overload.mtm` 端到端运行验证退出码）；
   - `python tools/verify.py`（C11 全量回归，因改动涉及 `src/ir/irgen.c`）。

## 3. 验收标准

- [x] `irgen.c` 双发射 `IRV_GLOBAL` 读取，引用全局变量的函数经 `--ssa-codegen` 可安全降级并运行返回预期值；
- [x] `SsaFunc` 与 `SsaInstr` 携带 `sym_overload_index`，`ssa_find_meta_func()` 与 `codegen_splice_ssa_funcs()` 精确匹配重载序号；
- [x] `tests/ir_ssa` 全绿（**24/24 PASS**，含新增 `test_ssa_global_and_overload` 与 `test_ssa_global_and_overload_e2e`）。
- [ ] `python tools/verify.py` 全绿：**914/916**，47/49 套件全绿；仅 2 条与本卡无关的基线/待查失败已记账（`BUG-115` `sys_exec`、`BUG-116` `compiler_pkg/self_compile_fixed_point`）；独立 `python tools/bootstrap.py --mode l2` **PASS**（12 模块二进制固定点 `42C1AD4F…`）。

## 4. 变更记录

- 2026-12-30：完成五要素设计方案与代码实现（`src/ir/ssa.{h,c}`、`src/ir/irgen.c`、`src/codegen.c`、`tests/ir_ssa/test_ssa_global_and_overload.mtm`、`tests/ir_ssa/test.py`）。
- 2026-12-30：同步更新 `tests/ir_ssa/test.py` 中 `test_ssa_lower` 断言：补齐 `IRV_GLOBAL` 后，`helper(x, y) { return x + y + g_base; }` 不再退化为空 `ret`，而是被 NP-11 S2 叶子内联自动内联进 `branch_and_call`；改为断言同样存在的 `call @branch_and_call args=1`。
- 2026-12-30：验证证据：
  - `python tools/build.py -c release`：通过（`0s` 增量编译）。
  - `python tools/test.py -c ir_ssa`：**24/24 PASS（`7.0s`）**。
  - `python tools/verify.py`：门禁全部 0 error，Debug 构建通过（`1s`），全量并发 **914/916**（`BUG-115` `sys_exec` 0/1、`BUG-116` `compiler_pkg/self_compile_fixed_point` 30/31 已登记 `.ai/bug-log.md`）。
  - `python tools/bootstrap.py --mode l2`：**PASS**（`l2_stage2.exe == l2_stage3.exe`，SHA256 `42C1AD4F6BED816D8BCF9BB47161B255449EE335964CC0CC7B531BAD624554EB`）。
