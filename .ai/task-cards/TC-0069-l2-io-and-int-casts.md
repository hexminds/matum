# TC-0069 — L2 `io` 内置函数与整数/枚举转换内置函数

- **任务编号**: TC-0069
- **关联需求**: T-17 (M5 多模块自举编译器 L2 语义与代码生成对齐)
- **变更级别**: L2（跨模块运行时/代码生成补齐，仅限 L2 自举编译器内部实现，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 支持 `io` 测试套件与整数/枚举显式转换内置函数：
1. `println()` 无参调用输出换行（`__matum_print_nl`）。
2. `putchar(c)` / `print_char(c)` 输出单字节字符（`__matum_putchar`）。
3. `print_chars(s)` 输出 NUL 结尾 `char[]`/`i8[]` 字符串（`__matum_print_chars`）。
4. `read_line(buf, max)` 从标准输入读取一行（跳过 `\r`，遇到 `\n` 或 EOF 停止，写入 NUL 结尾，返回字节数）（`__matum_read_line`，使用 `GetStdHandle(-10)` + `ReadFile`）。
5. `to_i8` / `to_u8` / `to_i16` / `to_u16` / `to_i32` / `to_u32` / `to_i64` / `to_u64` / `to_isize` / `to_usize` / `to_number` 内置转换指令生成与 `expr_type_tag` 推导。

## 2. 影响面白名单

- `compiler/src/codegen_x64.mtm`
- `documents/plan/status.md`（同步运行记录并升版 `0.87` → `0.88`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0069-l2-io-and-int-casts.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举定点数通过（`[OK] L2 bootstrap succeeded`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category io -NoReport` 3/3 PASS。
3. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category datatypes -NoReport` 中 `test_integer_cast` 与 `test_enum_to_number` PASS（且原已通过用例无回归）。
4. `.\verify.ps1` 全绿（`VERIFY OK`）。
