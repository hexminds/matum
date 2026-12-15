# TC-0072 — L2 结构体按值传参/返回 ABI 与形实参类型校验

- **任务编号**: TC-0072
- **关联需求**: T-17 (M5 多模块自举编译器 L2 语义与代码生成对齐)
- **变更级别**: L2（跨模块诊断与代码生成补齐，仅限 L2 自举编译器内部实现，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 支持结构体按值传参、按值返回及调用实参结构体类型校验：
1. **结构体按值返回（hidden `sret` 指针）**：
   - 返回非指针结构体时，将隐式 `sret` 指针作为第 1 参数（`rcx`）传入，用户参数顺延 1 位。
   - 被调方在 `AST_RETURN` 将返回值结构体拷贝到 `[rbp - cur_sret_slot]` 并在 `rax` 返回该指针。
   - 主调方在 `AST_CALL` 分配栈上临时槽位作为 `sret`，并让 `emit_lvalue_addr` 支持结构体返回 `AST_CALL`（支持 `let a: Point = make_point(...);`、`a = make_point(...);`、`make_point(...).x` 及嵌套调用）。
2. **结构体按值传参**：
   - 主调方对结构体值实参传入地址（而非仅前 8 字节）；被调方入口两阶段保存参数并将结构体值参数完整拷贝到自身局部栈槽（`__matum_mem_copy`），保证值语义隔离与 `>4` 参栈溢传参。
3. **结构体形实参不匹配诊断**：
   - 在 `diag.mtm` / `main.mtm` 新增 `diag_error_raw`，在 `codegen_x64.mtm` 的 `resolve_func_call` 对单函数匹配检查结构体形参/实参类型并报 `struct type mismatch in argument <n>: expected '<T1>', got '<T2>'`。

## 2. 影响面白名单

- `compiler/src/diag.mtm`
- `compiler/src/main.mtm`
- `compiler/src/codegen_x64.mtm`
- `documents/plan/status.md`（同步运行记录并升版 `0.90` → `0.91`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0072-l2-struct-by-value.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举定点数通过（`[OK] L2 bootstrap succeeded`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category datatypes -NoReport` 中 `test_struct_by_value`、`test_struct_by_value_spill`、`test_struct_by_value_err` 转绿（升至 **27/35**，且原已通过用例无回归）。
3. `.\verify.ps1` 全绿（`VERIFY OK`）。
