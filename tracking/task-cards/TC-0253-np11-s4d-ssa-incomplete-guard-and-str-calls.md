---
card_id: TC-0253
title: NP-11 / ADR-0029 S4d：SsaFunc incomplete 完整性守卫与字符串参数 SSA 双发射
level: L3
status: Done
created: 2026-12-30T03:07:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0253 — NP-11 / ADR-0029 S4d：SsaFunc incomplete 完整性守卫与字符串参数 SSA 双发射

## 1. 目标与背景

通过差分测试（对比默认路径与 `--ssa-codegen`）在多个现有套件上定位并修复 5 处真实根因：
1. `build_call_args` 对 `is_str`（字符串实参）强行置 `*ssa_ok = 0`，导致 `print("Hello, World!\n")` 等调用未双发射；
2. `SsaFunc` 缺少 `incomplete` 守卫，`codegen_splice_ssa_funcs()` 将含未双发射调用的函数静默替换回 `base`；
3. `ssa_lower_to_ir_with_meta()` 未复刻 `mf` 中的 `IR_LOCAL_DECL`，导致局部数组/结构体/`lea local` 缺少栈帧而崩溃（`0xC0000005`）；
4. `ssa_find_func()`（S2b 叶子内联）未匹配 `sym_overload_index`，导致 `describe("abc")` 误内联 `describe(int)`；
5. `lower_array_access` / `lower_array_assign` 用 `ssa_value_new` 构造数组基址（丢弃 `IRV_LOCAL`/`IRV_GLOBAL` 与 `is_array/is_param/is_string`），且 `ssa_lower_to_ir_with_meta()` 未映射 `IR_LOAD_ARR`（`in->c = lhs`, `in->a = rhs`）。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ssa.h`：在 `SsaFunc` 新增 `int incomplete;` 字段（`1` 表示函数体内存在跳过双发射的调用/构筑，禁止在 `--ssa-codegen` 中替换回 `base`）。
   - `src/ir/irgen.c`：
     - `build_call_args`：`is_str` 分支写入 `ssa_args[i] = cx->ssa_last`，仅在 `!ssa_value_valid(cx->ssa_last)` 时置 `*ssa_ok = 0`；
     - `lower_call`：当 `cx->ssa_on` 且未双发射（`self_op.kind != IRV_NONE || need_sret || !ssa_ok`）且 `cx->ssa_func` 非空时，置 `cx->ssa_func->incomplete = 1`。
   - `src/codegen.c`：
     - `codegen_splice_ssa_funcs()` 接收 `const SsaProgram *ssa`，查找对应 `(name, sym_overload_index)` 的 `SsaFunc`，若 `incomplete != 0` 则跳过替换并回退到 `base` 原函数。
   - `tests/ir_ssa/test.py`：新增 `--ssa-codegen` 端到端用例（至少覆盖 `tests/basics/HelloWorld.mtm` 的输出断言）。

2. **技术取向**
   - **宁回退不静默错编**：`SsaFunc.incomplete` 在 `irgen` 双发射点就地打标，确保 `--ssa-codegen` 在逐步扩大覆盖面期间对所有套件零静默错编。
   - **最小正交扩展**：`ssa_value_str` 与 `ssa_lower_to_ir_with_meta` 已支持 `IRV_STR` 实参降级，只需解除 `build_call_args` 中对 `is_str` 的一刀切禁用。

3. **兼容性与影响面**
   - 默认编译路径与 L2 自举前端零变化；`--ssa` 观察器既有 24 条用例保持兼容。

4. **被否决方案及理由**
   - **否决**：仅在 `codegen_ssa_func_eligible()` 中靠启发式猜函数是否残缺。
     - **理由**：丢弃无返回值副作用调用（如 `print(...)`）在降低后的 IR 上与合法的空函数无法区分，必须由发射端显式记录 `incomplete`。

5. **验证方式与期望值来源**
   - `python tools/build.py -c debug`；
   - 差分测试脚本对比默认与 `--ssa-codegen` 在 `basics`/`arrays`/`functions`/`structs`/`enums`/`strings`/`defer`/`control_flow` 上的退出码与 stdout；
   - `python tools/test.py -c ir_ssa`（含新增 `HelloWorld` `--ssa-codegen` stdout 校验）。

## 3. 验收标准

- [x] `basics/HelloWorld.mtm` 经 `--ssa-codegen` 编译运行输出 `Hello, World!\n`（退出码 `0`）；
- [x] 差分测试显著提升（`basics` 6/9→9/9、`arrays` 0/10→2/10、`functions` 9/13→12/13、`strings` 0/2→1/2、`defer` 1/3→2/3、`control_flow` 2/2）；
- [x] `python tools/test.py -c ir_ssa` 全绿（**27/27 PASS**，含新增 3 条 `--ssa-codegen` 端到端用例）。

## 4. 验证记录

- `python tools/build.py -c debug`：通过（增量 0s）。
- 差分测试（默认 vs `--ssa-codegen`）：
  - `basics`: 9/9 match
  - `arrays`: 2/10 match（`test_arrays.mtm`、`test_bytebuffer.mtm` 通过）
  - `functions`: 12/13 match（`test_overloads.mtm`、`test_overload_structs.mtm`、`test_overload_unsigned.mtm` 通过）
  - `strings`: 1/2 match（`test_unicode.mtm` 通过）
  - `defer`: 2/3 match（`stack_align.mtm` 通过）
  - `control_flow`: 2/2 match
- `python tools/verify.py`（49 套件并发）：门禁全绿，48/49 套件通过（**918/919**，唯一失败为新增 `ir_ssa/test_ssa_codegen_overloads` 期望串末尾多 `\n`）；
- 修正 `tests/ir_ssa/test.py` 期望串后复跑 `python tools/test.py -c ir_ssa`：**27/27 PASS（20.6s）**。
