---
card_id: TC-0113
title: 修复 L2 函数指针参数含 pointer(T) 时错选重载与误计参数个数（BUG-023）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-21
related_fr: [FR-13]
related_adr: [ADR-0026]
related_task: [T-19]
---

# TC-0113 修复 L2 函数指针复合参数解析（BUG-023）

## 目标

修复 BUG-023：L2 自举前端把函数类型参数列表中的复合类型 `pointer(T)` 拆成多个 token 处理，导致重载取址**静默选中错误函数**，且间接调用参数个数按 token 计为 4。

具体：

1. `function(pointer(byte)): pointer(byte)` 的重载取址须选中 pointer 参数版本，与 C11 一致（以实际运行输出断言，不以"编译通过"断言）。
2. 该类型指针的间接调用参数个数须计为 1，不再报 `expects 4 argument(s), got 1`。
3. `fn_type_arg_tag` 对复合参数须给出 TY_PTR，与函数定义侧 `node_type_tag` 一致。
4. 双前端固定点（12 模块 SHA256）保持一致。

**本卡不做**：不改 C11 前端（其消歧正确）；不修 C11 用 `null` 字面量作 fp 实参时的类型推导差异（另记独立小问题）；不扩展 `ref(T)`/`mut ref(T)` 等其它复合参数类型；不改 IR/后端与调用约定。

## 授权

用户 `2026-12-21T21:30:00+08:00` 在下一步选项中明确选择「先修 BUG-023」，授权本卡开工。

## 依据

- `.ai/bug-log.md` BUG-023（已复核纠正，Open，中）。
- `docs/adr/0026-restricted-function-pointers.md`（Accepted）决策第 1/9 条：`function(T1, ...): R` 结构式签名匹配、C11 与 L2 同步。
- I-05 双前端同口径；I-06 正例断言具体值 + `compile_error` 负例。

## 加载的上下文

- [x] `.ai/bug-log.md` BUG-022/023
- [x] `.ai/task-cards/TC-0112-...`（前置修复）
- [x] `compiler/src/codegen_x64.mtm`：`fn_type_argc` 2365、`fn_type_arg_tag` 2376、`fn_type_matches_func` 3142 附近、间接调用检查 3831 起
- [x] `src/ir/irgen.c:1617-1660`（C11 参考口径）
- [x] `tests/functions/test.ps1`、`test_fp_overload_cast.mtm`

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（主修：参数 token 遍历与 tag 推导）
- `tests/functions/`（新增正例/负例、`test.ps1` 登记）
- `.ai/bug-log.md`（BUG-023 状态、C11 null 实参小问题记账）
- `.ai/task-cards/TC-0113-*.md`（本卡）
- `docs/plan/status.md`（若需登记实测数字）

## 明确禁止

- 不得改 `src/` 下 C11 前端代码。
- 不得改 IR 指令集、后端发射、调用约定。
- 不得削弱既有测试（尤其 `err_fp_overload_uncast`、`test_fp_overload_cast`）。
- 不得扩大到 `ref(T)`/`mut ref(T)` 等其它复合参数类型。
- 不得跳过门禁或手改 `results.json`。

## 复现证据（红阶段前）

```
# addr-only：C11 lea rax, matum_fn_pick__ov0（pointer 版本）
#             L2  lea rax, pick__ov_i32（int 版本）—— 静默错选
# 间接调用：L2 error: function pointer call expects 4 argument(s), got 1
```

根因：`ftp.b..ftp.c` 参数 token 区间中 `pointer(byte)` 占 4 个 token；
`fn_type_argc` 数非逗号 token 得 4；`type_tok_tag(pointer)` 得 TY_I32，
与 `pick(int)` 的 int 参数 tag 相等 → 错选。

## 实现要点

1. 在 `codegen_x64.mtm` 增加参数遍历辅助：跳过类型构造器的配对括号，遇到顶层逗号切分参数，返回每个参数的起止 token 区间。
2. 参数 tag 推导：`pointer` 后随 `(` 时返回 TY_PTR，其余沿用 `type_tok_tag`。
3. `fn_type_argc`、`fn_type_arg_tag`、`fn_type_matches_func` 的参数循环统一改用该遍历与 tag 推导。
4. 保持 ADR-0026 的"结构式精确匹配、无协变/逆变"语义：不按元素类型放宽比较（C11 亦只比 VarType 类别 TY_PTR）。
5. 改动 L2 codegen 后复验 `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点。

## 测试计划（先于实现填写）

- `tests/functions/test_fp_pointer_param.mtm`（正例，run）：`pick(pointer(byte)): pointer(byte)` 与 `pick(int): pointer(byte)` 重载；分配字节写 77，经 `cast(function(pointer(byte)): pointer(byte), address(pick))` 取址后调用，输出 `77`（若错选 int 版本则返回 null、解引用崩溃或输出不符）。
- `tests/functions/err_fp_pointer_param_count.mtm`（负例，compile_error）：目标类型 `function(pointer(byte), int): pointer(byte)`，现有重载均只有 1 个参数，双前端均须拒绝。
- 红阶段：C11 正例 exit=0；L2 错选（`lea pick__ov_i32`）且调用报 4 参数。
- 绿阶段：双前端正例输出 77；`test.ps1` 全绿；固定点一致；`verify.ps1` 全绿。

## 验收

- [x] 红阶段失败已记录（命令 + 证据）
  - C11 正例 exit=0；L2 正例 `function pointer call expects 4 argument(s), got 1`，修复前 `lea rax, pick__ov_i32`（静默错选）。
  - 负例双前端均拒绝：C11 `cannot take address of overloaded function 'pick'`，L2 `no overload matches function pointer type 'pick'`。
- [x] 绿阶段 `.\test.ps1 -Category functions -NoReport` → 20/20 全绿（正例 C11 输出 77）
- [x] `.\verify.ps1` → `VERIFY OK`，460/460 全绿，check_docs 0 error / 0 warning，doc_version 0 error（72 份版本锁文档）
- [x] `bootstrap` 固定点 12 模块 SHA256 一致；codegen（module 5）由 `B7489618…` 变为 `5A0235D3…`，其余 11 模块不变
- [x] 双前端正例均编译 exit=0；L2 修复后 `lea rax, pick__ov_p1_byte`（pointer 版本），与 C11 `matum_fn_pick__ov0` 对应；负例双端均拒绝
- [x] BUG-023 状态 `Open → Fixed`，汇总表同步；C11 误导性诊断另记 BUG-024（Open）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 完成记录

- **完成时间**：`2026-12-21T21:38:00+08:00`
- **状态**：`Completed`
- **验证**：`verify.ps1` VERIFY OK 460/460；functions 20/20；L2 bootstrap 固定点 12 模块一致。
- **实际改动**：`compiler/src/codegen_x64.mtm` 新增 `fn_type_param_last` / `fn_type_param_tag`，三处参数遍历统一按类型切分；`tests/functions/` 新增正/负例并登记 `test.ps1`；`.ai/bug-log.md` BUG-023 Fixed + BUG-024 Open；本卡。

## 偏离项

1. 负例双端诊断文案不同（C11 `cannot take address of overloaded function`，L2 `no overload matches function pointer type`），测试按 C11 运行口径断言；两者都正确拒绝，属既有诊断风格差异。
2. 按 ADR-0026 结构式精确匹配口径，只比 TY_PTR 类别、不比 pointee 元素类型；与 C11 的 VarType 比较一致，未放宽语义。
3. 未改 C11 前端；C11 用 `null` 字面量作 fp 实参时确实不匹配（`pointer(void)` vs `pointer(byte)`，符合设计），但诊断因静态缓冲区复用显示两个相同类型名，记入 BUG-024（Open）。
