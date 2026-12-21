---
card_id: TC-0123
title: L2 跨单元外部函数返回契约解析（无别名 import 的结构体按值返回 sret，BUG-032 前半）
level: L2
status: Done
owner: funnyddq
created: 2026-12-22T07:30:00+08:00
related_fr: [FR-13, FR-17, FR-33]
related_adr: [ADR-0028, ADR-0034, ADR-0035]
related_task: [TC-0122]
---

# TC-0123 L2 跨单元外部函数返回契约解析（BUG-032 前半）

> **状态：Done**（2026-12-22）。原授权：用户指令「继续开发」，按 TDD 推进。

## 目标

修复 BUG-032 的第二例：L2 多单元编译中，不加模块别名（`import "lib"` 后直接调用导出函数）调用导入模块中按值返回结构体的函数时，调用点拿不到被调函数的返回类型契约，按普通单参约定传参，被调函数却按隐藏 sret 约定取参，运行段错误。

根因在 `compiler/src/codegen_x64.mtm` 的 `resolve_func_call`：无别名限定的调用只扫描本单元 `fn_local_count` 以内的函数；导入单元的函数只以 `StructReg` 派生的外部表项（`fn_offs < 0`，索引不小于 `fn_local_count`）存在，名字解析落空返回 `-1`，随后走 `emit_call` 兜底外部符号分支，`resolved_fi < 0` 使 `has_sret` 保持 0，`expr_struct_idx` 与 `expr_type_tag` 拿不到返回类型。

本卡让无别名限定的跨单元调用与本地调用走同一套返回契约：本地无同名函数时，在 `StructReg` 派生的外部函数表里按名解析唯一命中项并返回其表项索引，`has_sret`、sret 槽位尺寸、返回结构体索引、返回类型标签、must_use 与 `ab_fn_sym` 符号发射全部复用既有 `resolved_fi >= 0` 路径。

## 本卡不做
- 不做导出泛型的跨单元实例化（BUG-032 第一例，另开 ADR/卡）。
- 不做跨模块 trait 实现匹配（BUG-031）。
- 不改别名限定调用（`alias::f`）的既有解析路径。
- 不改 C11 前端（C11 把导入模块拍平进同一程序，本场景本就正确，作为双前端对照）。

## 授权

用户 `2026-12-22T07:21:52+08:00` 指令「继续开发」，承接 `SESSION-20261222-02.md` 下一步候选（处理 BUG-031/032）。

## 依据

- `.ai/bug-log.md` BUG-032 现象 2：「调用方 `let b: Box = make(7);` 编译链接成功但运行段错误（生成汇编显示调用方按普通单参约定 `mov rcx, 7` 调用，被调方 `make` 把 `rcx` 当隐藏 sret 指针、`rdx` 当 `v`，返回写向非法地址）。同型结构体按值传参与标量返回正常。」
- `docs/06-low-level-design.md` 调用约定表：「结构体按值返回 | 隐藏 sret 指针作为第 0 个整数参数，返回时 `RAX` = 该地址 | 同左」——契约对跨单元调用同样适用。
- `docs/03-requirements.md` FR-17（模块系统）、FR-13（函数调用约定与 sret）；FR-33 剩余面受 BUG-032 阻断，本卡先清除跨单元返回契约这一半。
- 不变量：I-01/I-02/I-03/I-05/I-06/I-11。

## 变更级别与理由

L2：改 L2 发射前端的调用点解析，不改语言语法、IR 与外部 ABI 契约（sret 约定本来就是既有契约）。无需新 ADR。

## 允许改动的文件（白名单）

- L2 前端：`compiler/src/codegen_x64.mtm`
- 测试：`tests/modules/ret_byvalue_lib.mtm`、`tests/modules/test_struct_return_cross_module.mtm`、`tests/modules/test.ps1`、`tests/modules/meta.json`
- 受控文档：`docs/03-requirements.md`（FR-17 / FR-33 行）、`docs/06-low-level-design.md`（调用约定 / 跨单元解析）、`docs/07-traceability.md`（对应行）
- 记录：`.ai/bug-log.md`（BUG-032）、`.ai/task-cards/TC-0123-*.md`、`.ai/sessions/SESSION-20261222-03.md`、`.workbuddy/memory/2026-12-22.md`

## 明确禁止

- 不得实现跨单元泛型模板实例化，或改动 `.mtmi` 读写契约。
- 不得改跨模块 trait 实现匹配（BUG-031）。
- 不得改 C11 前端、库模块语法或调用约定本身。
- 不得削弱既有 `tests/modules/` 用例断言。
- 不得写其它仓库；不得在未授权时 `git commit` / `git push`。

## 实现要点

1. `compiler/src/codegen_x64.mtm` 新增 `resolve_extern_sr_func(cg, off, len)`：扫描 `[cg.fn_local_count, cg.fn_count)` 的派生外部表项（`fn_owner_sidx < 0` 且 `fn_nodes < 0`），用 `fn_name_eq` 按名比对；恰好 1 条命中返回该索引，0 条或多条（跨模块同名冲突）返回 `-1`，保持既有兜底路径。
2. `resolve_func_call` 在本地无同名函数（`overload_count == 0`）时改调该辅助函数；命中则返回表项索引，使 `has_sret`（`fn_ret_sidx >= 0 && fn_ret_ptr_depth == 0`）、sret 槽位尺寸、`expr_struct_idx` / `expr_type_tag` 与 `ab_fn_sym` 符号发射全部复用本地函数路径。
3. 新增 `tests/modules/test_struct_return_cross_module`：无别名 `import "ret_byvalue_lib.mtm"`，覆盖跨单元结构体按值返回直接初始化局部、结构体按值传参并返回结构体、返回结构体作为另一次调用的实参三条路径，断言具体字段值。
4. 复跑 L2 自举固定点（12 模块 SHA256 一致）与门禁。

## 测试计划

- 新增 1 条 `run` 用例（`tests/modules/test_struct_return_cross_module`），`tests/modules/` 套件 18 到 19 条。
- 红阶段：`.\test.ps1 -Category modules -Compiler bootstrap\l2_stage3.exe -NoReport` 新增用例 FAIL（运行段错误 exit 139）；C11 对照通过。
- 绿阶段：同命令 L2 19/19、C11 19/19；`.\verify.ps1` 全绿；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块一致；`.\verify.ps1 -Bootstrap` 全绿。

## 完成记录

- **完成时间**：2026-12-22T07:55:05+08:00
- **改动**：
  1. `compiler/src/codegen_x64.mtm`：`StructReg` 补 `m_ret_elem_size` 字段（初始化/释放/收集）；`CodegenCtx` 函数表补 `fn_ret_elem_size`（导入外部函数时从 `use_sr` 复制而非硬编码 8）；新增 `resolve_extern_sr_func(cg, off, len)` 扫描 `[fn_local_count, fn_count)` 区间，匹配 `fn_owner_sidx<0 && fn_nodes<0` 的外部表项，用 `fn_name_eq` 按名唯一命中返回索引；`resolve_func_call` 本地无匹配时改调该辅助函数，复用本地函数的 sret/返回类型路径（`has_sret`/sret 槽位尺寸/返回结构体索引/返回类型标签/`ab_fn_sym` 符号发射）。
  2. 测试：新增 `tests/modules/ret_byvalue_lib.mtm`（被调方库，导出 `make_box`/`bump` 按值返回 Box）、`tests/modules/test_struct_return_cross_module.mtm`（无别名 import 调用方，覆盖直接初始化/结构体传参返回/嵌套调用三条路径）；`tests/modules/test.ps1` 登记 1 条 `run` 用例（期望输出 `3\n5\n7\n13\n11\n22`）。
  3. 文档：`docs/03-requirements.md`（FR-33 行）、`docs/06-low-level-design.md`（类型契约行）、`docs/07-traceability.md`（FR-33 行）把 BUG-032 引用改为「第二例已修复、第一例仍 Open」；版本各 +0.1。
  4. 记录：`.ai/bug-log.md` BUG-032 标注第二例已修复、修法更新为 `resolve_extern_sr_func` 方案、状态保留 `Open`（第一例导出泛型仍开放）。
- **验证**：
  - 红阶段：`.\test.ps1 -Category modules -Compiler bootstrap\l2_stage3.exe -NoReport` 新增用例 FAIL（运行段错误 exit 139），C11 对照通过。
  - 绿阶段：modules 套件双前端 21/21；`.\verify.ps1 -Bootstrap` 全绿——C11 476/476、L2 全量 405/405、L2 自举 12 模块 SHA256 一致、`VERIFY OK`。
  - 文档门禁：`python tools/check_docs.py` 0 error、`python tools/doc_version.py --check` 0 error。
- **状态**：Done
