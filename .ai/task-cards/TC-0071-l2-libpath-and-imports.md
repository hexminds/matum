# TC-0071 — L2 库搜索路径（`-L`/`MATUM_LIB_PATH`/`--config`）与 `import` 解析

- **任务编号**: TC-0071
- **关联需求**: T-17 (M5 多模块自举编译器 L2 语义与代码生成对齐)
- **变更级别**: L2（跨模块 CLI 驱动与导入解析补齐，仅限 L2 自举编译器内部实现，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 支持按库搜索路径解析 `import "..."`：
1. `parser.mtm`：在 `AST_IMPORT` 节点保存导入路径字符串 token 索引（`tok_idx`）。
2. `main.mtm`：
   - 解析 `-L <dir>` / `-L<dir>` / `--lib-path <dir>` 命令行参数。
   - 读取 `MATUM_LIB_PATH` 环境变量（`GetEnvironmentVariableA`，按 `;`/`:` 切分）。
   - 解析 `--config <json>` 配置文件中的 `"lib_path"` 字符串与 `"lib_paths"` 字符串数组（相对路径基于配置文件所在目录解析）。
   - 非 `--manifest` 编译模式下，从入口文件递归扫描 `AST_IMPORT`，依次按导入文件目录、`-L`/`--lib-path`、`MATUM_LIB_PATH`、`--config` 及默认 `src/lib` 搜索 `.mtm` 文件并加入编译链接单元；找不到时按 `<basename>:<line>: error: cannot resolve import '<name>'` 报错中止。

## 2. 影响面白名单

- `compiler/src/parser.mtm`
- `compiler/src/main.mtm`
- `compiler/src/codegen_x64.mtm`（MASM/tatum 关键字函数名防冲突前缀 `mtm_fn_` 与 `print(int)` 换行对齐）
- `documents/plan/status.md`（同步运行记录并升版 `0.89` → `0.90`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0071-l2-libpath-and-imports.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举定点数通过（`[OK] L2 bootstrap succeeded`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category libpath -NoReport` **5/5 全绿**。
3. `.\verify.ps1` 全绿（`VERIFY OK`）。
