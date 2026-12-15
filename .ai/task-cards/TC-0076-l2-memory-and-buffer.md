# TC-0076 — L2 `memory` 内存管理内核与容器库（`memory.mtm`/`buffer.mtm`）对齐

- **任务编号**: TC-0076
- **关联需求**: T-17 (M5 多模块自举编译器 L2 运行时与标准库容器对齐)
- **变更级别**: L2（`compiler/src/` 内部代码生成与驱动预加载补齐，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 完整支持 `src/lib/memory.mtm` 与 `src/lib/buffer.mtm`（`ByteBuffer`、`StrBuf`、`Vec`、`Slice`、`Str`、`CStr`、`alloc`/`realloc`/`dealloc`/`usize_*_overflow`），打通 `tests/memory/`（5/5）套件：
1. **CRT 内存原语映射**（`codegen_x64.mtm`）：
   - 将 `memcpy`、`memmove`、`memset`、`memcmp` 纳入 `is_builtin_extern` 与 `AST_CALL`，分别分发到无 CRT 运行时 `__matum_mem_copy`、`__matum_mem_move`、`__matum_mem_set`、`__matum_mem_cmp`。
2. **跨单元类方法注册**（`codegen_x64.mtm`）：
   - 在 `StructReg` 中登记跨单元类方法表（`m_sidx`/`m_offs`/`m_lens`/`m_must_use`/`m_ret_sidx`/`m_ret_ptr_depth`/`m_ret_type`），由 `struct_reg_collect_mod` 收集，使调用方单元能正确解析跨文件类方法（如 `ByteBuffer::init`、`StrBuf::append_cstr`、`Vec::push`）及 `#[must_use]`。
3. **Prelude 自动加载**（`main.mtm`）：
   - 在非 `--manifest` 的 `-o` 构建模式中，按需自动附加 `memory.mtm` 与 `buffer.mtm`（经库路径解析并去重）。

## 2. 影响面白名单

- `compiler/src/codegen_x64.mtm`
- `compiler/src/main.mtm`
- `documents/plan/status.md`（同步运行记录并升版 `0.94` → `0.95`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0076-l2-memory-and-buffer.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举固定点一致（`native L2 bootstrap OK (8 modules)`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category memory -NoReport` **5/5 全绿**。
3. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category compiler_pkg -NoReport` **17/17 全绿**、`arrays` **4/4 全绿**（无回归）。
4. `.\verify.ps1` 全绿（`VERIFY OK`）。
