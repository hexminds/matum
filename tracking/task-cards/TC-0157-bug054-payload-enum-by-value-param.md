---
card_id: TC-0157
title: 修复 BUG-054：C11 带负载枚举按值作函数参数丢负载
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-34]
related_adr: [ADR-0037, ADR-0038, ADR-0048]
related_bug: [BUG-054]
---

# TC-0157 修复 BUG-054：C11 带负载枚举按值作函数参数丢负载

## 目标

修复 C11 前端把带负载枚举（`payload_size > 0`）按值传给普通函数参数时只传判别位、丢失负载的缺陷
（探针 `show(R::A(42))` C11 输出 `0`/`100`，L2 正确输出 `42`/`107`），使 C11 与 L2 行为一致；
tagless 枚举（4 字节标量表示）按值传参行为保持不变。

## 依据（原文引用）

- FR-34 验收口径（`docs/03-requirements.md`）：「tagless enum（FR-12）语义不变，带负载为扩展」、
  「每个切片 C11 与 L2 双前端一致 + 根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致」。
- ADR-0037（Accepted）：「带负载 enum 的存储为栈内联（按既有 struct 传值规则）」。
- `docs/06-low-level-design.md` §5「聚合值按值参数」：Windows「占 1 槽，传源地址并由被调者入口复制到自己的栈槽」；
  Linux SysV「按最多两个八字节分类为 INTEGER/SSE……大于 16 字节或不可分类时按内存参数放栈」。
- `.ai/bug-log.md` BUG-054 建议修法：C11 调用实参对带负载 `TYPE_ENUM` 整块复制/传址，补双前端对拍正例
  （多参数、与标量混用）。

## 变更级别与理由

**L2**：跨 `src/ir/irgen.c` 与 `src/backend/x64_ir.c` 调整带负载枚举按值参数的内部传值路径，
不改 IR 指令集、不改用户可见语法、不触碰 I-01～I-12 不变量；复用既有 `IR_ARG_STRUCT` 地址传参约定与
SysV 聚合分类规则（ADR-0037 / ADR-0038 / ADR-0048 均为 Accepted，无需新 ADR）。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/03-requirements.md（FR-34）
- [x] docs/06-low-level-design.md（§2 IR 降级、§5 调用约定）
- [x] docs/adr/0037-result-s1-payload-enum.md、docs/adr/0048-aggregate-payload-match-and-question-mark.md
- [x] src/ir/irgen.c（`param_is_struct_value`、`build_call_args`、`lower_struct_base`、
  `emit_enum_variant_construct`、`payload_enum_lookup`）
- [x] src/backend/x64_ir.c（`emit_call` / `sysv_emit_call`、`param_is_struct_value`、`emit_params` / `emit_params_sysv`、
  `sysv_param_is_aggregate`、`sysv_emit_value_address`、`type_size_named`）

## 允许改动的文件（白名单）

- `src/ir/irgen.c`
- `src/backend/x64_ir.c`
- `tests/datatypes/test_payload_enum_by_value.mtm`（新增）
- `tests/datatypes/test_payload_enum_by_value_spill.mtm`（新增）
- `tests/datatypes/test_payload_enum_by_value_direct.mtm`（新增，C11 定向，`SkipCompiler = "l2_stage3"`）
- `tests/datatypes/test.ps1`
- `docs/plan/status.md`、`docs/07-traceability.md`（各升一轮 +0.1；`status.md` 0.145→0.146，`07-traceability.md` 0.75→0.76）
- `docs/site/`（`gen_docs_site.py` 派生产物，不入库但门禁比对）
- `.ai/task-cards/TC-0157-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`、`.ai/sessions/**`

## 明确禁止

- 不新增或改动 IR 指令/枚举常量；不把 `src/ir/` 引入寄存器名或汇编方言（红线 6）。
- 不改 tagless 枚举按值传参路径与返回（sret）路径；不改 extern C ABI 诊断范围；不改测试期望输出换取通过。
- 不顺手修 BUG-055 或其它 `match`/`lower_struct_base` 字段基址问题；不 `git commit`。

## 实现要点

1. `src/ir/irgen.c` `build_call_args`：在现有 `param_is_struct_value` 分支后新增带负载枚举形参分支——
   当 `decl` 非空、`expected_type` 去 const 后为 `TYPE_ENUM`、非数组参数且
   `payload_enum_lookup(expected_type, decl->param_struct_names[pidx])` 命中（即 `payload_size > 0`）：
   - 源地址：实参为 `AST_ENUM_VARIANT` 时用 `emit_enum_variant_construct(cx, arg, edef)` 构造到隐藏命名局部槽
     并取其基址；其余表达式用 `lower_struct_base(cx, arg)`（与现有 return/`match` 枚举取值地址同口径）；
   - `arglist_add(out, src, TYPE_ENUM, IR_ARG_STRUCT)`（`pass_type` 保留 `TYPE_ENUM` 供 SysV 按枚举分类），
     `*ssa_ok = 0`（与结构体按值调用一致，不走标量块参数 SSA 调用）。
2. `src/backend/x64_ir.c`：
   - `param_is_struct_value(const IrParam *p)` 扩展为聚合值判断（改名 `param_is_aggregate_value` 或保留语义等价命名），
     在 `TYPE_STRUCT` 之外接受 `p->type == TYPE_ENUM && p->struct_name && sysv_enum_has_payload(p->struct_name)`；
   - `emit_params`（Win64 分支）聚合按值参数复制尺寸改用 `type_size_named(p->type, p->struct_name)`
     （结构体结果不变，带负载枚举取其 `total_size`）；
   - SysV 被调方 `sysv_param_is_aggregate` 与调用方 `sysv_emit_call` 已识别 `TYPE_ENUM` 带负载聚合，
     `mode == IR_ARG_STRUCT` 且 `pass_type == TYPE_ENUM` 落入既有 `plan->value.aggregate` 分支，无需新增分支。

## 测试计划（先于实现填写）

- 新增正例（`run`）：
  - `datatypes/test_payload_enum_by_value`：双变体标量负载（`R::A(42)`/`R::B(7)` 直接构造实参、
    局部变量实参、被调函数把自身形参继续传给另一函数）、调用方变量与按值副本隔离（被调方改参不影响实参）、
    多标量参数混排、按值返回枚举直接作实参（sret 来源）、`match` 聚合臂结果作实参、结构体负载与 16 字节宽枚举负载；
  - `datatypes/test_payload_enum_by_value_spill`：枚举参数与标量交错混排至 8～9 个参数，
    覆盖 Win64（4 GP 槽后栈溢出）与 SysV（6 GP 槽后寄存器/栈回退）栈参数路径，以及函数体内把自身枚举形参继续按值传参；
  - `datatypes/test_payload_enum_by_value_direct`（C11 定向，`SkipCompiler = "l2_stage3"`）：
    直接 `Enum::Variant(...)` 构造实参、函数调用结果实参、`i64`/多字段宽负载与结构体负载枚举按值传参。
    L2 在这些表达式形态上存在既有缺口 BUG-057（实参位置构造器被误作函数调用、函数结果直传丢负载、宽/聚合负载传参出错），
    与 BUG-054（C11 窄路径丢负载）分离记账；前两条共享正例保持双前端运行。
- 红阶段命令：`.\test.ps1 -Category datatypes -NoReport`（C11 预期失败，负载输出为 0/错位）；
  L2 对照：`.\test.ps1 -Category datatypes -Compiler bootstrap\l2_stage3.exe -NoReport`（L2 预期通过，确认非测试写错）。
- 绿阶段命令：重建后同上两条命令均全绿，再跑 `.\verify.ps1` 与 `.\bootstrap.ps1 -NoClean -Mode all`（代码生成改动）。

## 验收

- [x] 红阶段：C11 `datatypes` 36/38（`test_payload_enum_by_value`、`test_payload_enum_by_value_spill` 失败，exit=0 输出错误），L2 对照 38/38 全绿
- [x] 绿阶段：C11 `datatypes` 39/39；L2 `datatypes` 38/38（`test_payload_enum_by_value_direct` SKIP）
- [x] `.\verify.ps1` 全绿：**663/663**，`check_docs` 0 error/0 warning、`doc_version` 0 error（89 份）、`docs_site` 0 error（92 页）
- [x] `.\bootstrap.ps1 -NoClean -Mode all` 退出码 0：L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047` 未变）、L2 12 模块固定点一致
- [x] 受控文档升一轮（`status.md` 0.146、`07-traceability.md` 0.76）、BUG-054 置 `Fixed`、BUG-057 记账、会话交接
- [ ] 提示音：完成后由交付回复统一播放一次（用户跨项目偏好）

## 需要同步的文档

- [x] `docs/07-traceability.md` FR-34 测试列补 3 个新用例名（未新写运行计数）
- [x] `docs/plan/status.md` §1 记录实测结果并注明 BUG-054 Fixed
- [x] 本轮 bump：`docs/plan/status.md`（0.145→0.146）、`docs/07-traceability.md`（0.75→0.76）；`docs/site/` 已用 `gen_docs_site.py` 重建

## 实际改动 / 偏离项（完成后填写）

**实际改动**

- `src/ir/irgen.c` `build_call_args`：新增带负载枚举形参分支（`payload_enum_lookup` 命中且非数组），
  `AST_ENUM_VARIANT` 实参用 `emit_enum_variant_construct` 物化地址，其余用 `lower_struct_base`，
  `arglist_add(out, src, TYPE_ENUM, IR_ARG_STRUCT)` 并关闭标量 SSA 调用双发射；tagless 枚举走原标量分支。
- `src/backend/x64_ir.c`：`param_is_struct_value(const IrParam *)` 改名 `param_is_aggregate_value`
  并纳入带负载枚举（`sysv_enum_has_payload`）；Win64 `emit_params` 复制尺寸由 `struct_registry_total_size`
  改为 `type_size_named(p->type, p->struct_name)`（结构体数值不变）。SysV 被调/调用方复用既有 `aggregate` 分支。
- 测试：新增 `test_payload_enum_by_value.mtm`、`test_payload_enum_by_value_spill.mtm`、
  `test_payload_enum_by_value_direct.mtm`（带 `SkipCompiler = "l2_stage3"` 与原因注释），`tests/datatypes/test.ps1` 注册 3 条。
- 台账/文档：`.ai/bug-log.md`（BUG-054 Fixed、BUG-057 Open、汇总同步补登 BUG-056 至 Fixed 列）、
  `docs/plan/status.md` 0.146、`docs/07-traceability.md` 0.76、本卡与 README。

**偏离项 / 剩余风险**

1. 原计划全部用例双前端共跑：实测发现 L2 在「实参位置直接写 `Enum::Variant(...)`」「函数返回枚举直接作实参」
   「宽负载/结构体负载枚举按值传参」三类形态均有既有错误（另记 **BUG-057**）。故前两条用例收敛到 L2 已正确的
   标量负载局部变量传参保持双前端对拍，第三类形态单列 C11 定向用例 `SkipCompiler = "l2_stage3"`，未删未弱断言。
2. Linux SysV 路径未在本机实跑（宿主为 Windows）；实现复用既有 `IR_ARG_STRUCT` 与 `sysv_param_is_aggregate`
   聚合分支，Linux 行为建议下次 Linux 环境运行时以全量测试复核。
3. 验证环境异常（未改代码、未遗留文件）：首次跑 `verify.ps1` 时 `docs/plan/status.md` 出现 14 行来源不明的
   空表格/空行插入（`14 增 0 删`），触发 `gen_docs_site.py --check` 内存暴涨至约 5.5GB 卡死；已按 PID 终止
   本卡启动的进程、用 `git restore` 恢复 `status.md` 后，`gen_docs_site.py --check` 0 秒完成且后续 `verify.ps1`
   全绿。该工具对空表格行的异常放大未在 `tools/` 侧定位修复（超本卡范围，未改工具）。
