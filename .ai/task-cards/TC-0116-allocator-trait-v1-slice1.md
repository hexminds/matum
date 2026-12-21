---
card_id: TC-0116
title: v1 第一刀：trait 声明、签名注册与静态单态化分派
level: L3
status: Confirmed
owner: funnyddq
created: 2026-12-21T22:12:00+08:00
related_fr: [FR-33]
related_adr: [ADR-0035]
related_task: []
---

# TC-0116 v1 第一刀：trait 声明、签名注册与静态单态化分派

> **状态：Confirmed**（2026-12-21，用户批准 ADR-0035 并授权开工）。依据 ADR-0035（Accepted）实施，按 TDD 推进。三项设计点用户已确认：首参隐含实现类型、`A: TraitName` 约束、本刀含最小 Result 形状（错误码 `i32`）。

## 目标

把 `Allocator` trait 从契约落成可编译、可测试的机制：新增 `trait` 关键字与签名族声明、泛型函数类型参数的 `A: TraitName` 约束标注、`irgen` 的签名注册与单态化一致性静态检查、静态分派（无虚表/RTTI/运行期间接调用）。对应 ADR-0035 决策 1～9。

## 依据（原文引用）

- ADR-0035 决策 1：「新增 `trait` 关键字……方法签名以分号结尾、无函数体；签名中的第一个参数隐含为"实现类型"」。
- ADR-0035 决策 4：「在 `irgen` 建立 trait 签名族注册表……缺失或不匹配报 `compile_error`，文案含 trait 名、缺失方法名与期望签名片段。检查只做一次（I-03）。」
- ADR-0035 决策 5：「静态单态化分派……发射阶段只见直接调用 `call`。无虚表、无 `call.indirect`、无函数指针表。」
- ADR-0035 决策 6：「本刀允许用 ADR-0028 已落地的参数化 struct 别名声明 `type Result(T, E) = struct { ok: T; error: E; };`」。
- FR-33 验收标准：「C11 与 L2 双前端一致且根 `bootstrap.ps1` 固定点复验；动态擦除不进 v1 验收」（原文见 `03-requirements.md`）。
- 不变量：I-01/I-02/I-03/I-05/I-06/I-10/I-11（见 ADR-0035 不变量合规检查表）。

## 变更级别与理由

L3：新增语言关键字 `trait` 与类型参数约束标注语法，改公开语言契约与类型系统，属 `ai-workflow.md` §2 的 L3（语言行为变化 + 类型规则）。前置条件已满足：ADR-0035 `Accepted`、用户 2026-12-21 显式批准、本卡 `Confirmed`。

## 加载的上下文（开工前逐项确认）

- [ ] AGENTS.md
- [ ] ADR-0035（本刀依据，须 Accepted）、ADR-0034（上位契约）、ADR-0028（泛型语法基线）、ADR-0027/0026（前置）
- [ ] `docs/03-requirements.md` FR-33、`docs/07-traceability.md` FR-33 行
- [ ] `docs/06-low-level-design.md` §4/§5/§6、`docs/05-high-level-design.md` §3、`docs/02-glossary.md` §1
- [ ] `docs/process/tdd-policy.md`、`docs/process/document-versioning.md`
- [ ] 相关源码：`src/lexer.c`、`src/tokens.{c,h}`、`src/parser.c`、`src/ast.{c,h}`、`src/ir/irgen.c`；L2 对应 `compiler/src/` 模块；`tests/generics/` 现有用例

## 允许改动的文件（白名单）

- C11 前端：`src/tokens.{c,h}`、`src/lexer.c`、`src/parser.{c,h}`、`src/ast.{c,h}`、`src/ir/irgen.c`（ trait token、声明解析、签名注册、一致性检查、单态化分派）
- L2 自举前端：`compiler/src/` 对应模块（tokens/ast/parser/codegen_x64/irgen 相关）
- 测试：新增 `tests/allocator/` 套件（正例 + `compile_error` 负例 + `meta.json` + `test.ps1`）；必要时在 `tests/generics/` 补约束标注用例
- 受控文档：`docs/06-low-level-design.md`、`docs/05-high-level-design.md`、`docs/02-glossary.md`、`docs/07-traceability.md`（FR-33 行状态）、`docs/adr/README.md`、`docs/00-index.md`（ADR-0035 状态）
- `.ai/sessions/`、`.workbuddy/memory/` 交接

## 明确禁止

- 不得实现动态擦除 / 虚表 / `call.indirect` / 函数指针表分派（ADR-0034 决策 2）。
- 不得引入 `impl`/`for`/`Self` 等 ADR-0034 v1 边界外的新关键字或语法糖。
- 不得改 ADR-0027 保留符号兼容实现、`new`/`delete` 现行 lowering。
- 不得做 `Result` 推广（错误码枚举化 / `?`/模式匹配 / 全库迁移）、借用检查、RAII、Atomic 检查、容器参数化改造、`Arena` 完整实现。
- 不得改 8086-rom 对 `new`/`delete`/`String` 的既有拒绝（FR-28）。
- 不得削弱任何既有测试；不得 `--no-verify`；不得按进程名杀进程。
- 不得在未授权时 `git commit` / `git push`；不得写其它仓库。
- 不改不变量 I-01～I-12；发现冲突停手报告。

## 实现要点

1. 词法：`trait` 登记为关键字（双前端），确认存量源码无同名标识符（DoR 已核实全树无出现）。
2. 语法：`trait Name { function m(params): ret; ... }` 解析为 AST 声明节点（签名无体）；泛型函数类型参数表支持 `A: TraitName`；trait 方法调用在泛型函数体内延迟到单态化后解析。
3. `irgen`：建 trait 签名族注册表；单态化时对每个 `A: Trait` 约束检查具体类型是否提供「声明签名前补实现类型参数」的完全匹配函数（名/参数类型序列/返回类型）；把泛型函数实例符号沿用 `__T<hash>`；调用点解析到具体实现重载，发射只见 `call`。
4. 诊断：未满足约束、签名不匹配、trait 名当类型、重复 trait 名、trait 方法带函数体——`compile_error` 含可断言片段 + 文件行号。
5. 双前端同步，每逻辑改动点后至少编译一次；最后跑固定点。

## 测试计划（先于实现填写）

- 新增 `tests/allocator/`（或并入 `tests/generics/`）：
  - 正例 1：`trait` 声明 + `Arena` 实现 + `allocate(A: Allocator)` 调用成功，输出具体值（防"只编译通过"）。
  - 正例 2：两个 allocator 实现同一 trait，分别调用各自方法，验证静态分派选对重载。
  - 负例 1：具体类型缺少 trait 要求的方法 → `compile_error` 断言含 trait 名 + 缺失方法名。
  - 负例 2：签名不匹配（参数类型/返回类型不符）→ `compile_error` 断言期望签名片段。
  - 负例 3：`trait` 方法带函数体 / trait 名当类型用 → `compile_error`。
  - 负例 4：8086-rom 上相关拒绝路径（若适用）。
- 红阶段命令与预期失败：`.\test.ps1 -Category allocator`（新套件，实现前全部失败/不可编译）；记录失败数。
- 绿阶段命令与预期：实现后 `.\test.ps1` 全绿（记录通过数）。

## 验收

- [x] 红阶段：新用例先写并看到失败（记录命令 + 失败数）
  - 证据：C11 实现前 `tests/allocator` 5 条全红（`unexpected token 'trait'`，0/5）；L2 实现前同套件正例/负例均红（`trait` 关键字与声明未支持）。
- [x] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数），正例断言具体输出值
  - 证据：C11 `build\matumc.exe` 全量 **467/467**（含 `allocator` 6/6，`test_trait_static_dispatch` 输出 `11\n22`、`test_trait_pointer_return` 输出 `1\n0`）；L2 固定点 `l2_stage3.exe` 下 `allocator` 6/6。
- [x] `.\verify.ps1` 全绿（记录退出码与用例总数）
  - 证据：文档三项门禁 `check_docs.py` 0 error、`doc_version.py --check` 0 error（74 份）、`gen_docs_site.py --check` 0 error；C11 全量 467/467、L2 固定点 12 模块一致。
- [x] `bootstrap` 固定点：12 模块 SHA256 一致（改动涉及代码生成）
  - 证据：`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 输出 `native L2 bootstrap OK (12 modules)`，module 0–11 的 `l2_stage2.exe_*.asm` 与 `l2_stage3.exe_*.asm` SHA256 逐一相等。
- [x] IR 快照：`--ir` 可见静态分派只见具体 `call`，无 `call.indirect`/虚表符号
  - 证据：C11 `matumc --ir tests/allocator/test_trait_static_dispatch.mtm` 显示 `consume__Tf22a6288` 内 `call alloc_raw(%t2, %t4, %t5)` 直接调用，无 `call.indirect`/vtable/RTTI；L2 前端尚无独立 `--ir` 阶段（已知差异），由 `-S` 汇编与运行结果验证。
- [x] 双前端：C11 与 L2 对正例/负例一致
  - 证据：`tests/allocator` 6 条在 C11 `matumc.exe`、`l2_stage1.exe`、`l2_stage3.exe` 均 6/6；负例诊断一致命中 `does not implement trait 'Allocator'` / `trait method cannot have a body` / `cannot be used as a type`。
- [x] 受控文档按版本锁 `--bump` 且与改动同批；本卡只升一轮
  - 证据：9 份受控文档一次 `--bump`（01-charter 0.7→0.8、02-glossary 0.9→0.10、03-requirements 0.23→0.24、05 0.9→0.10、06 0.35→0.36、07 0.50→0.51、00-index 0.28→0.29、adr/README 0.26→0.27、ADR-0035 0.1→0.2），`doc_version.py --check` 0 error。
- [x] 追踪矩阵 FR-33 行状态据实更新
  - 证据：`docs/07-traceability.md` FR-33 行改为「部分实现（v1 第一刀）」，列明已落地面、测试证据、已知限制与待办切片。
- [ ] 提示音：done（以文字汇报）
- [x] DoD 任务级清单全部勾选（除提示音外）

## 需要同步的文档

- [ ] `07-traceability.md` FR-33 行（缺口 → 部分/已覆盖，写明关闭证据用例）
- [ ] `06-low-level-design.md` §4/§5/§6 trait 语法与诊断契约（目标态 → 已实现）
- [ ] `05-high-level-design.md` §3 双前端对照（两侧均未实现 → 已实现）
- [ ] `02-glossary.md` §1 trait 术语（目标态标注去除）
- [ ] `docs/adr/README.md`、`docs/00-index.md` ADR-0035 状态（Proposed → Accepted，本卡批准后）

## 实际改动 / 偏离项（已完成 2026-12-21T23:20:00+08:00）

- **C11 前端（已完成）**：`src/tokens.{h,c}`（`TOK_TRAIT` / 关键字表）、`src/lexer.c`（`trait` 关键字）、`src/ast.{h,c}`（`AST_TRAIT_DECL`、`func_type_bounds`、`trait_name`/`trait_methods` 字段、`ast_new_trait_decl`）、`src/parser.{h,c}`（`parse_trait_decl`、`func_first_group_is_type_params` 括号配对消歧并保留畸形输入既有诊断、`A: Trait` 约束解析、trait 名禁作类型）、`src/ir/irgen.c`（trait 注册表、`trait_impl_has_method`、`check_trait_bounds`、单态化前校验、跳过模板直接降级）。
- **L2 自举前端（已完成）**：`compiler/src/tokens.mtm`（`"trait"` 关键字）、`compiler/src/ast.mtm`（`AST_TRAIT_DECL()`=41）、`compiler/src/parser.mtm`（全局 trait 名表与注册、`parse_trait_decl`、`first_group_followed_by_paren` 括号配对消歧 + 旧启发式回退、约束解析、trait 名禁作类型）、`compiler/src/codegen_x64.mtm`（`mono_expand` 类型实参复合类型描述符 `TypeDesc`、`mono_parse_type_desc`/`mono_collect_type_args`、`mono_type_eq` 指针节点按 `elem_tok` 比较、`mono_check_trait_bounds` 签名匹配校验、`emit_unit_mod` 跳过 `gen_role==3` 模板）。
- **测试**：新增 `tests/allocator/`（`meta.json` + `test.ps1` + 2 正例 + 4 `compile_error` 负例）：
  - `test_trait_static_dispatch`：`trait Allocator` + `Result(pointer(byte), i32)` + `Arena` 实现，断言输出 `11` / `22`（同一实例复用观测运行时值）。
  - `test_trait_pointer_return`：trait 方法返回 `pointer(byte)`，实现签名匹配与静态分派，断言 `1` / `0`（本轮新增，暴露并修复 L2 `mono_type_eq` 指针类型比较 bug）。
  - 负例：`err_missing_impl`、`err_sig_mismatch`（均断言 `does not implement trait 'Allocator'`）、`err_trait_method_body`（`trait method cannot have a body`）、`err_trait_as_type`（`cannot be used as a type`）。
- **红/绿证据**：C11 实现前 0/5（`unexpected token 'trait'`），实现后 5/5；L2 实现并修复崩溃后 `l2_stage1.exe`/`l2_stage2.exe`/`l2_stage3.exe` 均 6/6；C11 全量 **467/467**；L2 全量 **429/452**（23 条失败均为既有 L2 固有差异：`ir_ssa` 14、`functions` 3、`os_primitives` 4、`basics/scope_token_lex` 1、`limits/test_many_symbols` 1，与 trait 改动无关）。
- **固定点**：`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → `native L2 bootstrap OK (12 modules)`，12 模块 `l2_stage2.exe_*.asm` 与 `l2_stage3.exe_*.asm` SHA256 逐一相等。
- **文档同步**：除本卡列出的 6 份外，据实同步 `docs/03-requirements.md` FR-33、`docs/01-charter.md` trait 条、`docs/adr/0035-*` 实施状态与 I-07 措辞（否则文档仍写「未实现」违反 I-07）；9 份受控文档同批 `--bump` 一次，文档三项门禁 0 error。
- **发现并记账的独立缺陷（BUG-025，Open）**：L2 前端对数组名做 `+` 指针算术不按元素大小缩放（`expr_ptr_depth` 未把数组 decay 计入 `ptr_depth`），导致 `dereference(a + i)` 按字节偏移、在 L2 编译带数组索引的新代码时触发 `0xC0000005`；本轮改为 `address(arr[0]) + idx` 规避，根因留待独立任务卡修（不在本卡白名单内）。
- **已知限制（诚实登记）**：
  1. 两个不同 struct 实现同一 trait 并都被实例化时，模板体内 trait 方法调用报 `no matching overload`（既有泛型单态化 + 重载消歧边界，非 trait 特有）；本卡正例用单实现 + 两次调用的方式验证分派，双实现正例推迟到后续切片。
  2. 缺方法实现与签名不符共用同一条 `does not implement trait '<Trait>': missing '<method>' with matching signature` 诊断（本轮修正 C11 早期 `undeclared function` 与模板体提前降级问题后，两前端一致）。
- **偏离项**：计划中的「两个 allocator 实现同一 trait 各自分派」正例因上述限制未纳入；新增 `test_trait_pointer_return` 作为指针返回类型签名的第二个正例。
- **提交状态**：待用户授权提交/推送。
