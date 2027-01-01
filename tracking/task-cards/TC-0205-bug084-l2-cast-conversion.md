---
card_id: TC-0205
title: Fix L2 explicit cast width normalization (BUG-084 Windows compiler_pkg self-build regression)
level: L2
status: Done
owner: funnyddq
created: 2026-12-28
completed: 2026-12-28
related_adr: []
related_task: [BUG-084]
---

# TC-0205 L2 显式 `cast` 整数/浮点转换宽度归一化（BUG-084）

## Goal

修复 BUG-084：Windows 上 `compiler_pkg/self_compile_fixed_point` 与 `compiler_pkg/manifest_self_build` 失败。根因是 L2 前端 `compiler/src/codegen_x64.mtm` 的 `AST_CAST` 分支只处理 128 位转换，普通 `cast(T, x)` 不按目标类型归一化 `rax`，导致 L2 自编译产物（Stage2）中 `host_is_darwin()` 的 `cast(i32, GetFileAttributesA(...)) != -1` 把 `0xFFFFFFFF` 零扩展为 `4294967295`，误判 macOS 宿主并走 `-l system` 链接失败。

## Design Proposal (5 Elements)

1. **Change points and files**:
   - `compiler/src/codegen_x64.mtm`：`emit_expr` 的 `AST_CAST` 分支在 128 位分支之后补齐整数/浮点转换，按目标类型归一化 `rax`（对齐 C11 `emit_integer_cast_conversion` / `emit_float_to_integer_cast`）：
     - 源为 `f32`/`f64`：`cvttss2si`/`cvttsd2si rax, xmm0` 后按目标整数宽度/符号扩展。
     - 目标为指针/函数指针：源为有符号窄整数（`i8`/`char`/`i16`/`i32`）时按源宽度符号扩展，其余不变。
     - 目标为整数/`bool`/`char`：按目标宽度与符号归一化（`i8`/`char`→`movsx al`、`u8`/`bool`→`movzx al`、`i16`→`movsx ax`、`u16`→`movzx ax`、`i32`→`movsxd eax`、`u32`→`mov eax,eax`；`i64`/`u64` 按源有符号窄宽度扩展）。
     - 目标为浮点/其它类型保持既有行为（不改诊断语义）。
   - `tests/datatypes/integer/test_cast_widths.mtm` + `tests/datatypes/test.py`：新增 L2/C11 双前端 `cast` 宽度与符号归一化用例（覆盖 `u32→i32`、`i32→u32`、`u8→i32`、`i8→i64`、`u64→i32`、`i64→u32`、`i32→u16`、`i64→i32`、`f64→i32` 等；避开 C11 既有 `print(i32)` 对 INT_MIN 的打印缺陷，用比较/`cast(i64, …)` 断言）。
   - `.ai/bug-log.md`：`BUG-084` 置 `Fixed` 并记录根因与验证；登记排查中发现的两个未修问题（新编号 `BUG-086`/`BUG-087`，见下）。
   - `.ai/sessions/SESSION-20261228-17.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`。
2. **Approach**:
   - 在 `emit_expr` 的 `AST_CAST` 分支内直接发射转换指令，不新增 IR 阶段、不改公开契约；复用既有 `TY_*` 标签与 `ty_is_integer`/`ty_size` 约定（`char` 按 C11 口径有符号，`bool` 无符号）。
   - 保持 128 位、函数指针消歧、`to_*` 内建路径字面不变。
3. **Compatibility and impact**:
   - 仅影响 L2 前端显式 `cast` 的代码生成；C11 前端、IR、后端不变。
   - 与 C11 语义对齐后，L2 自编译产物行为修正；需复验 L2 固定点与 C11 全量。
4. **Rejected alternatives and why**:
   - **只改 `host_is_darwin()` 改用 `cast(u32, 4294967295)` 比较**：掩盖 L2 前端 `cast` 语义缺口，其它 `cast(i32, u32)` / `cast(u32, i32)` 等仍与 C11 不一致，属治标不治本。
   - **在 L2 中改为走 C11 IR 管线**：超出本卡范围且属架构变更（需 ADR）。
5. **Verification method**:
   - 探针 `build/_probe_cast.mtm`（临时）C11 与 L2 输出逐项一致（仅 INT_MIN 打印差异归 C11 既有打印缺陷 `BUG-086`）。
   - 新增测试用例在 `python tools/test.py --compiler build/debug/matumc.exe -c datatypes` 与 L2 编译器下均通过。
   - `python tools/build.py` 构建通过；`python tools/test.py --compiler build/debug/matumc.exe -c compiler_pkg` 全量通过（含 `self_compile_fixed_point`、`manifest_self_build`）。
   - 收口：`python tools/verify.py --bootstrap` 全绿（含 L2 固定点与 L2 全量复验）。

## Files Allowed to Change (Whitelist)

- `compiler/src/codegen_x64.mtm`
- `tests/datatypes/integer/test_cast_widths.mtm`
- `tests/datatypes/test.py`
- `.ai/bug-log.md`
- `.ai/task-cards/TC-0205-bug084-l2-cast-conversion.md`
- `.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-17.md`
- `.ai/sessions/INDEX.md`
- `.ai/STATUS.md`

## Acceptance

- [x] L2 `AST_CAST` 对整数/浮点显式转换按目标类型归一化 `rax`，与 C11 探针对比逐项一致（整数字面量源跳过 64 位符号扩展）
- [x] 新增双前端 `cast` 宽度测试通过（C11 + L2，`datatypes` 47/47）
- [x] `compiler_pkg/self_compile_fixed_point` 与 `manifest_self_build` 在 Windows 转绿（`compiler_pkg` 22/22）
- [x] `python tools/verify.py --bootstrap` 全绿（T4 实测见会话交接）
- [x] `BUG-084` 置 `Fixed`，会话交接与索引更新

## Verification (2026-12-28)

- 探针对比 `build/_probe_cast.mtm`：修复后 C11 与 L2 输出逐项一致（仅 `print(i32 INT_MIN)` 差异归 `BUG-087`）。
- `python tools/test.py --compiler build/debug/matumc.exe -c datatypes` → 47/47 PASS。
- `python tools/test.py --compiler build/debug/matumc.exe -c compiler_pkg` → 22/22 PASS（`self_compile_fixed_point`、`manifest_self_build` 转绿）。
- `python tools/verify.py`（T3）→ C11 全量 47 套件 **819 PASS / 0 FAIL** → `VERIFY OK`。
- `python tools/bootstrap.py --mode l2` → Stage2==Stage3 SHA-256 `D9E5D19837310FD67661C93A9782DA66B3BBE6F967432E2560EC2632701D1CF7`。
- 排查中登记的未修问题：`BUG-087`（C11 `print(i32 INT_MIN)` 输出 `-8`）、`BUG-088`（L2 缺少 int→float `cast` 诊断）。
