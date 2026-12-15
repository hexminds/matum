---
card_id: TC-0066
title: Implement L2 strings builtins (str_eq, str_slice, puts), string alias, and \u/\U UTF-8 escapes (B2d)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10]
related_adr: [ADR-0016]
related_task: [T-17]
---

# TC-0066 L2 字符串内置函数与 `\u`/`\U` UTF-8 转义（B2d）

## Goal
在 `compiler/src/codegen_x64.mtm` 中补齐字符串类型别名 `string`、`str_eq` / `str_slice` / `puts` 内置函数以及字符串字面量 `\uXXXX` / `\UXXXXXXXX` UTF-8 转义解码，使 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category strings -NoReport` 全绿（2/2）：
1. `node_is_string_type`、`node_type_tag` 兼容 `String` 与 `string`。
2. `decoded_str_len` 与 `emit_data_section` 支持 `\uXXXX` 与 `\UXXXXXXXX` 编码为 UTF-8 字节序列。
3. 运行时发射 `__matum_str_eq`、`__matum_str_slice`，并在 `AST_CALL` 与 `emit_unit_mod` 中分发 `str_eq`、`str_slice`、`puts`。

## Change Level & Justification
- **Level**: `L2` — 修改 `compiler/src/codegen_x64.mtm` 与 `documents/plan/status.md`。

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0066-l2-strings-and-unicode.md`
- `compiler/src/`
- `documents/plan/status.md`

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category strings -NoReport` 2/2 通过。
- [x] `.\verify.ps1` 全绿（`VERIFY OK`）。
