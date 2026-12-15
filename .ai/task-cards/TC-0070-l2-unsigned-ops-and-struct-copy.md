# TC-0070 — L2 无符号整数运算语义与结构体值拷贝

- **任务编号**: TC-0070
- **关联需求**: T-17 (M5 多模块自举编译器 L2 语义与代码生成对齐)
- **变更级别**: L2（跨模块运行时/代码生成补齐，仅限 L2 自举编译器内部实现，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 对齐 Matum 的无符号整数运算规则与结构体整体值拷贝语义：
1. **无符号与 32 位整数二元运算**：
   - `u32` 参与且无 64 位操作数时，结果按 32 位截断并零扩展（`mov eax, eax`），`u32`/`u64`/`usize` 混合有符号时按无符号提升（`u32`+`i32`→`u32`，`u64`/`usize`+`i32`/`i64`→`u64`；`u8`/`u16` 仍提升为有符号 `i32`）。
   - 无符号类型的 `/`、`%` 使用无符号除法（`xor rdx, rdx; div`），`>>` 使用逻辑右移（`shr`），`<`/`<=`/`>`/`>=` 使用无符号条件码（`setb`/`setbe`/`seta`/`setae`）。
2. **结构体值拷贝与全局结构体字段类型推导**：
   - `let x: Struct = expr;` 与 `lhs_struct = expr;` 按结构体实际大小拷贝全部字节（复用 `__matum_mem_copy` 或内联拷贝）。
   - 补齐全局结构体变量在 `expr_struct_idx` 中的结构体索引查找，使 `global_point.label` 等字段正确识别为 `String`。

## 2. 影响面白名单

- `compiler/src/codegen_x64.mtm`
- `documents/plan/status.md`（同步运行记录并升版 `0.88` → `0.89`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0070-l2-unsigned-ops-and-struct-copy.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举定点数通过（`[OK] L2 bootstrap succeeded`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category datatypes -NoReport` 中 `test_unsigned_ops`、`test_i64_wide`、`test_struct` 转绿（且原已通过用例无回归）。
3. `.\verify.ps1` 全绿（`VERIFY OK`）。
