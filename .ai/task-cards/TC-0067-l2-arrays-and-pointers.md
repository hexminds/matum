---
card_id: TC-0067
title: Implement L2 arrays builtins (memory_*, byte_buffer_*), pointer(T)[N], and pointer arithmetic (B2e)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0067 L2 `arrays` 内存/缓冲区原语与指针算术（B2e）

## Goal
在 `compiler/src/` 中补齐 `pointer(T)[N]` 数组声明解析、`memory_copy`/`memory_move`/`memory_set`/`memory_compare` 与 `byte_buffer_append`/`byte_buffer_read`/`byte_buffer_write` 运行时原语，以及指针减法、数组取址与函数返回指针解引用宽度推导，使 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category arrays -NoReport` 全绿（4/4）：
1. `parser.mtm`：`parse_type_into` / `parse_var_decl` 支持 `pointer(T)[N]`。
2. `codegen_x64.mtm`：运行时发射 `__matum_mem_copy` / `__matum_mem_move` / `__matum_mem_set` / `__matum_mem_cmp` / `__matum_bb_append` / `__matum_bb_read` / `__matum_bb_write` 并在 `AST_CALL` 与 `emit_unit_mod` 分发。
3. `codegen_x64.mtm`：支持 `(ptr - ptr)` 元素差值、`address(arr)` 取数组首地址、`expr_ptr_depth`/`expr_pointee_size` 支持 `AST_CALL` 返回指针类型及 `emit_lvalue_addr` 全局标量宽度。

## Change Level & Justification
- **Level**: `L2` — 修改 `compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm` 与 `documents/plan/status.md`。

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0067-l2-arrays-and-pointers.md`
- `compiler/src/`
- `documents/plan/status.md`

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category arrays -NoReport` 4/4 通过。
- [x] `.\verify.ps1` 全绿（`VERIFY OK`）。
