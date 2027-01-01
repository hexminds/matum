---
card_id: TC-0153
title: T0 ①：带负载枚举的聚合负载（构造复制、match 绑定/聚合臂结果、? 传播）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-34, FR-33]
related_adr: [ADR-0048, ADR-0037, ADR-0038, ADR-0039]
related_task: [T-16]
---

# TC-0153 T0 ①：带负载枚举的聚合负载（构造复制、match 绑定/聚合臂结果、? 传播）

> **状态：Done（2026-12-25；ADR-0048 Accepted，C11 与 L2 双前端同步落地，见文末「实际改动 / 偏离项」）。**

## 目标

按 `docs/adr/0048-aggregate-payload-match-and-question-mark.md`（Accepted）与
`docs/plan/type-system-and-utf8-plan.md` §5 T0 ①，为 C11 前端（`src/ir/irgen.c` 等）与 L2
自举前端（`compiler/src/codegen_x64.mtm` 等）同步补齐带负载枚举的聚合负载支持：

1. 聚合负载构造/复制的正确性：`struct`/`Str`/`Slice`/`CStr`/`enum`（tagless + 带负载）实参
   按布局尺寸整块复制到负载区，并校验名义类型名一致；
2. `match` 绑定聚合负载（按值复制到隐藏局部、绑定带 `struct_name`、预览类型推断可用）；
3. `match` 臂结果为聚合（臂间 `(VarType, 名)` 统一、结果槽整块写入、表达式求值为槽地址）；
4. `?` 在聚合 `Ok`/`Err` 负载上的传播（`Ok` 取负载字段地址继续、`Err` 整块复制早退、
   `defer` LIFO 与 `#[must_use]` 正交不变）；
5. 迁移两条既有聚合负例为新行为正例，并补齐负例覆盖。

## 依据（原文引用）

- **ADR-0048**（Accepted，2026-12-25 用户批准）：决策 1～8（聚合类型范围；构造复制；`match` 绑定；
  聚合臂结果；`?` 传播；诊断显示；双前端；既有负例迁移）。
- **计划 T0 ①**（`docs/plan/type-system-and-utf8-plan.md` §5）：「放开带负载 `enum`/`match`/`?`
  对聚合负载（`struct`/`Str`/`Slice`/嵌套 `enum`）的绑定与传播」，验收「内核可直接表达
  `Result(Str, StringError)`、`Result(Slice(u8), AllocError)`」。§8 T1b 待 T0 ①。
- **ADR-0037**：判别位 `i32` + 负载 union 布局、`enum_payload_layout`、sret 按值返回；
  本卡不改布局/ABI。
- **ADR-0038 / ADR-0039**：`match` 语法/穷尽性/标量结果限制、`?` 形状识别/Err 早退/defer
  LIFO 与诊断文案；本卡按 ADR-0048 解除聚合限制，其余不变。
- **I-05**（双前端一致 + 固定点）、**I-06**（正负用例与诊断片段）、**ADR-0030 / ADR-0032**
  （core/memory 零堆与 `unsafe` 边界）。

## 变更级别与理由

**L2**：语言行为变更（`match`/`?` 接受聚合负载与聚合臂结果、构造复制修正），跨 C11 与 L2
两个前端、涉及 IR 降级与测试套件，需新 ADR（ADR-0048）与追踪矩阵更新；不改宪章不变量、
不新增 IR 指令、不改调用约定/布局。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md §5、docs/03-requirements.md（FR-33 / FR-34）
- [x] docs/adr/0048-aggregate-payload-match-and-question-mark.md（Proposed）
- [x] docs/adr/0037-result-s1-payload-enum.md、0038-result-s2-match.md、0039-result-s3-question-mark.md
- [x] docs/plan/type-system-and-utf8-plan.md §5 / §8
- [x] src/ir/irgen.c（`match_type_is_scalar`、`lower_match_expr`、`lower_question_expr`、
      `emit_enum_payload_writes_at`、`expr_struct_name_cx`）、src/backend/x64_ir.c（`IR_STORE_IND`）
- [x] compiler/src/codegen_x64.mtm（`enum_payload_node_size`、`register_enum`、
      `enum_payload_arg_ok`、`emit_enum_payload_arg`、`emit_enum_ctor_to`、match/`?` 段）
- [x] tests/generics/test.ps1、err_match_aggregate_payload.mtm、err_qmark_aggregate_payload.mtm、
      test_match_multi_payload.mtm、test_match_result.mtm、test_qmark_*.mtm
- [x] docs/design/memory.md（T1b `str_slice_checked` 目标签名）、tests/memory/

## 允许改动的文件（白名单）

- `src/ir/irgen.c`、`src/ast.h`、`src/ast.c`、`src/parser.c`（仅聚合负载所需字段/解析辅助）
- `compiler/src/codegen_x64.mtm`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`
  （仅聚合负载所需）
- 若既有 IR 指令无法表达整块复制或后端缺字段：`src/ir/*.c`、`src/backend/x64_ir.c`、
  `src/backend/backend_8086.c`（仅明确复用/补齐 `IR_STRUCT_COPY` 等，需在偏离项说明）
- `tests/generics/**`（新增正负例、迁移 `err_match_aggregate_payload` /
  `err_qmark_aggregate_payload` 条目，`test.ps1` 登记）、`tests/memory/**`（若加 T1b 前置位）
- 受控文档：`docs/06-low-level-design.md`（如需补类型/诊断契约）、
  `docs/07-traceability.md`、`docs/plan/type-system-and-utf8-plan.md`、`docs/plan/status.md`、
  `docs/adr/0048-*.md`（落地记录）、`docs/adr/0038-*.md` / `docs/adr/0039-*.md`（状态段加扩展注）
- `.ai/task-cards/TC-0153-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 未获 ADR-0048 `Accepted` 前不得开工改代码/测试断言。
- 不得删除或弱化既有测试：两条聚合负例迁移为**等价正例**（同一源码改断言运行输出），
  不得删用例；其余既有负例断言保持。
- 不得改变 ADR-0037 的 enum 布局/对齐/sret 约定与标量负载既有行为。
- 不得新增 IR 指令、运行时 helper 符号、堆分配、RTTI、平台 `#ifdef` 或平台方言到 `src/ir/`。
- 不得把 `TYPE_STRING`/数组/嵌套模式/OR 模式/guard/8086 后端纳入本卡。
- 不得改 `src/lib/alloc.mtm` 的 `Result` 别名；不得改 `src/lib/memory.mtm`（T1b 另卡）。
- 未获许可不得 `git commit` / `git push`。

## 实现要点

1. C11 `emit_enum_payload_writes_at`：聚合负载实参按 `enum_payload_layout` 得 `sz`，用
   `IR_STRUCT_COPY`（源为 `lower_struct_base(arg)`，目的为 `addr + off`）复制；标量保持
   `convert_to + IR_STORE_IND`；构造参数类型校验已经按 `enum_payload_type_match` 比对名。
2. C11 `match`：
   - 校验循环移除对 `TYPE_STRUCT`/`TYPE_ENUM` 的拒绝（保留 `TYPE_STRING`/数组/`void` 拒绝）；
   - 预览绑定与真实绑定都写 `struct_name`（来自 `variant_payload_struct_names[vidx][j]`），
     `TYPE_STRING` 负载不放开；真实绑定聚合用 `IR_STRUCT_COPY` 到带 `struct_name` 的隐藏局部；
   - 臂结果统一改为 `(VarType, struct/enum 名)`：标量整数沿用宽度统一，聚合要求名相同，
     否则沿用 `match arm type mismatch` 文案（类型显示含名）；结果槽按统一类型/名分配，
     聚合臂复制、标量 arm store；末尾聚合返回结果槽地址，并实现
     `expr_struct_name_cx(AST_MATCH)`（预览首臂 / `node->var_type` 旁路）。
3. C11 `?`：移除 `TYPE_STRUCT`/`TYPE_ENUM` 拒绝（保留 `TYPE_STRING`/数组）；`t_err` 与
   `fn_t_err` 比较加名义名；Err 聚合用 `IR_STRUCT_COPY` 写返回枚举负载；Ok 聚合返回隐藏
   `qres` 副本中 `Ok` 负载字段地址；`expr_struct_name_cx(AST_QUESTION)` 由 scrutinee 枚举
   的 `Ok` 负载名导出；`node->var_type = t_ok`。
4. C11 SSA：检查新增 `IR_STRUCT_COPY` 路径在 SSA 打开函数中的行为；必要时按既有规则退出
   SSA 或补标注，但不得改变运行语义；`--ssa` 不崩溃、不自相矛盾。
5. L2 `codegen_x64.mtm`：
   - `enum_payload_arg_ok` 增加聚合名义名比较（结构体名/枚举名）；
   - `emit_enum_payload_arg` 对聚合做内联 `memcpy` 式逐 8/4/1 字节复制到 `[r11 + off]`
     （源地址取实参值地址），标量分支保持；
   - match 校验/预览/绑定复制/臂结果统一/结果槽地址、`?` 的 Err 复制与 Ok 地址与 C11 对齐，
     诊断文案逐字一致；`expr_struct_name`/类型名显示补聚合名。
6. 测试迁移与新增（见下）；双前端各跑 `tests/generics`、`memory`、`freestanding`，
   全量 `verify.ps1` 与 `bootstrap.ps1 -NoClean -Mode all`。

## 测试计划（先于实现填写）

- 新增正例（`tests/generics/test_*.mtm`，C11 + L2）：
  - `test_aggregate_payload_struct`：结构体负载构造 → `match` 绑定读回字段、多字段/多负载变体；
  - `test_aggregate_payload_str`：`Result(Str, StringError)` 构造 → `match Ok(s)` 读 `ptr`/`length`；
  - `test_aggregate_payload_nested_enum`：嵌套带负载 enum 与 `Slice(u8)` 负载；
  - `test_match_aggregate_result`：`match` 臂结果为 `Str`/结构体，用于初始化、赋值、按值传参、返回、字段访问；
  - `test_qmark_aggregate_payload`：`Ok(Str)` 取回继续、`Err(聚合)` 早退复制载荷并执行 `defer` LIFO；
  - T1b 前置位（在 `tests/memory/` 或 generics）：`str_slice_checked(s, start, end): Result(Str, StringError)`
    按 ADR-0048 能力编译并运行（不实现 memory.mtm API 本体，除非单开卡）。
- 新增 `compile_error` 负例（断言诊断片段）：
  - `err_match_aggregate_result_mismatch`（不同结构体名的臂结果 → `match arm type mismatch`）；
  - `err_qmark_aggregate_err_mismatch`（不同结构体/枚举名的 Err 传播 → `'?' cannot propagate error`）；
  - `err_payload_aggregate_struct_mismatch`（结构体负载构造传错结构体名 → `payload type mismatch`）；
  - `err_match_aggregate_bind_count`（聚合绑定个数不匹配，沿用既有 binding 文案）。
- 迁移：`err_match_aggregate_payload.mtm`、`err_qmark_aggregate_payload.mtm` 从
  `compile_error` 条目改为等价正例（保留源码含义并加输出断言；不删覆盖）。
- 红阶段命令与预期失败：
  - C11：`.\test.ps1 -Category generics -NoReport` → 新增用例因聚合限制/构造复制错误 FAIL；
  - L2：`.\test.ps1 -Compiler build\l2_stage3.exe -Category generics -NoReport`（或
    `bootstrap.ps1` 产出的 L2 编译器）→ 同样新增失败；记录实际命令与失败数。
- 绿阶段：双前端 `generics` / `datatypes` / `memory` / `freestanding` 全绿；
  `bootstrap.ps1 -NoClean -Mode all` 固定点一致；`verify.ps1` 全绿。

## 验收

- [x] ADR-0048 已转 `Accepted` 且本卡改 `Confirmed`
- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [x] 绿阶段：C11 与 L2 双前端相关套件全绿
- [x] `.\verify.ps1` 通过
- [x] `bootstrap.ps1` 固定点一致（改动涉及代码生成）
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] `docs/07-traceability.md` FR-34 行同步
- [x] 提示音：done / attention（`notify.py --type done` 由收尾步骤执行）
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `docs/07-traceability.md`（FR-34 行：ADR-0048 引用与 T0 ① 注，0.72→0.73）
- [x] `docs/plan/type-system-and-utf8-plan.md`（§8 T0 ① / T1b 状态，0.2→0.3）
- [x] `docs/plan/status.md`（最近实测，0.141→0.142）
- [x] `docs/adr/0048-*.md`（新增 0.1，含落地记录）、ADR-0038（0.2→0.3）/0039（0.1→0.2）状态段扩展注、`docs/adr/README.md`（0.38→0.39）、`docs/00-index.md`（0.43→0.44）
- [x] `docs/06-low-level-design.md`（未改：布局/诊断契约无变化，沿用 ADR-0037/0038/0039 既有契约）
- [x] 本轮 bump 的全部受控文档（`docs/site/` 已重新生成，`gen_docs_site.py --check` 0 error）

## 实际改动 / 偏离项（完成后填写）

**实测记录**

- 红阶段（L2，2026-12-25）：新增用例先落盘后 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category generics` 新增 9 条中 8 条 FAIL（聚合绑定/臂结果/`?` 拒绝与诊断缺失），实现后 47/47 全绿（`generics` 原 38/38 → 47/47）；`memory/test_utf8_views` 在 L2 曾 1 FAIL（见偏离项 3）。
- 绿阶段（C11）：`.\test.ps1 -NoReport` **656/656**（`generics` 47/47、`memory` 10/10、`freestanding` 28/28、其余全部套件 0 失败）；`.\verify.ps1` 全 0 error、`VERIFY OK`。
- 绿阶段（L2）：`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0：L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047` 未变）、L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 一致；定向 `generics` 47/47、`datatypes` 36/36、`memory` 10/10；L2 全量 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -SkipRom8086 -NoReport` **460/502**（42 条失败与基线 `3d25acb` 的 435/477 中 42 条完全同集：`outpath` 15、`freestanding` 8（atalanta/KEX/win64-ABI）、`libpath` 7、`registry` 7、`lockfile` 2、`manifest` 2、`allocator` 1（`test_alloc_layer_vec`），均为 L2 驱动层不支持 C11 驱动专属 CLI 选项的历史缺口，非本卡回归）。
- 回退/试探记录：曾尝试修改 L2 `emit_expr(AST_IDENT)` 使结构体局部/全局返回 `lea` 地址，导致 L2 stage2 编译 stage3 崩溃（exit `-1073741819`），已回退并保持 L2 既有「结构体标识符按值 load、调用方取地址」约定（I-05 固定点恢复）。
- 既有缺陷发现：探针 `show(r: R)` 带负载枚举按值作函数参数，C11 输出 `0`/`100`、L2 输出 `42`/`107`（均 exit 0）→ 登记 **BUG-054（Open）**；本卡测试不依赖该路径。

**改动点**

1. **C11 前端**
   - `src/ast.h`：`ASTNode` 增 `const char *agg_struct_name;`；导出 `struct_registry_resolve_name`、`enum_registry_resolve_name`。
   - `src/ast.c`：结构体/枚举注册名归一化解析（精确优先，否则唯一最长 `<prefix>__<name>` 后缀匹配），`struct_registry_lookup`/`enum_registry_lookup` 先归一化。
   - `src/ir/irgen.c`：新增 `match_type_is_aggregate`、`match_type_supported`、`match_payload_struct_name`、`canonical_agg_name`、`agg_names_equal`、`match_type_display_into`、`expr_struct_name_cx`、`payload_type_is_block`；
     - `emit_enum_payload_writes_at`：聚合负载用 `IR_STRUCT_COPY` 按 `enum_payload_layout` 整块复制，标量保持 `IR_STORE_IND`；
     - `build_call_args`：结构体实参名义名用 `agg_names_equal`；
     - `match_push_preview_bindings` 写 `local.struct_name`；`lower_match_expr` 放开聚合绑定/臂结果，臂结果按 `(VarType, 名)` 统一（聚合名不同报 `match arm type mismatch: expected '<T1>', got '<T2>'`，显示注册名），聚合结果槽按结果尺寸分配，聚合臂复制、求值为槽地址；
     - `lower_question_expr` 放开聚合 `Ok`/`Err`：`Ok` 返回隐藏副本负载字段地址并带 `agg_struct_name`、`Err` 整块复制到返回枚举负载偏移 + 判别位 + `defer` LIFO 不变量，`E`/`E_fn` 名义比较并显示注册名；`TYPE_STRING`/数组/`void` 仍拒绝。
2. **L2 前端**（`compiler/src/codegen_x64.mtm`）
   - 聚合身份编码：`AGG_STRUCT_BASE()=65536`+`StructReg` 下标、`AGG_ENUM_BASE()=131072`+`en_*` 下标；`agg_kind_of`/`agg_idx_of`/`agg_ref_size`/`agg_ref_is_block`/`agg_ref_name`、`node_agg_ref`/`expr_agg_ref`（IDENT 查预览/局部/全局身份、MATCH/QUESTION 推断、CALL 返回/枚举构造、FIELD 枚举常量）、`infer_match_agg_ref`、`question_ok_agg_ref`、`fn_ret_any_enum_idx`、`expr_payload_enum_idx`。
   - `enum_payload_arg_ok`（聚合身份相等）与 `emit_enum_payload_arg`（块聚合适 `emit_lvalue_addr` + `__matum_mem_copy`）；`match_push_preview`/`g_pb_aggs` 预览绑定表携带聚合身份。
   - `emit_match`：放开聚合绑定（`__matum_mem_copy` 到隐藏局部并记 `loc_enum_idx`），臂结果统一支持聚合（`match_type_display`，`result_sz = agg_ref_size`，聚合臂复制/标量 store，结尾 `lea` 返回槽地址），`match_type_supported` 保留标量限制。
   - `emit_question`：`Ok`/`Err` 聚合身份比较（`err_agg == fn_err_agg`），`Err` 块复制到返回枚举负载并清判别位，`Ok` 返回 `lea [rbp-res_slot]+src_ok_off`，`defer`/sret 不变。
   - `expr_type_tag`/`expr_type_name`/`expr_struct_idx`/`emit_lvalue_addr` 补 `AST_MATCH`/`AST_QUESTION` 聚合身份显示与地址求值。
   - `emit_stmt(AST_ASSIGN)`：结构体/块聚合赋值走 `__matum_mem_copy`。
   - `emit_expr` 调用点：`str_eq(Str, Str)` 属 `core.memory` 模块函数，加特判不按旧 string 内建发射（修复 L2 `test_utf8_views` 语义不一致，见偏离项 3）。
3. **测试**（C11 + L2 双前端）
   - 迁移（语义等价正例）：`err_match_aggregate_payload.mtm`→`test_match_aggregate_payload.mtm`（输出 `42`、`7`），`err_qmark_aggregate_payload.mtm`→`test_qmark_aggregate_box.mtm`（输出 `10`）。
   - 新增正例：`test_aggregate_payload_struct`、`test_aggregate_payload_str`、`test_aggregate_payload_nested_enum`、`test_match_aggregate_result`、`test_qmark_aggregate_payload`、`tests/memory/test_str_slice_checked.mtm`（T1b 前置位，`str_slice_checked(s,start,end): Result(Str, StringError)` 经 `match`/`?` 编译运行，输出 `2`、`1`）。
   - 新增负例：`err_match_aggregate_result_mismatch`、`err_qmark_aggregate_err_mismatch`、`err_payload_aggregate_struct_mismatch`、`err_match_aggregate_bind_count`。
   - 登记：`tests/generics/test.ps1`（+9 条，含迁移 2 条）、`tests/memory/test.ps1`（+1 条）。

**偏离项 / 说明**

1. **L2 `ast.mtm` 无改动**：计划中「AST 节点加聚合身份」改为由 `expr_agg_ref`/`node_agg_ref` 按表达式种类现算身份（`StructReg`/`en_*` 下标编码），避免改 AST 布局破坏固定点；已回退 `compiler/src/ast.mtm` 试探改动。
2. **L2 `emit_expr(AST_IDENT)` 保持按值 load**：尝试统一改成取地址（`lea`）导致 L2 stage2 编 stage3 崩溃（exit `-1073741819`），回退；结构体/聚合值传参、赋值、返回、绑定由调用方用 `emit_lvalue_addr` 取地址，与既有 L2 约定一致。
3. **`str_eq` 双前端语义修复**：L2 将 `str_eq(Str, Str)` 误当旧 `string` 内建（C 串空终止比较），`test_utf8_views` 失败；在 `emit_expr` 调用点对 `Str` 首参禁用旧内建、改走 `core.memory` 模块函数（`src/lib/memory.mtm` 未改），L2 `memory` 10/10。
4. **C11 既有缺陷（BUG-054，Open）**：带负载枚举按值作函数参数在 C11 端丢负载（L2 正确），本卡未修、测试规避；建议另开任务卡。
5. **未新增 IR 指令/运行时 helper**：复用 `IR_STRUCT_COPY` 与既有 `__matum_mem_copy`；不改 enum 布局/ABI，不改 `src/lib/alloc.mtm` 与 `src/lib/memory.mtm`（T1b 目标签名只在测试中声明验证）。
