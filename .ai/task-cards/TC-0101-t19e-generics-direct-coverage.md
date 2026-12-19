---
card_id: TC-0101
title: T-19e 泛型直接覆盖（跨编译单元实例符号确定性 + 实参无法推断负例 + L2 泛型函数单态化对齐）
level: L2
status: Done
owner: funnyddq
created: 2026-12-19
related_fr: [FR-31]
related_adr: [ADR-0028]
related_task: [T-19]
---

# TC-0101 T-19e 泛型直接覆盖：消除 TC-0099 §11 偏离项

## 1. 目标

把 TC-0099 §11 偏离项 1、2 从「间接覆盖」升级为「直接断言」：

1. 跨编译单元实例符号确定性：新增汇编符号断言用例，直接检查泛型函数实例符号 `base__T<8hex>` 的文本值、两次编译一致性、不同源文件一致性；不再依赖固定点与实例复用间接说明。
2. 实参无法推断负例：新增 `compile_error` 用例；C11 与 L2 双前端必须对「类型参数无法由实参确定」的泛型调用报固定文案 `cannot infer type arguments for generic function`。
3. 实现缺口：TC-0099 收口时 L2 自举前端只对参数化类型模板做了名字改编，泛型函数仍按未改编原名发射（`call id`），与 C11 的 `__T<8hex>` 实例符号不一致。本卡按 I-05 锁步补齐 L2 泛型函数单态化（实参推断、实例克隆与类型参数替换、调用点改写、`__T<8hex>` 符号、无法推断诊断）。

## 2. 依据（原文引用）

- FR-31：`type` 参数化类型别名与泛型函数；类型实参用方括号仅限类型位置，值位置无 turbofish（实参推断或局部标注）；`irgen` 阶段单态化展开，实例符号 `__T<hash>`（类型实参规范串 FNV-1a 32 位、8 位小写十六进制），确定性、无 RTTI、零运行期分配。验收：`tests/generics/` 正例（含跨模块实例符号确定性）与 `compile_error` 负例（类型实参不匹配、实参无法推断、turbofish 位置非法）；C11 与 L2 双前端一致。
- ADR-0028（Accepted）决策 4/6/7：`irgen` 阶段单态化、实例符号规范串 FNV-1a 32 位 8 位小写十六进制、确定无路径无时间戳。
- TC-0099 §11 偏离项 1：未单列「跨模块实例符号确定性」与「实参无法推断」专例。

## 3. 变更级别与理由

L2：改语言错误行为（新增无法推断诊断）、L2 代码生成（泛型函数单态化），并新增测试断言类型；ADR-0028 已 Accepted，授权充分。双前端同步（I-05）不可拆分。

## 4. 加载的上下文

- `documents/adr/0028-monomorphized-generics.md`
- `documents/03-requirements.md` FR-31
- `src/ir/irgen.c`（C11 泛型函数推断/实例化）
- `compiler/src/codegen_x64.mtm`（L2 单态化 pass、函数表与调用解析）
- `compiler/src/parser.mtm` / `compiler/src/ast.mtm`（泛型 AST 元数据）
- `.ai/task-cards/TC-0099-t19-monomorphized-generics.md` §9/§11

## 5. 允许改动的文件（白名单）

- `src/ir/irgen.c`（C11：未见类型参数 → 无法推断诊断）
- `compiler/src/codegen_x64.mtm`（L2：泛型函数单态化 + 无法推断诊断 + 混合使用 ext src 的路径修正）
- `compiler/src/main.mtm`（L2：`-S -c <asm>` 与 C11 CLI 对齐，供统一断言调用）
- `tests/scripts/test_runner.ps1`（新增 `asm_expect` 用例类型）
- `tests/generics/`（新增 `err_infer_type_arg.mtm`、`test_generic_symbol_a.mtm`、`test_generic_symbol_b.mtm`；更新 `test.ps1`）
- `compiler/src/parser.mtm`（泛型函数返回类型为 `T` 时不覆盖模板标记 `gen_role=3` / `gen_tok_first`）
- 受控文档与记录：`documents/07-traceability.md`、`documents/plan/status.md`、`documents/plan/roadmap.md`、`.ai/task-cards/TC-0099-t19-monomorphized-generics.md`

## 6. 明确禁止

- 不引入 RTTI、虚表、动态分发、trait、const 泛型、可变参数泛型、turbofish。
- 不改普通（非泛型）函数与既有 `__T<hash>` 规范串算法；不改 C11 `matum_fn_` 前缀或 L2 无前缀的既有命名差异（只锁步语言行为与 `__T<8hex>` 后缀）。
- 不实现跨模块实例去重与 `.mtmi` 内联（ADR-0028 决策 5 后续项）。
- 不触碰无关套件。

## 7. 实现要点

1. 红阶段：
   - `tests/scripts/test_runner.ps1` 增加 `asm_expect`：以 `-S -c <tmp.asm>` 编译两次（不同临时 asm 路径），断言 `ExpectAsm` 每个模式在两次产物中都出现且次数 ≥ `ExpectAsmMin`，并断言两次提取的 `__T<8hex>` 符号集合一致。
   - `tests/generics/test_generic_symbol_a.mtm`、`_b.mtm`：两个独立编译单元各自定义并调用 `function id[T](x: T): T` 与 `id(42)`，断言 `id__Tcaa7f4a5`（`FNV-1a("i32") = 0xcaa7f4a5`）。
   - `tests/generics/err_infer_type_arg.mtm`：`function probe[T](): i32` 无参调用，期望 `cannot infer type arguments for generic function`。
2. C11：`infer_type_args()` 循环后检查 `seen[k]`，任一未见返回 NULL，由 `instantiate_generic_function()` 报固定文案。
3. L2 `-S -c`：mode==1 时优先使用 `c_buf`（`-c` 指定路径），否则沿用 `-S <out>` 位置参数。
4. L2 泛型函数单态化（在 `mono_expand` 内、函数表构建之前）：
   - 收集 `gen_role==3` 模板（名字区间、类型参数 token 区间、模板节点）。
   - 遍历程序函数内调用点：callee 为标识符且匹配模板名；按模板形参与实参表达式推断类型实参（整数字面量→`i32`、字符串→`String`、标识符→所在函数参数/局部声明的类型 token 经 `mono_canon_name` 归一）；未见类型参数报 `cannot infer type arguments for generic function`，同一参数冲突报 `conflicting inferred types for generic parameter`。
   - 生成规范类型 token（写入扩展名池）与 `base__T%08x` mangled token；按 mangled 区间去重。
   - 克隆模板函数 AST（参数、返回类型、函数体局部/表达式/语句递归），把类型 token 区间等于模板类型参数的各处替换为具体类型 token，函数名改为 mangled token，清除 `gen_role`；作为新函数节点挂入 program 子链，随后由既有函数表收集与发射流程正常发射。
   - 改写调用点 callee 的文本区间到 mangled token，`resolve_func_call` 按名解析到实例。
   - 无泛型节点时 `mono_expand` 仍立即返回原 src，固定点零影响。
5. L2 扩展 src 后，`emit_unit_mod` 内部后续以 `src` 为基准的比较（如 `main` 判断、重载判等）统一指向扩展缓冲。

## 8. 测试计划（TDD）

- 用例：
  - `generics/test_generic_symbol_a`（`asm_expect`，`ExpectAsm=@("id__Tcaa7f4a5")`，`ExpectAsmMin=2`）
  - `generics/test_generic_symbol_b`（`asm_expect`，同上，不同源文件）
  - `generics/err_infer_type_arg`（`compile_error`，`ExpectErrors="cannot infer type arguments for generic function"`）
- 红阶段命令与预期：
  - `.\test.ps1 -Category generics -NoReport`：C11 `err_infer_type_arg` 失败（当前静默编译通过）；符号两条应通过（C11 已实现）。
  - `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category generics -NoReport`：3 条新增全部失败（L2 未改编泛型函数符号、未报无法推断）。

## 9. 验收

- [x] 红阶段：先写用例并看到双前端失败（C11 `.\test.ps1 -Category generics -NoReport` 8/9，仅 `err_infer_type_arg` 失败；L2 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category generics -NoReport` 6/9，`err_infer_type_arg`/`test_generic_symbol_a`/`test_generic_symbol_b` 失败）
- [x] 绿阶段：双前端 `generics` 套件 9/9 全绿（C11 `build/matumc.exe`、L2 `bootstrap/l2_stage1.exe`、`bootstrap/l2_stage3.exe` 均 9/9）
- [x] 根 `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点 12 模块一致
- [x] `.\verify.ps1` 全绿（**407/407 `VERIFY OK`**）
- [x] TC-0099 §9/§11 偏离项已消除并记录本卡编号
- [x] 受控文档同步且版本按门禁要求各升一轮（`07-traceability.md` 0.38→0.39、`plan/roadmap.md` 0.53→0.54、`plan/status.md` 0.112→0.113）
- [x] 提示音：done

## 10. 需要同步的文档

- `documents/07-traceability.md` FR-31 行（补直接覆盖证据）
- `documents/plan/status.md` §1/§7（新测试数字与变更记录）
- `documents/plan/roadmap.md` T-19 条目（测试数 6→9、全量 404→407、TC-0101 直接覆盖）
- `.ai/task-cards/TC-0099-t19-monomorphized-generics.md` §9/§11（偏离项消除）

## 11. 实际改动/偏离项

**改动文件**：
- `src/ir/irgen.c`：`infer_type_args()` 循环后检查每个类型参数 `seen[k]`，未见则释放并返回 NULL，由 `instantiate_generic_function()` 报 `cannot infer type arguments for generic function`。
- `compiler/src/parser.mtm`：`parse_type_into()` 在模板函数（`gen_role=3`）返回类型为 `T` 时不再把 `gen_role` 覆写为 5、`gen_tok_first` 覆写为参数下标——此前 `function id[T](x: T): T` 的模板标记被返回类型 `T` 覆盖，导致 L2 收集不到泛型函数模板（无参 `probe[T](): i32` 不受影响，故此前红/绿阶段暴露不到）。
- `compiler/src/main.mtm`：`-S` 模式支持 `-c <asm>` 输出路径（优先 `c_buf`），与 C11 CLI 对齐；`test_runner.ps1` 的 dump 采集与 `asm_expect` 统一使用 `-S -c <path>`。
- `compiler/src/codegen_x64.mtm`：新增泛型函数单态化区块（全局模板/实例/结果类型表，环境表 `g_fe_*`）；`mono_expand()` 增加 `prog` 参数并在尾部调用 `mono_expand_funcs()`；`emit_unit_mod()` 保存 `orig_src` 并把局部 `src` 指向扩展缓冲，保证后续以 `src` 为基准的名称/`main`/重载比较对合成 token 有效。
  - 推断覆盖：整数字面量→`i32`、字符串→`String`、浮点→`f64`、单目负号字面量→`i32`、当前函数形参/已声明局部（`ptr_depth=0` 且非数组）经 `mono_canon_name` 归一、嵌套泛型调用结果（内层先处理并记录返回类型 token）。
  - 实例化：按 mangled 名去重；克隆模板函数 AST（参数/FUNC_DEF 返回类型/BLOCK 语句/CALL 实参及全部表达式节点，替换 `type_tok`/`elem_tok` 中匹配模板类型参数 token 区间者，清除 `gen_role`），追加到 program 子链由既有函数表收集与发射；调用点 callee 文本区间改写为 mangled token。
- `tests/scripts/test_runner.ps1`：新增 `asm_expect` 用例分支。
- `tests/generics/`：新增 `err_infer_type_arg.mtm`、`test_generic_symbol_a.mtm`、`test_generic_symbol_b.mtm`，`test.ps1` 登记 3 条（`ExpectAsm=@("id__Tcaa7f4a5")`、`ExpectAsmMin=2`）。

**证据**：
- 红阶段：C11 generics **8/9**（`err_infer_type_arg` FAIL，实际静默编译通过）；L2 stage3 generics **6/9**（`err_infer_type_arg`、`test_generic_symbol_a`、`test_generic_symbol_b` FAIL，实际汇编仅 `call id` 无 `id__T...`）。
- 绿阶段：C11 generics **9/9**、L2 stage1 **9/9**、L2 stage3 **9/9**；C11 汇编 `matum_fn_id__Tcaa7f4a5`、L2 汇编 `id__Tcaa7f4a5`（公共后缀一致）。
- 固定点：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → `native L2 bootstrap OK (12 modules)`，`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`。
- 全量：`.\verify.ps1` → **407/407 `VERIFY OK`**，文档三道门禁 0 error。

**偏离/限制**：
1. L2 泛型函数实参推断目前限于标量/字符串字面量、单目负号字面量、标量局部与形参、嵌套泛型调用结果；结构体字面量/字段访问/指针或数组实参不推断（按 `cannot infer type arguments for generic function` 报错）。C11 侧 `expr_type_cx` 覆盖面更广；后续如需完整锁步应补结构体/字段实参推断（本轮直接覆盖用例未要求，记此不代表已对齐）。
2. L2 克隆模板函数体时若体内出现带类型参数的参数化类型使用点（`gen_role=2`，如 `Box[T]` 局部变量），类型参数 token 的替换不会重写该节点保存的方括号区间；本轮用例未覆盖，属已知边界。
3. `tests/generics/test_generic_symbol_a/b` 以「两个独立编译单元各自定义并实例化同名同型实参的泛型函数」作为跨编译单元确定性证据，不涉及跨模块实例去重或 `.mtmi`（ADR-0028 决策 5 仍为后续项）。
4. L2 普通函数符号无 `matum_fn_` 前缀而 C11 有，属既有双前端命名差异；直接覆盖断言的是公共 `__T<8hex>` 后缀与 base 名，未改动该差异。
5. **未执行 `git commit`**（待用户授权）。提示音：done。
