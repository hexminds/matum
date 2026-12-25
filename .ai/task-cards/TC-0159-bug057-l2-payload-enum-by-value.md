---
card_id: TC-0159
title: 修复 BUG-057：L2 带负载枚举按值实参物化与按值参数整块复制缺口
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-34]
related_adr: [ADR-0037, ADR-0038, ADR-0048]
related_bug: [BUG-057]
---

# TC-0159 修复 BUG-057：L2 带负载枚举按值实参物化与按值参数整块复制缺口

## 目标

修复 L2 自举前端 `compiler/src/codegen_x64.mtm` 带负载枚举（`en_total_size > 4`）按值传参的三类缺口：
1. 实参位置直接写 `Enum::Variant(...)`（或无参变体 `Enum::Empty`）时未按枚举构造物化而误走函数调用路径（报
   extern 调用错误或链接 undefined symbol `Variant`）；
2. 函数返回带负载枚举的调用结果 `make_r(...)` 直接作按值实参时，调用方与被调方未按「传源地址 + 入口整块复制」
   契约配合，导致被调方槽位写入指针值而非枚举内容；
3. 宽负载（>8 字节，如 `Wide`）与结构体负载（如 `Boxed`）枚举按值传参时，被调方 `emit_func` 形参落槽只识别
   `struct`（`prm_is_st` 只看 `node_struct_idx`），未对带负载枚举入口执行整块复制。
使上述形态与「先 `let` 绑定再按值传参」在 L2 与 C11 下行为一致；tagless 枚举（4 字节标量）按值传参路径保持不变。

## 依据（原文引用）

- FR-34（`docs/03-requirements.md`）：「tagless enum（FR-12）语义不变，带负载为扩展」、
  「每个切片 C11 与 L2 双前端一致 + 根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致」。
- ADR-0037（Accepted，`0037-result-s1-payload-enum.md`）：「带负载 enum 的存储为栈内联（按既有 struct 传值规则）」。
- ADR-0038（Accepted，`0038-result-s2-match.md`）、ADR-0048（Accepted，
  `0048-aggregate-payload-match-and-question-mark.md`）。
- `docs/06-low-level-design.md` §3「聚合值按值参数」：Windows MASM「占 1 槽，传源地址并由被调者入口复制到自己的栈槽」；
  §4 带负载枚举布局「判别位 `i32` 置于偏移 0；负载区从 `align_up(4, P_align)` 起……L2 为直接寄存器/栈槽写入，先零化整个槽位」。
- `.ai/bug-log.md` BUG-057 建议修法：核查 L2 调用实参对枚举构造与枚举返回值物化、按值枚举参数槽位尺寸与整块复制宽度；
  修复后去掉 `test_payload_enum_by_value_direct` 的 `SkipCompiler` 并把三类形态并入双前端 `run` 正例。

## 变更级别与理由

**L2**：改动 L2 自举前端代码生成器 `compiler/src/codegen_x64.mtm` 的函数调用实参与形参入口代码生成（跨模块自举源码），
不改 AST/IR 结构、不改语法契约、不改 C11 源码、不触碰 I-01～I-12 不变量；复用既有 Accepted ADR-0037 / ADR-0038 / ADR-0048
与 Win64 既有 struct 按值「传地址 + 入口复制」约定，无需新 ADR。

## 加载的上下文

- [x] AGENTS.md、docs/00-index.md、docs/03-requirements.md（FR-34）
- [x] docs/06-low-level-design.md（§3 调用约定契约、§4 类型与布局契约、§12 L2 内部契约）
- [x] docs/adr/0037-result-s1-payload-enum.md、0038-result-s2-match.md、0048-aggregate-payload-match-and-question-mark.md（frontmatter `status: Accepted`）
- [x] compiler/src/codegen_x64.mtm（`node_type_size`、`node_enum_idx`、`add_local_ex`、`emit_lvalue_addr`、`expr_agg_ref`、
  `agg_ref_is_block`、`enum_ctor_callee`、`is_enum_ctor_expr`、`emit_enum_payload_arg`、`emit_enum_ctor_to`、
  `fn_payload_enum_ret_idx`、`expr_payload_enum_idx`、`emit_match`、`emit_expr` 的 `AST_CALL` 调用参数区、`emit_stmt` 的
  变量声明/赋值/返回分支、`emit_func` 形参落槽与复制循环）
- [x] tests/datatypes/test.ps1、test_payload_enum_by_value.mtm、test_payload_enum_by_value_spill.mtm、
  test_payload_enum_by_value_direct.mtm、test_struct_by_value_spill.mtm
- [x] .ai/bug-log.md（BUG-057）、.ai/task-cards/TC-0157-*.md、TC-0158-*.md

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`
- `tests/datatypes/test_payload_enum_by_value_direct.mtm`（仅更新头部注释为双前端口径）
- `tests/datatypes/test_payload_enum_by_value_agg.mtm`（新增）
- `tests/datatypes/test.ps1`（去掉 `test_payload_enum_by_value_direct` 的 `SkipCompiler`，注册新用例）
- `docs/plan/status.md`、`docs/07-traceability.md`（各升一轮 +0.1：`status.md` 0.147→0.148，`07-traceability.md` 0.77→0.78）
- `docs/site/`（`gen_docs_site.py` 派生产物，不入库但门禁比对）
- `.ai/task-cards/TC-0159-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`、`.ai/sessions/**`

## 明确禁止

- 不改 C11 前端（`src/`）与 IR 指令集；不改 Win64 调用约定本身（不引入 SysV 分类或改 extern C ABI 规则）。
- 不改 tagless 枚举（`en_total_size <= 4`）按值传参路径与标量表达式路径；不放宽或删除既有测试断言、不改期望输出换取通过。
- 不顺手修 L2 驱动层既有 42 条失败或其他无关缺陷；不 `git commit`；不按进程名杀进程。

## 实现要点

1. 新增内部辅助 `emit_enum_value_addr(cg, idx, exp_ei): i32`（或等价最小实现）：
   - 当 `is_enum_ctor_expr(cg, idx) != 0`：确定具体枚举 `ei`（若 `cei` 为泛型模板且 `exp_ei` 为具体枚举，用
     `enum_from_expected` 解析），在栈帧分配 `align8(en_total_size[ei])` 临时槽，先 `__matum_mem_set` 零化，
     压入槽地址后调用既有 `emit_enum_ctor_to` 写判别位与负载，最后在 `rax` 留下槽地址并返回总尺寸。
   - 非构造表达式（枚举局部/全局标识符、返回枚举的 `AST_CALL` 等）：复用 `emit_lvalue_addr` 取得地址放入 `rax`
     （`AST_CALL` 走既有 sret 缓冲，`emit_expr` 返回后 `rax` 已是 sret 槽地址），返回对应枚举总尺寸。
2. 被调方 `emit_func` 形参落槽：当 `pp.ptr_depth == 0` 且 `node_enum_idx(cg, pp)` 对应 `en_total_size > 4` 时，
   视同按值块参数置 `prm_is_st[pi] = 1`（`prm_szs[pi]` 已由 `node_type_size` 取到 `en_total_size`），复用入口
   `__matum_mem_copy` 从源地址整块复制到本函数参数槽；tagless 枚举仍按标量写槽。
3. 调用点 `emit_expr` 的 `AST_CALL` 实参循环：对 `expr_ptr_depth(cur) == 0` 且属于带负载块枚举的实参
   （优先取 `resolved_fi` 第 `arg_ordinal` 个形参的 `node_enum_idx` 作为期望枚举 `exp_ei`，否则用
   `expr_payload_enum_idx(cur)` 回退，判定 `en_total_size[ei] > 4`），改走枚举块地址物化并压入地址 `rax`；
   既有 struct 按值分支（含 `is_file_open`/`is_file_write` 特例）与标量分支保持不变。
4. 顺带核对 `emit_lvalue_addr` 对 `is_enum_ctor_expr` 的兜底（避免其它取地址路径把 `Enum::Variant` 当字段访问），
   若新增非必需则不做，严格最小改动。
5. `emit_enum_payload_arg` 对 8 字节整型负载：当实参为整数字面量或负号字面量（`AST_NUMBER` 或一元 `-` 作用在
   `AST_NUMBER` 上，`emit_expr` 已把完整 64 位立即数装入 `rax`）时跳过 `movsxd`/`movzx` 重扩展，避免超出 32 位的
   字面量（如 `10000000000`）被按默认 `TY_I32` 标签截断为低 32 位；变量实参的窄化/符号扩展逻辑保持不变。

## 测试计划（先于实现填写）

- 修改 `datatypes/test_payload_enum_by_value_direct`：去掉 `SkipCompiler = "l2_stage3"`，成为双前端 `run` 正例
  （覆盖 `show_r(R::A(42))`、`make_r(9)` 直接实参、`Wide::W1/W2/Empty` 直接构造实参、`Boxed::N/P` 直接实参，
  期望输出 `42/107/109/10000000000/7000000006/-5/1234/58`）。
- 新增双前端 `datatypes/test_payload_enum_by_value_agg`（`tests/datatypes/test_payload_enum_by_value_agg.mtm`，`run` 类型）：
  覆盖宽枚举直接构造经转发函数再按值传参、`Wide::Empty` 无负载变体实参、宽枚举按值参数被改写后调用方实参不受影响、
  结构体负载枚举函数返回结果直接作实参与嵌套转发（`show_boxed(make_boxed(...))`、`forward_boxed(make_boxed(4))`）、
  9 参数混排（宽枚举/结构体负载枚举同时出现在寄存器槽与栈溢出槽、tagless 枚举与标量穿插，`mix9` 输出 `8453`）。
  另覆盖 8 字节负载的大正/负整数字面量（`Wide::W1(-10000000000)`，防止字面量被按默认 `TY_I32` 标签 `movsxd` 截断）。
  期望输出 `10000000001/-10000000000/-4/243/240/7/33/101/44/8453`。
- 红阶段命令：
  - `.\test.ps1 -Category datatypes -NoReport`（C11 预期 40/40，证明两条用例在 C11 正确）；
  - `.\test.ps1 -Category datatypes -Compiler bootstrap\l2_stage3.exe -NoReport`（L2 预期 38/40，两条用例失败）。
- 绿阶段命令：先用 `.\bootstrap.ps1 -NoClean -Mode l2 -OutDir .build_tmp\boot_l2bug57` 隔离构建避免覆盖仍在跑基线的
  `bootstrap\l2_stage3.exe`；绿后用 `.\bootstrap.ps1 -NoClean -Mode l2` 正式重建并复跑：
  - C11 与 L2 `datatypes` 均 **40/40**；
  - C11 与 L2 `generics` 全绿（含 `Result` / `match` / `?` 回归保护）；
  - `.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0，12 模块固定点一致；
  - `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 与改前全量 L2 基线失败集合比对无新增失败；
  - `.\verify.ps1` 全绿。

## 验收

- [x] 红阶段：L2 `datatypes` 38/40（`test_payload_enum_by_value_direct` 与 `test_payload_enum_by_value_agg` 均 FAIL exit=1），C11 `datatypes` 40/40
- [x] 绿阶段：C11 与 L2 `datatypes` 均 40/40，`generics` 双前端均 49/49
- [x] `.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0，12 模块固定点一致（`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`）
- [x] L2 全量测试失败集合与改前基线逐条一致（实测 484/526、Failed 42，与改前基线 482/524 的 42 条失败集合比对新增 0、消失 0）
- [x] `.\verify.ps1` 全绿（665/665、`VERIFY OK`，三项文档门禁 0 error）；受控文档各升一轮 +0.1 且 `docs/site/` 重建
- [x] BUG-057 置 `Fixed`、本卡回填 Done、写会话交接（`.ai/sessions/SESSION-20261225-25.md`）
- [x] 提示音：done（交付回复最后一步统一播放一次）

## 需要同步的文档

- [x] `docs/07-traceability.md` FR-34 测试列同步 `test_payload_enum_by_value_direct` 双前端与新增 `test_payload_enum_by_value_agg`（TC-0159 修复 BUG-057），版本 0.77→0.78
- [x] `docs/plan/status.md` §1 记录本轮实测命令与数字，版本 0.147→0.148
- [x] `.ai/bug-log.md` BUG-057 置 `Fixed` 并同步汇总表（`Open` 清空为 `（无）`）；`.ai/task-cards/README.md` 增行；`docs/site/` 重建（92 页）

## 实际改动 / 偏离项（完成后填写）

**实际改动**

- `compiler/src/codegen_x64.mtm`：
  - 新增 `enum_arg_is_int_lit`，`emit_enum_payload_arg` 对 8 字节负载中的整数字面量/负号字面量跳过 `movsxd`/`movzx` 重扩展；
  - 新增 `fn_param_enum_idx`（按形参序号取枚举类型下标）；
  - 新增 `emit_enum_value_addr`（枚举构造实参在栈帧分配对齐槽并零化后调 `emit_enum_ctor_to` 物化、留下源地址；非构造实参复用 `emit_lvalue_addr` 取地址）；
  - `emit_expr` `AST_CALL` 实参循环对 `en_total_size > 4` 且非泛型模板的枚举块实参调用 `emit_enum_value_addr` 压入源地址（新增 `arg_ord` 计数形参序号）；
  - `emit_func` 形参落槽对 `en_total_size > 4` 且 `ptr_depth == 0` 的枚举参数置 `prm_is_st = 1`，走既有入口 `__matum_mem_copy` 整块复制。
- 测试：`tests/datatypes/test_payload_enum_by_value_direct.mtm` 更新头部注释、`tests/datatypes/test.ps1` 去掉其 `SkipCompiler` 并注册新用例 `datatypes/test_payload_enum_by_value_agg`、新增 `tests/datatypes/test_payload_enum_by_value_agg.mtm`。
- 台账/治理/文档：`.ai/bug-log.md`（BUG-057 Fixed、汇总 `Open` = `（无）`）、`.ai/task-cards/README.md`、本卡 `Done`；`docs/07-traceability.md` 0.78、`docs/plan/status.md` 0.148；`docs/site/` 重建（92 页）；`.ai/sessions/SESSION-20261225-25.md`。

**偏离项 / 剩余风险**

1. 首轮 `verify.ps1` 在文档门禁阶段失败（先对 `status.md` 执行 `--bump` 后尚未改正文触发「内容未变却改动了版本」，且 `docs/site` 未重建）；补齐正文与站点后 `verify.ps1` 全绿。未升第二次版本（`status.md` 0.148、`07-traceability.md` 0.78 保持单轮 +0.1）。
2. 实施中途对 `enum_arg_is_int_lit` 加了一次 `TK_MINUS` 限定（排除 `~`/`!` 等其它一元运算被误判为字面量），因此主动停止了跑旧二进制的后台 L2 全量任务（用 StopCommand 按任务 ID 停止并核查无残留子进程），用最终源码重建自举后重跑全量 L2；上列数字全部来自最终源码二进制。
3. L2 全量 42 条失败为改前既有失败（`modules`/`multimod` 运行会在仓库根目录留下未跟踪的 `app.mtmi`、`core_mod.mtmi`，交付前清理；测试临时目录仍有环境占用清理告警，BUG-004 已知现象，不影响判定）。
4. 泛型枚举模板构造实参（`en_is_generic` 为 1 的模板槽）在本卡实参块判定中保持原路径处理，`emit_enum_value_addr`
   预留了 `enum_from_expected` 反推分支，但泛型枚举直传构造的专项断言未在本卡扩展（本卡聚焦非泛型宽/结构体负载枚举）。
