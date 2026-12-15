# TC-0074 — L2 文件 I/O 原语（`__file_*`）对齐与 `sys_exec` 套件通过

- **任务编号**: TC-0074
- **关联需求**: T-17 (M5 多模块自举编译器 L2 运行时原语对齐)
- **变更级别**: L2（`compiler/src/codegen_x64.mtm` 内部代码生成补齐，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 完整支持 `src/lib/fileio_intrinsics.mtm` / `src/lib/fileio.mtm` 依赖的四个文件 I/O 原语（`__file_open`、`__file_close`、`__file_read`、`__file_write`），打通 `tests/sys_exec/` 套件：
1. 在 `compiler/src/codegen_x64.mtm` 的 `emit_runtime_helpers` 中新增 `__matum_file_open`（`CreateFileA`）、`__matum_file_close`（`CloseHandle`）、`__matum_file_read`（`ReadFile`）与 `__matum_file_write`（`WriteFile`）。
2. 在主单元（`is_lib == 0`）补齐 `EXTERN CreateFileA:PROC`、`EXTERN CloseHandle:PROC` 与上述 4 个原语的 `PUBLIC` 导出；在库单元（`is_lib != 0`）补齐对应的 `EXTERN __matum_file_*:PROC`。
3. 在 `is_builtin_extern` 与 `AST_CALL` 中统一识别 `__file_open`/`__file_close`/`__file_read`/`__file_write`，避免发出未定义的 `EXTERN __file_*:PROC`，并统一分发到 `__matum_file_*`。

## 2. 影响面白名单

- `compiler/src/codegen_x64.mtm`
- `compiler/src/parser.mtm`（`T[]` 无定长数组参数补齐 `elem_tok` 与 `ptr_depth`）
- `documents/plan/status.md`（同步运行记录并升版 `0.92` → `0.93`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0074-l2-file-intrinsics-and-sys-exec.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举固定点一致（`native L2 bootstrap OK (8 modules)`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category sys_exec -NoReport` **1/1 全绿**。
3. `.\verify.ps1` 全绿（`VERIFY OK`）。
