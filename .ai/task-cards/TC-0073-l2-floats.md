# TC-0073 — L2 `f32`/`f64` 浮点字面量、SSE2 运算、隐式/显式转换与格式化输出

- **任务编号**: TC-0073
- **关联需求**: T-17 (M5 多模块自举编译器 L2 语义与代码生成对齐)
- **变更级别**: L2（跨模块词法/语法/代码生成补齐，仅限 L2 自举编译器内部实现，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 完整支持 `f32`/`f64` 浮点类型，打通 `basics` 与 `datatypes` 全部剩余用例：
1. **词法与语法**：
   - `tokens.mtm` 新增 `TK_FLOAT`（43）；`ast.mtm` 新增 `AST_FLOAT`（36）。
   - `lexer.mtm` 识别带 `_` 分隔符与可选 `e`/`E[+-]exp` 的浮点字面量（如 `1_000.1`、`1.000_1`、`1.0e16`）。
   - `parser.mtm` 解析 `TK_FLOAT` 为 `AST_FLOAT`。
2. **SSE2 代码生成与转换**：
   - `codegen_x64.mtm` 补齐 `parse_f64_bits` 与 `.data` 浮点常量池 `matum_flt_<i> DQ <bits>`。
   - 补齐 `f32`/`f64` 局部/全局/字段/数组读写、一元 `-`、二元 `+`/`-`/`*`/`/` 与 IEEE-754 NaN 语义比较（`==`/`!=`/`<`/`<=`/`>`/`>=`）。
   - 补齐 `f32`/`f64` 与整数之间的隐式转换（`let`/赋值/`return`/混合二元运算）以及显式 `to_i8`..`to_u64`/`to_f32`/`to_f64`（含对 `String` 调用 `to_*` 的 `cast requires a pointer or integer source and target type` 报错）。
   - 新增 `__matum_print_f64` 运行时辅助函数（支持 `nan`、`inf`、`-inf`、`>=1e16` 科学计数法、最多 6 位小数四舍五入与去尾随零）。

## 2. 影响面白名单

- `compiler/src/tokens.mtm`
- `compiler/src/ast.mtm`
- `compiler/src/lexer.mtm`
- `compiler/src/parser.mtm`
- `compiler/src/codegen_x64.mtm`
- `documents/plan/status.md`（同步运行记录并升版 `0.91` → `0.92`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0073-l2-floats.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举定点数通过（`[OK] L2 bootstrap succeeded`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category basics -NoReport` **11/11 全绿**。
3. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category datatypes -NoReport` **35/35 全绿**。
4. `.\verify.ps1` 全绿（`VERIFY OK`）。
