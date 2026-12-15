---
card_id: TC-0081
title: L2 自举编译器模块编译期诊断与 parser 收口
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-17, FR-24]
related_adr: [ADR-0005]
related_task: [T-17]
---

# TC-0081 L2 自举编译器模块编译期诊断与 parser 收口

## 目标
让 `bootstrap\l2_stage3.exe` 在编译期（而非链接期）报告模块系统错误：循环导入、重复模块名、歧义符号、歧义导入别名、未定义符号；并收口 numeric module name 等 parser 边界。

## 依据（原文引用）
- FR-17 验收标准：「模块系统……私有符号跨模块访问报错」；用例「`modules/` 13 个用例通过（含循环导入、重复模块名、别名冲突、私有访问）」
- FR-24 验收标准：「诊断：编译失败写 stderr，含文件、行号与原因；退出码非 0」
- 设计章节：C 前端参考 `src/module.c` 的 `validate_module_names()`（336）、`load_module_imports()`（229，`circular import`）、`resolve_value_symbol()` 的 `ambiguous symbol`/`private` 分支（855–862）、别名冲突（691）

## 变更级别与理由
L2：`compiler/src/` 增加跨模块分析阶段与诊断发射，不改公开 CLI、不改不变量。需追踪矩阵更新。

## 加载的上下文
- [ ] AGENTS.md
- [ ] documents/03-requirements.md（FR-17 / FR-24）
- [ ] src/module.c（validate_module_names / load_module_imports / build_alias_table）
- [ ] tests/modules/test.ps1（诊断文案契约）
- [ ] compiler/src/main.mtm、parser.mtm、codegen_x64.mtm

## 允许改动的文件（白名单）
- `compiler/src/main.mtm`
- `compiler/src/parser.mtm`
- `compiler/src/codegen_x64.mtm`
- `documents/plan/status.md`（绿阶段统一升版）

## 明确禁止
- 不改 `tests/modules/` 用例与期望输出
- 不改 C 前端 `src/`
- 不把诊断推给链接器蒙混（必须编译期、带文件:行号）
- 不提交 git

## 实现要点
1. 在 `resolve_all_imports` 阶段建立跨模块符号视图：收集各模块的 `module name`、import 边（含 import 行号）、export 符号。
2. `circular import`：对 import 边做 DFS，在被导入侧（发起 import 的文件行号）报 `circular import`（对齐 `cycle_b.mtm:3`）。
3. `duplicate module name`：比较两个以上模块的 `module` 名，在后者 `module` 行报 `duplicate module name 'x'`。
4. `ambiguous import alias`：同一模块两个 import 解析出相同别名且指向不同模块时报 `ambiguous import alias 'x'`。
5. `ambiguous symbol` / `undefined symbol` / `private`：在符号解析处按 C 前端口径判定并带行号输出。
6. `numeric module name`：`module 123.alpha_x-1beta;` 的 `1beta` 被 lexer 当非法整数，需在模块名解析上下文放宽词法校验。
7. 修 BUG-019 跨模块全局赋值寻址（取符号地址而非当指针解引用），与 TC-0079 修饰共用链接名。
8. 保持 `-Mode l2` 固定点一致。

## 测试计划（先于实现填写）
- 涉及用例：`test_circular_import`、`test_duplicate_module_name`、`test_export_conflict`、`test_namespace_alias_conflict`、`undefined_ident`、`undefined_ident_in_expr`、`test_numeric_module_name`、`test_modules`、`test_struct_by_value_module`
- 红阶段命令与预期失败：`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category modules -NoReport`，当前这些用例或 exit=0 静默通过，或落到 `tatum-link: LK004/undefined`，或运行时 AV

## 验收
- [ ] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致
- [ ] 上述 9 条用例转绿（逐条核对诊断文案与退出码）
- [ ] `modules` 套件整体 20/20
- [ ] `compiler_pkg` 17/17、`basics` 11/11 无回归
- [ ] `.\verify.ps1` 全绿
- [ ] 受控文档 `status.md` 已 bump
- [ ] BUG-019 状态更新为 Fixed
- [ ] 提示音：done / attention

## 需要同步的文档
- [ ] `documents/07-traceability.md` FR-17 / FR-24 行
- [ ] `documents/plan/status.md`

## 实际改动 / 偏离项（进行中，2026-12-15T22:35:00+08:00）
- 状态仍 Draft（未满足全卡验收，仅部分诊断落地）。依赖澄清：`circular import` / `duplicate module name` 两项不依赖 TC-0079/0080，已在 `resolve_all_imports` 先行实现；`ambiguous` / `undefined symbol` / 符号修饰仍依赖 0079/0080。
- 已落地（白名单内 `compiler/src/main.mtm`，未提交）：
  - 新增 `path_find_index()`：路径→输入索引映射。
  - 循环导入检测：父指针祖先链（`in_parent[64]`），import 目标若为其祖先则在发起侧报 `circular import`（对齐 module.c state==1）。
  - 重名模块检测：`extract_module_name()` 从 token 流取 `module`/`namespace` 声明名，`module_name_eq()` 两两比对，报 `duplicate module name '<name>'`（对齐 validate_module_names）。
  - 实测 `test_circular_import`、`test_duplicate_module_name` 诊断文案与期望逐字匹配；modules 4/20 → 6/20；L2 8 模块固定点一致。
- 踩坑记录：Matum 局部数组（如 `i32[64]`）不支持指针算术（`arr + i` 语义异常），必须用下标 `arr[i]`；`address(arr[i])` 仅固定索引 `[0]` 可靠，动态索引用局部标量接收再写回。这是 duplicate 检测一度静默失效的根因。
- 未完成：ambiguous symbol / ambiguous import alias / undefined symbol / numeric module name / legacy dot / pointer(a.Point) / BUG-019；modules 目标 20/20 未达成。
- 偏离：`verify.ps1` 全绿只反映 C 前端 `build/matumc.exe`，不作为本卡（L2 编译器）的验收证据；L2 验收用 `test.ps1 -Compiler bootstrap\l2_stage3.exe` + `bootstrap.ps1 -Mode l2`。

### 第二批（同日 22:32，未提交）
- **`undefined symbol` 落地**（白名单内 `codegen_x64.mtm`）：新增 `is_known_bare_ident()`（函数名/枚举常量/外部数据/模块符号任一命中即放行），在 `emit_expr` 的 IDENT fallback 报 `undefined symbol '<name>'`。`undefined_ident`/`undefined_ident_in_expr` 转绿，modules **6/20 → 8/20**。
- **修复 SESSION-06 引入的库符号 private 误报回归**（白名单内 `main.mtm`）：`in_is_lib[64]` + `in_parent[64]` 标记 prelude/bare-import 库文件，`in_mods` 分配时置 -1，`check_cross_mod_vis` 不再误判库私有符号。arrays 3/4→4/4、memory 2/5→5/5。
- 实测：modules 8/20；核心零回归（compiler_pkg 17/17、basics 11/11、multimod 8/8、datatypes 35/35、class 16/16、asm 12/12、functions 8/8、io 3/3、strings 2/2）；L2 8 模块固定点一致。
- 卡状态仍 Draft（modules 未 20/20）；剩余：ambiguous symbol/alias、numeric module name、legacy dot、pointer(a.Point)、BUG-019。
