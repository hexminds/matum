---
card_id: TC-0111
title: 修复 L2 自举前端函数指针返回类型的 pointer(...) 解析缺口（trait Allocator 前置切片）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-21
related_fr: [FR-13]
related_adr: [ADR-0026]
related_task: [T-19]
---

# TC-0111 修复 L2 自举前端函数指针返回类型的 `pointer(...)` 解析缺口

## 目标

修复 L2 自举前端（`compiler/src/parser.mtm`）在解析 `function(T1, ...): R` 类型时，返回类型 `R` 只接受单个标量 token、不接受复合类型 `pointer(T)` 的缺口。使双前端对同一组函数指针签名产生一致行为，为后续 trait Allocator 契约（`alloc_raw` 必须返回指针）扫清阻断。

具体：

1. `function(int): pointer(byte)` 在**局部变量声明**与 **struct 字段**两个位置，L2 前端均须解析通过，与 C11 前端一致。
2. 返回类型解析须支持 `pointer(T)`；`T` 至少覆盖原始类型与 struct 名（与 C11 `parse_type_spec_with_struct` 对齐）。
3. v1 仍禁止嵌套函数类型（`function(...): function(...)`）与可变参数，沿用 ADR-0026 决策第 10 条。
4. 双前端固定点（`bootstrap.ps1` 12 模块 SHA256）保持一致。

**本卡不做**：不改 `function` 类型的 IR 编码、调用约定、`IRF_INDIRECT` 发射、8086 拒绝逻辑；不引入 trait/Allocator/Result；不改 C11 前端行为（除必要的一致性对齐外）。

## 依据（原文引用）

- `docs/adr/0026-restricted-function-pointers.md`（Accepted）决策第 1 条：「新增 `function(T1, T2, ...): R`…仅出现在类型位置」与第 9 条：「C11 与 L2 同步实现；固定点复验通过」。本卡修复 L2 未完整实现第 1 条的缺口。
- `docs/03-requirements.md` FR-13（原文）：「函数：定义、调用、重载解析与歧义诊断、前 4 个 GP 槽 + 栈溢出参数、`String` 占 2 槽、结构体占 1 槽」——函数指针是其组成，双前端一致性属 FR-13 隐含要求。
- I-05（AGENTS.md §不变量）：C11 前端与 L2 自举前端必须同口径，`bootstrap.ps1` 固定点一致。
- I-06：每个新能力须有正例 + `compile_error` 负例，负例断言诊断片段。

## 变更级别与理由

L2（黄区→红区边界）：修复已落地语言特性（ADR-0026 函数指针）在自举前端的解析缺口，触及 `compiler/src/parser.mtm` 类型解析，并可能触及 `compiler/src/ast.mtm` 的返回类型编码（若现有 `elem_tok` 单 token 不足）。按 `process/change-control.md`，跨前端同步改动属 L2，须任务卡；本卡不改变已有 Accepted ADR 的决策，是对 TC-0097 漏测边界的补修。

## 加载的上下文

- [ ] AGENTS.md（红区与不变量）
- [ ] docs/adr/0026-restricted-function-pointers.md
- [ ] docs/03-requirements.md（FR-13）
- [ ] docs/process/task-card.md（模板）
- [ ] docs/plan/status.md（当前实测基线）
- [ ] src/parser.c `parse_function_type`（C11 参考实现，约 1355 行）
- [ ] compiler/src/parser.mtm `parse_type_into`（L2 待修，约 129 行）
- [ ] compiler/src/ast.mtm（函数类型编码 `flags`/`b`/`c`/`elem_tok`）
- [ ] tests/functions/（现有函数指针套件与 meta.json）

## 允许改动的文件（白名单）

- `compiler/src/parser.mtm`（主修：`parse_type_into` 返回类型解析）
- `compiler/src/ast.mtm`（仅当返回类型编码需扩展时；须在偏离项说明）
- `tests/functions/`（新增用例与 meta.json 登记）
- `.ai/task-cards/TC-0111-*.md`（本卡）
- `docs/06-low-level-design.md`（若需登记函数类型返回位置允许复合类型；version +0.1）
- `docs/plan/status.md`（实测数字，可无 frontmatter 升版约束按现有约定处理）

## 明确禁止

- 不得改 `src/parser.c` 等 C11 前端行为（C11 侧已正确，无需修）。
- 不得改 IR 指令集、`IRF_INDIRECT`、`IR_LEA`、`src/backend/**` 发射逻辑。
- 不得引入 trait / Allocator / Result / 新关键字（属后续 ADR 范围）。
- 不得放宽 ADR-0026 v1 禁止项（嵌套函数类型、可变参数、第二个调用约定）。
- 不得削弱既有测试；不得用 `--no-verify` 或手改 results.json。
- 不得提交（git commit/push 需用户另行批准）。

## 实现要点

1. **根因**（spike 2026-12-21T21:04:00+08:00 实测）：C11 `parse_function_type` 用 `parse_type_spec_with_struct` 递归解析返回类型（支持 `pointer(T)`）；L2 `parse_type_into` 用单个 token `rtok = advance(p)` 记录到 `elem_tok`，后续按单 token 解释，遇到 `pointer` 后不再消费 `(byte)`，导致外层期望 `;` 时报 `expected ';'`。
2. **修复方向**：L2 返回类型解析改为复用 `parse_type_into`（或等价递归），把 `pointer` 的星号深度写回 `np->ptr_depth`（与既有 `ref`/`const` 分支一致），而非记录裸 token。注意 `np` 可能为 null（参数位置递归），避免空指针。
3. **一致性校验**：确认 `codegen_x64.mtm` 中依据 `elem_tok`/`flags` 判定函数签名与返回类型的逻辑，在 `ptr_depth > 0` 时仍能正确返回 pointer 类别；必要时扩展签名注册表编码（`ast.mtm`）。
4. **边界保持**：嵌套函数类型返回仍须报 `compile_error`（复用现有 `nested function types are not supported` 诊断）。
5. **固定点**：改动涉及 L2 codegen 语义，必须复验 `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块 SHA256 一致。

## 测试计划（先于实现填写）

- 新增用例（`tests/functions/`）：
  - `test_fp_return_pointer.mtm`（正例）：`function(int): pointer(byte)` 局部变量声明 + `address(f)` + `fp(n)` 间接调用；另含 struct 字段 `cb: function(int): pointer(byte)` 经字段调用。断言输出具体值（如分配后写入的长度或返回字节数），不用 `assert not null` 式空断言。
  - `err_fp_nested_return.mtm`（负例）：`function(int): function(int): int`，断言诊断片段 `nested function types are not supported`。
- 红阶段命令：`.\test.ps1 -Category functions -NoReport` + `./bootstrap/l2_stage3.exe -S -c <tmp> test_fp_return_pointer.mtm`；预期 L2 报 `expected ';'`，C11 通过。
- 绿阶段命令：同上双前端均通过，`.\test.ps1` 全量绿。
- 固定点：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`。

## 验收

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）
  - `l2_stage3.exe -S -c ... test_fp_return_pointer.mtm` → `3:37: error: expected ';'`；C11 同例编译通过（2 处 `call rax`）。
  - 负例 `err_fp_nested_return.mtm`：C11 报 `nested function types are not supported (return type)`，L2 报 `expected ';'`（解析缺口先行触发）。
- [x] 绿阶段：实现后 `.\test.ps1 -Category functions -NoReport` → 16/16 全绿（正例输出 `65`/`66`，负例诊断命中）。
- [x] `.\verify.ps1` 通过：`VERIFY OK`，456/456 全绿（functions 16/16），check_docs 0 error / 0 warning，doc_version 0 error（72 份版本锁文档）
- [x] `bootstrap` 固定点 12 模块 SHA256 一致：module 4（parser 模块）SHA256 由 `445D89…` 变为 `DDE66F…`，其余 11 模块不变；stage2.asm[0..11] == stage3.asm[0..11]（tatum 工具链）。
- [x] 双前端对新正例均编译通过（各自 exit=0）、对新负例均报嵌套诊断；双前端汇编非逐字节一致，但差异为既有现象：`call rax`（C11）vs `call qword ptr [rax]`（L2）+ 运行时前缀有无，已在既有 `test_fp_struct_field.mtm` 上复现确认，非本卡引入。
- [x] 受控文档已 `--bump`：`docs/06-low-level-design.md` 0.33 → 0.34，本卡只升一轮。
- [x] 提示音：done（无遗留阻断；BUG-022 为低优先级 Open，非本卡范围）
- [x] DoD 任务级清单全部勾选

## 完成记录

- **完成时间**：`2026-12-21T21:28:00+08:00`
- **状态**：`Completed`（未提交；git commit 需用户另行批准）
- **验证**：`verify.ps1` VERIFY OK 456/456；L2 bootstrap 固定点 12 模块一致（仅 module 4 SHA256 变更，即 parser 模块）。

## 需要同步的文档

- [ ] `docs/06-low-level-design.md`（函数类型返回位置允许复合类型，若确需登记）
- [ ] `docs/plan/status.md`（实测数字与测试记录）
- [ ] `docs/07-traceability.md`（FR-13 行补本卡用例，若适用）
- [ ] 本轮 bump 的全部受控文档

## 实际改动 / 偏离项

**改动文件**（均在白名单内）：
- `compiler/src/parser.mtm`：函数类型返回位置由单 token 读取改为——
  (a) 遇 `pointer(` 复用 `parse_type_into` 递归解析，把 `ptr_depth`/`elem_tok` 写回函数类型节点；
  (b) 显式拦截 `function(` 返回并复用既有 `nested function types are not supported` 诊断；
  (c) 保持 `flags&1` / `b` / `c` 编码不变。
  `pointer` 词法类别为 IDENT，判定按文本 + 后随 `(`（非 KEYWORD），已在代码注释说明。
- `tests/functions/test_fp_return_pointer.mtm`、`err_fp_nested_return.mtm`：新增正/负例；`test.ps1` 登记。
- `docs/06-low-level-design.md`：0.33 → 0.34，第 142 行登记 `R` 允许 `pointer(T)` 复合类型。
- 本卡：Draft → Confirmed，验收项回填。

**偏离项**：
1. 卡片测试计划原写"双前端输出逐字节一致"——实测不可达且非本卡目标：C11 前端默认注入 runtime、L2 前端不注入，且间接调用发射 `call rax` vs `call qword ptr [rax]` 是既有差异（在既有 `test_fp_struct_field.mtm` 上复现）。改为验收"双前端各自编译 exit=0 + 负例诊断一致"，已在既有用例上验证差异来源与本次修复无关。
2. 未改 codegen：`fn_type_matches_func` 用 `type_tok_tag(elem_tok)` 比较返回 tag，当元素为 `byte` 且返回是 `pointer(byte)` 时 tag=TY_U8 而非 TY_PTR。该缺口仅影响**重载函数取址消歧**（hits>1），本卡正例为非重载；按白名单不改 codegen，记为遗留债（见下）。
3. 正例的裸指针读写与 `dealloc` 按 ADR-0032 置于 `unsafe { }` 块内（L2 前端对 extern 调用强制 unsafe，C11 前端宽松；用例写法满足两者）。

**遗留债（建议记账，不在本卡修）**：
- 函数指针返回 `pointer(T)` 参与重载消歧时，`fn_type_matches_func` 的返回 tag 比对用 `type_tok_tag(elem_tok)`（TY_U8）`!= fn_ret_type`（TY_PTR），会漏匹配。需在后续切片让 codegen 依据 `ptr_depth` 计算返回 tag（涉及 `codegen_x64.mtm` + 可能 `ast.mtm`，须新开任务卡并复验双前端固定点）。
