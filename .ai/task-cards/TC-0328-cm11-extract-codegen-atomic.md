---
id: TC-0328
title: "CM-11 第十二切片（收官）：从 codegen_x64.mtm 无环抽离 codegen_atomic.mtm（panic trap 与原子操作诊断/内存序辅助）"
status: Done
level: L2
created: 2026-12-31T21:27:00+08:00
owner: funnyddq
related:
  - CM-11
  - TC-0327
  - TC-0326
---

# TC-0328 — CM-11 第十二切片（收官）：无环抽离 `codegen_atomic.mtm`

## 1. 背景与目标

`CM-11` 已通过 S1～S11 将 `codegen_x64.mtm` 从 `18,356` 行降至 `10,888` 行（27 模块），覆盖缓冲、目标转换、ABI、类型、上下文、单态化、运行时、内联汇编、128 位整数、数据段、符号表、字面量与单元级静态校验。本切片抽离最后一组低耦合的 `panic` trap/处理器查找与 `atomic` 诊断/内存序解析/结果扩展辅助，随后正式收口 `CM-11`（剩余 ~`10.7k` 行均为 `emit_expr`/`emit_stmt`/`emit_match`/`expr_type_tag` 强互递归核心，需待 `CM-20` IR 决策后再重组）。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 新增 `compiler/src/codegen_atomic.mtm`（命名空间 `compiler::codegen_atomic`，`cat_` 前缀导出，依赖 `diag`/`tokens`/`lexer`/`ast`/`asm_buf`/`codegen_ctx`）：
     - `cat_emit_trap_to(ab, is_lib): void`
     - `cat_find_panic_handler_slot(cg): i32`
     - `cat_atomic_ptr_diag(line, ak, is_int): void`
     - `cat_atomic_arity_diag(line, ak): void`
     - `cat_parse_atomic_order(cg, arg_idx): i32`
     - `cat_atomic_cmpxchg_fail_ok(succ, fail): i32`
     - `cat_emit_atomic_extend(ab, sz): void`
   - 更新 `compiler/matum.toml`：新增 `codegen_atomic` 模块并加入 `codegen_x64.deps`（共 28 模块）。
   - 更新 `compiler/src/codegen_x64.mtm`：`use compiler::codegen_atomic;` 并将上述 7 个函数替换为薄转发。
   - 更新 `tests/compiler_pkg/test.py`：在 `self_modules` 中加入 `codegen_atomic.mtm`。
   - 更新 `docs/plan/compiler-maturity-plan.md`：本切片验证通过后将 `CM-11` 标为 `Done` 并升版。
2. **技术取向**：逐字搬迁原有实现，不改变任何诊断文案、内存序判定规则或汇编发射序列，保持零环路依赖。
3. **兼容性与影响面**：`driver.mtm` 与公开 CLI 零改动；L2 自举固定点须保持 `l2_stage2.exe == l2_stage3.exe`。
4. **被否决方案及理由**：
   - 方案 B：强行拆分 `emit_expr`/`emit_stmt`/`emit_match`。否决理由：这些函数深度互递归且共享 `expr_type_tag`/`emit_lvalue_addr`，在无中间 IR（`CM-20`）前强拆只会制造大量薄转发与间接依赖，边际收益为负。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 退出码 `0`，28 模块 L2 固定点通过，C11 与 L2 全量测试通过。

## 3. 验收标准

- [x] `compiler/src/codegen_atomic.mtm` 无反向依赖 `codegen_x64`。
- [x] `compiler/src/codegen_x64.mtm` 仅保留薄转发，不保留重复逻辑。
- [x] `native L2 bootstrap OK (28 modules, binary fixed point)`。
- [x] 文档/版本/索引/预算/站点门禁全绿。

## 4. 验证记录

- `python tools/verify.py --bootstrap`（退出码 `0`，`Total time: 163.52s`）：
  - 文档/版本/索引/预算/站点门禁全 PASS（`check_docs` 0 error / 0 warning、`doc_version` 127 locked docs checked、`gen_ai_index` 3 ok、`check_context_budget` ok、`docs_site` 0 error）；
  - `build (release)` PASS；
  - L2 28 模块二进制固定点：`native L2 bootstrap OK (28 modules, binary fixed point)`（`l2_stage2.exe == l2_stage3.exe`，SHA256 `EEDD7748A76A08828AF4092E9E90EE7A1FF638C79458634E7E01332D07C496D9`，`stage1 13.89s` / `stage2 13.86s` / `stage3 12.64s` / total `40.39s`）；
  - C11 Release 全量：`60 suites | 1127/1127 passed | 0 failed | wall 42.7s`；
  - L2（`bootstrap/l2_stage3.exe`）全量：`60 suites | 867/867 passed | 0 failed | wall 67.4s`。
- 体量变化：`compiler/src/codegen_x64.mtm` `10,888 → 10,815` 行（净减 73 行，累计较 `18,356` 行净减 `7,541` 行）；新增 `compiler/src/codegen_atomic.mtm` `124` 行。
