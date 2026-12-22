---
card_id: TC-0124
title: L2 跨单元导出泛型实例化（BUG-032 第一例）
level: L2
status: Done
owner: funnyddq
created: 2026-12-22T10:05:00+08:00
closed: 2026-12-22T12:05:00+08:00
related_fr: [FR-29, FR-33]
related_adr: [ADR-0028, ADR-0035]
related_task: [TC-0122, TC-0123]
---

# TC-0124 L2 跨单元导出泛型实例化（BUG-032 第一例）

> **状态：In Progress**。前一轮 AI 已写入 `codegen_x64.mtm` 的模板登记/合并骨架（`mono_imp_*`），但未在主驱动登记任何模块，也未接入合并触发点，功能未生效。

## 目标

修复 BUG-032 第一例：L2 多单元编译中，调用方单元调用导入单元导出的泛型函数（如 `arena_alloc[A: Allocator](a: A, n: usize)`）时，模板只存在于被导入单元，调用方单元没有模板可单态化，实例未被发射，链接报 `undefined symbol 'arena_alloc'`。

做法：主驱动在收集阶段登记每个输入单元的设备（src / token / AST），编译某单元时把它直接导入的、含泛型节点的依赖单元 AST 合并进当前 pool，使既有 `mono_expand` 的单态化 pass 能在调用点完成实例化并按既有路径发射实例。

## 本卡不做

- 不改 C11 前端（C11 把导入拍平进同一程序，本场景本就正确，作为双前端对照）。
- 不改 `.mtmi` 读写契约，不引入新的链接期元数据交换格式。
- 不做传递依赖的泛型模板合并（只合并直接导入单元；模板体内再调用其它单元的泛型另计）。
- 不改跨模块 trait 实现匹配（BUG-031，已由上一提交修复）。
- 不改 sret 跨单元返回契约（BUG-032 第二例，TC-0123 已修）。

## 授权

用户 `2026-12-22` 指令「当前有其它AI未完成的工作，继续开发」，承接 SESSION-20261222-03 下一步候选「处理 BUG-032 第一例」。

## 依据

- `.ai/bug-log.md` BUG-032 现象 1：`probe_use_mod.mtm` 用 L2 编译报 `tatum-link: error[LK005]: undefined symbol 'arena_alloc'`（模板仅在本单元登记，调用方单元未实例化/发射实例）。
- `docs/06-low-level-design.md` 泛型单态化契约：实例在调用点单元发射，符号名由模板名 + 类型实参规范名决定。
- `docs/03-requirements.md` FR-29（泛型单态化）、FR-33（分配器 trait 落地）；不变量 I-01/I-02/I-05/I-06/I-11。

## 变更级别与理由

L2：改 L2 发射前端（分单元编译的模板可见性）与主驱动的单元登记，不改语言语法、IR 与外部 ABI 契约。无需新 ADR（沿用 ADR-0028 单态化决策）。

## 允许改动的文件（白名单）

- L2 前端：`compiler/src/codegen_x64.mtm`
- 主驱动：`compiler/src/main.mtm`
- 测试：`tests/modules/`（新增被调库 + 调用方用例）、`tests/modules/test.ps1`
- 受控文档：`docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`
- 记录：`.ai/bug-log.md`（BUG-032）、本卡、`.ai/sessions/SESSION-20261222-04.md`

## 明确禁止

- 不得削弱既有 `tests/modules/` 与全量套件断言。
- 不得改 C11 前端与 `.mtmi` 契约。
- 不得写其它仓库；不得在未授权时 `git commit` / `git push`。

## 实现要点

1. `codegen_x64.mtm`：登记表补 `g_imp_unit`（输入单元下标）与 `mono_imp_add_dep`（清单模式的模块级依赖边）；`mono_imp_add` 内部深拷贝 src/token/AST，仅在 pool 含泛型节点时登记（所有权归登记表，`mono_imp_free` 释放）。
2. `mono_expand` 增加 `unit_idx` 形参：依赖集合由 `StructReg.imp_*`（无清单模式，按输入单元下标）与 `g_dep_*`（清单模式，按模块下标）两路给出；仅合并含泛型的直接依赖，按登记下标去重。
3. `main.mtm`：`collect_structs_from_file_mod` 增加 `unit_idx` 并在结构收集后登记；`compile_one_unit_mod` → `emit_unit_mod` 透传 `unit_idx`；清单依赖边登记；主流程加 `mono_imp_reset` / `defer mono_imp_free`。
4. 新增 `tests/modules/test_generic_cross_module`（run）：调用方 `import` 库，库导出泛型函数（含受约束 allocator 形态），断言具体输出。

## 测试计划

- 红阶段：`.\test.ps1 -Category modules -Compiler bootstrap\l2_stage3.exe -NoReport` 新增用例 FAIL（`undefined symbol`）；C11 对照通过。
- 绿阶段：modules 双前端全过；`.\bootstrap.ps1 -NoClean -Mode l2` 固定点一致；`.\verify.ps1 -Bootstrap` 全绿。
- 文档门禁：`check_docs.py` / `doc_version.py --check` 0 error。
