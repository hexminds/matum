# TC-0077 — L2 规模上限扩容与 Windows 大栈帧逐页探测（`limits` 5/5 对齐）

- **任务编号**: TC-0077
- **关联需求**: T-17 (M5 多模块自举编译器 L2 规模上限与栈帧探测对齐)
- **变更级别**: L2（`compiler/src/codegen_x64.mtm` 内部表容量扩展与大栈帧探测，不改公开契约/不变量）
- **状态**: Done

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 通过 `tests/limits/` 全部 5 条用例（5000 结构体/枚举/全局/函数、5000 字符串+5000 浮点字面量、6000 语句长函数、600 局部变量大栈帧与死循环超时保护）：
1. **符号表与字面量表扩容**（`codegen_x64.mtm`）：
   - 将 `StructReg` 与 `CodegenCtx` 中的定长堆表容量扩展至覆盖 5000+ 规模（`st_*`/`fn_*`/`glob_*`/`loc_*`/`ev_*`/`str_*`/`flt_bits` 扩至 8192，`fld_*` 扩至 16384，`StructReg.names` 扩至 262144 字节）。
2. **Windows 大栈帧逐页探测**（`codegen_x64.mtm`）：
   - 在 `emit_func` 中，当局部栈帧大小 `frame_sz > 4096` 时，生成 4096 字节逐页探测循环（`sub rsp, 4096` + `mov byte ptr [rsp], 0`），避免跨越 guard page 触发 `0xC0000005`（BUG-011）。

## 2. 影响面白名单

- `compiler/src/codegen_x64.mtm`
- `compiler/src/main.mtm`（`read_source_file` 动态 `realloc` 扩容，解除 256KB 输入上限）
- `documents/plan/status.md`（同步运行记录并升版 `0.95` → `0.96`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0077-l2-limits-and-stack-probe.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举固定点一致（`native L2 bootstrap OK (8 modules)`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category limits -NoReport` **5/5 全绿**。
3. `.\verify.ps1` 全绿（`VERIFY OK`）。
