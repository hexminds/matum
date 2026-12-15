---
card_id: TC-0064
title: Implement L2 function overload resolution and name mangling in compiler/ (B2b)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-17]
---

# TC-0064 L2 函数重载解析与符号修饰（B2b）

## Goal
在 `compiler/src/codegen_x64.mtm` 中实现函数重载解析与符号修饰（name mangling），使 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category functions -NoReport` 全绿（8/8）：
1. 识别同名多定义函数（按参数数量与参数类型区分：`i64`/`int`, `i32`, `u32`, `u64`, `String`, `bool`, 结构体, 指针等）。
2. 当同名函数存在 >=2 个定义时，按参数类型列表生成唯一修饰名（如 `<name>__ov_<t0>_<t1>...`），非重载函数与 `main` 保持原名以兼容跨模块调用与链接。
3. 调用点按实参推断类型匹配最佳重载；若存在歧义（`test_overload_ambiguous`）或无匹配重载，报编译错误。

## Change Level & Justification
- **Level**: `L2` — 修改 `compiler/src/codegen_x64.mtm` 与 `documents/plan/status.md`。

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0064-l2-function-overloads.md`
- `compiler/src/`
- `documents/plan/status.md`

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category functions -NoReport` 8/8 通过。
- [x] `.\verify.ps1` 全绿（`VERIFY OK`）。
