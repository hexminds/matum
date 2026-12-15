---
card_id: TC-0080
title: L2 自举编译器静态限定名与 import 别名解析
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-17]
related_adr: [ADR-0017]
related_task: [T-17]
---

# TC-0080 L2 自举编译器静态限定名与 import 别名解析

## 目标
让 `bootstrap\l2_stage3.exe` 正确解析 `a::value()` / `a::Color::RED` / `pointer(a::Point)` 这类静态限定名，以及 `import "..." as a` 的别名到目标模块的映射；`a.value`（旧 `.` 别名写法）按 ADR-0017 报兼容退出错误。

## 依据（原文引用）
- FR-17 验收标准：「模块系统：`module name;`、`import "path" [as alias];`、`export`；合并时顶层符号改名 `<模块>__<原名>`；私有符号跨模块访问报错」
- ADR-0017（Accepted）：`::` 静态限定、`.` 成员访问，别名限定全部改 `::`
- 设计章节：C 前端参考 `src/module.c` `resolve_type_symbol()` / `resolve_value_symbol()` / `module_alias_index()`；`tests/modules/test_scope_alias.mtm`、`test_namespace_types.mtm`

## 变更级别与理由
L2：`compiler/src/` 解析与代码生成的符号解析路径改动，涉及 AST 节点语义，不改公开 CLI、不改 I-01～I-12 不变量。需 ADR-0017（已 Accepted）与追踪矩阵更新。

## 加载的上下文
- [ ] AGENTS.md
- [ ] documents/03-requirements.md（FR-17）
- [ ] documents/adr/0017-*（:: 分隔符）
- [ ] src/module.c（resolve_type_symbol / resolve_value_symbol / module_alias_index / default_alias_from_path）
- [ ] compiler/src/ast.mtm、parser.mtm、codegen_x64.mtm

## 允许改动的文件（白名单）
- `compiler/src/ast.mtm`（如需新增限定名节点或 flags 位）
- `compiler/src/parser.mtm`
- `compiler/src/codegen_x64.mtm`
- `documents/plan/status.md`（绿阶段统一升版）

## 明确禁止
- 不改 `tests/modules/` 用例与期望输出
- 不改 `src/` C 前端代码
- 不削弱诊断文案与断言
- 不改 IR 指令集、平台后端、不变量
- 不提交 git

## 实现要点
1. `parser.mtm:323` 的 `parse_postfix`：TK_SCOPE 与 TK_DOT 当前都产出 AST_FIELD。为 `::` 引入明确的静态限定语义（新增 AST 节点或用 flags 位 + token 记录），`.` 保持成员访问；`import as` 别名后跟 `.` 时按 ADR-0017 报 `deprecated '.'` 错误。
2. `codegen_x64.mtm` 的 `emit_unit_mod`：把 `AST_IMPORT.type_tok`（别名）与导入文件解析出的模块号登记进符号解析表，供限定名解析使用（`resolve_use_alias` 现只处理 `use` 语句，未覆盖 `import as`）。
3. 限定名 `a::value` 解析为「目标模块 a 的导出符号 value」，与 TC-0079 的模块符号修饰共用链接名。
4. 保持根模块（index 0）符号原名；保持 `-Mode l2` 固定点一致。

## 测试计划（先于实现填写）
- 涉及用例：`test_scope_alias`、`test_namespace_alias`、`test_scope_types`、`test_namespace_types`、`test_compat_exit_new_type`、`legacy_dot_hint`
- 红阶段命令与预期失败：`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category modules -NoReport`，当前这些用例报 LK004 重定义或 `expected ')' in pointer type`，`a.value` 旧写法静默通过

## 验收
- [ ] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致
- [ ] 上述 6 条用例转绿（逐条核对期望输出）
- [ ] `compiler_pkg` 17/17、`basics` 11/11 无回归
- [ ] `.\verify.ps1` 全绿
- [ ] 受控文档 `status.md` 已 bump
- [ ] 提示音：done / attention

## 需要同步的文档
- [ ] `documents/07-traceability.md` FR-17 / ADR-0017 行
- [ ] `documents/plan/status.md`

## 实际改动 / 偏离项（完成后填写）
待填写。依赖 TC-0079 的模块符号修饰。
