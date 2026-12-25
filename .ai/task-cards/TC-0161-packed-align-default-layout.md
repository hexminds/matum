---
card_id: TC-0161
title: T0③ 落地 #[packed] / #[align(N)] 与裸 struct 默认布局统一，并批准 ADR-0047
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-25
related_fr: [FR-36, FR-35]
related_adr: [ADR-0049, ADR-0047]
related_task: []
---

# TC-0161 T0③ 布局属性与默认布局统一（含 ADR-0047 契约批准）

## 目标

在 C11 与 L2 双前端落地 `#[packed]`（`#[layout(packed)]` 等价简写）与 `#[align(N)]`（struct/class 类型级对齐下限，N ∈ {1,2,4,8,16}），将 C11 裸 struct 默认布局统一为与 `#[layout(C)]` 相同的自然字段对齐规则（保留 C11 `LAYOUT_DEFAULT` 最小 `size_of=8` 与 L2 mode 0 一致），兑现 x86-64 局部栈变量、全局变量、数组元素与嵌套字段的真实地址满足 `address(v) % align_of(T) == 0`；同时将 ADR-0047（`extern let`）从 `Proposed` 转为 `Accepted` 并冻结 S1+S4 双前端同卡契约（代码由后续 TC-0162 实施，不在本卡写 `extern let` 代码）。

## 依据（原文引用）

- FR-36 验收标准（本卡新增写入 `docs/03-requirements.md`）：「`#[packed]` 与 `#[layout(packed)]` 字段偏移/size_of/align_of 完全一致；`#[align(N)]` 字段偏移保持基础布局不变、`align_of = max(基础对齐, N)`、`size_of` 为 `align_of` 整数倍；裸 struct 默认字段偏移与 `#[layout(C)]` 一致且 C11/L2 默认 `size_of`/`align_of` 一致；N ∉ {1,2,4,8,16} 或非整数字面量报 `align attribute requires N to be a power of two between 1 and 16`，非 struct/class 目标报 `layout attribute must precede a struct or class`（`#[packed]`）或 `align attribute must precede a struct or class`（`#[align(N)]`）；x86-64 局部、全局、数组元素、嵌套字段运行时地址均满足 `% align_of(T) == 0`」
- FR-35（ADR-0047 `extern let`）：本卡只完成 ADR-0047 `Accepted` 与契约链冻结，代码实现归 TC-0162（S1+S4 同卡）。
- 设计章节：`06-low-level-design.md` §4 类型与布局契约 / §6 诊断契约 / §12 L2 契约；`05-high-level-design.md` §3 双前端能力对照；`design/keywords.md` §3。
- ADR：ADR-0049（Accepted，本卡新建）、ADR-0047（本卡由 Proposed 转 Accepted）、ADR-0048（格式先例）、TC-0046 / ADR-0046 前布局历史（BUG-061 默认布局分歧）。

## 变更级别与理由

L2：新增语言属性语法（`#[packed]`、`#[align(N)]`）、改变裸 struct 默认类型布局契约（`06-low-level-design.md` §10 明列「类型布局」变更属 L2），并改变 `ADR-0047` 状态机状态。不触及 `01-charter.md` I-01～I-12 不变量本身。

## 用户已拍板决策（2026-12-25，勿再改口径）

1. `#[packed]` = `#[layout(packed)]` 等价别名，共用 `LAYOUT_PACKED` 路径与目标诊断 `layout attribute must precede a struct or class`。
2. `#[align(N)]` v1 N 合法域 `{1,2,4,8,16}`；>16 留给后续高对齐段/链接器切片；`#[align(N)]` 可与 `#[layout(...)]` / `#[packed]` 叠加。
3. 裸 struct 默认统一：C11 `LAYOUT_DEFAULT` 字段对齐改为与 `LAYOUT_C` 相同，仅保留最小 `size_of=8`；L2 mode 0 不变（L2 mode 0 字段对齐与 mode 1 现况本就相同）。
4. 存储真实对齐承诺（x86-64 局部栈、全局、数组元素、嵌套字段）写入 ADR-0049，测试硬性断言 `% 16 == 0` 等具体值。
5. ADR-0047 批准为 `Accepted`，S1+S4 双前端合并到后续一张卡 **TC-0162** 实现。
6. 用户授权本卡**两次 `git commit`（不 push）**：第 1 次契约冻结批（含 ADR-0049 0.1 与 ADR-0047 0.2），第 2 次实现+测试+状态文档批。同一受控文档跨两次提交各升一轮 `+0.1` 不违反版本锁「一次提交不许连升两级」；任务卡模板「一张卡一轮」在此按用户显式授权的两提交切分记录为卡偏离说明。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md（不变量）、docs/03-requirements.md、docs/05-high-level-design.md §3、docs/06-low-level-design.md §4/§6/§10/§12
- [x] docs/process/task-card.md、docs/process/document-versioning.md、docs/adr/0047、0048
- [x] src/ast.h、src/ast.c（`struct_registry_register`）、src/parser.c（`parser_parse_program`）、src/backend/x64_ir.c、src/backend/backend.h
- [x] compiler/src/parser.mtm（`parse_program`）、compiler/src/codegen_x64.mtm（`register_struct` / `add_local_ex`）

## 允许改动的文件（白名单）

### 第 1 批（契约冻结提交）
- `.ai/bug-log.md`
- `.ai/task-cards/TC-0161-packed-align-default-layout.md`
- `.ai/task-cards/README.md`
- `docs/00-index.md`
- `docs/03-requirements.md`
- `docs/05-high-level-design.md`
- `docs/06-low-level-design.md`
- `docs/07-traceability.md`
- `docs/adr/README.md`
- `docs/adr/0047-extern-data-and-linker-symbols.md`
- `docs/adr/0049-packed-align-and-default-layout.md`（新建，version 0.1，Accepted）
- `docs/design/keywords.md`

### 第 2 批（实现与收口提交）
- `src/ast.h`、`src/ast.c`、`src/parser.c`
- `src/backend/backend.h`、`src/backend/backend_masm.c`、`src/backend/backend_gas.c`、`src/backend/backend_8086.c`、`src/backend/x64_ir.c`
- `compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`
- `tests/layout/`（新增正/边界/负例 `.mtm`、`meta.json` 如需、注册 `test.ps1`；既有断言仅当钉住旧默认非 C 布局分歧时按 ADR-0049 修正并在偏离项说明）
- 若裸 struct 默认布局统一导致其他套件既有断言钉住旧默认分歧值，允许仅修改该断言并在任务卡偏离项逐条列出（不得删用例或放宽断言）
- 文档收口（第 2 轮升版）：`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/plan/status.md`、`docs/plan/type-system-and-utf8-plan.md`、`docs/design/keywords.md`（如有）
- `.ai/task-cards/TC-0161-packed-align-default-layout.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`、`.ai/sessions/SESSION-20261225-27.md`

明确禁止修改：`extern let` 任何实现代码（属 TC-0162）、`src/ir/` 平台方言、`01-charter.md` 不变量、其他仓库文件。

## 明确禁止

- 不改 I-01～I-12；不在 `src/ir/` 写汇编助记符/寄存器名；不按进程名杀进程；不 push；不使用 `taskkill /IM`。
- 不用删除/跳过/放宽断言方式让测试变绿。
- 不在本卡实现 ADR-0047 `extern let` 或 N>16 对齐。

## 实现要点

1. C11 `ASTNode` 增 `explicit_align`（字节数 N，0 表示未指定；clone 处同步拷贝）。`struct_registry_register`：`LAYOUT_DEFAULT` 走与 `LAYOUT_C` 相同的字段对齐分支（嵌套 struct 用 `sub->total_align`），`max_align` 初值 1；`total_align = max(layout == LAYOUT_PACKED ? 1 : max_align, explicit_align)`；`total_size` 按 `total_align` 向上取整，非 packed 保留 `LAYOUT_DEFAULT` 最小 8（L2 mode 0/1 既有最小 8 不动）。
2. C11 parser：`#[packed]` 复用 `pending_layout = LAYOUT_PACKED`；`#[align(N)]` 解析整数字面量并校验 N ∈ {1,2,4,8,16}，设 `pending_align`；非 struct/class 目标（含 `public/package/private` 修饰与 `enum`）在既有 pending 检查区报统一诊断并清零状态。
3. C11 存储对齐：`slot_add` / `slot_add_reusable` 对 struct 变量/struct 数组按 `total_align`（≤16）对齐 `stack_size`（A>8 不复用 pool）；`Backend` 增加 `emit_data_align` 钩子（MASM/Tatum `ALIGN %d`、GAS 对应伪指令），`.data`/BSS 全局 struct/struct 数组标签前输出对齐指令。
4. L2：`sp.flags` bits 8..10 编码 `align_code`（0=无，1..5 对应 1/2/4/8/16），`register_struct` 字段对齐上限 8→16，`total_align = max(base_total_align, explicit_al)`，非 packed 尾部按 `total_align` 补齐（mode 3 仅当 `explicit_al > 1` 时补齐，min size 规则不变），`st_aligns` 写 `total_align`。`add_local_ex` 与全局 `.data` 发射按 `total_align` 对齐（全局插 `ALIGN n`，L2 汇编器为 `tatum --syntax=masm`）。检查所有读取 `AST_STRUCT_DECL flags` 处不读 bits 8..10。
5. 8086-rom：布局元数据一致计算；存储地址对齐承诺只覆盖 x86-64，在 ADR-0049 写明。

## 测试计划（先于实现填写）

- 套件：`tests/layout/`（C11 `build\matumc.exe` 与 L2 `bootstrap\l2_stage3.exe` 各跑一遍）
  - 正例 `layout/packed_align_layout`：覆盖 `#[packed]` 等价、`#[align(2/4/8/16)]` 偏移不变与 size/align、`#[packed] #[align(16)]` 叠加、嵌套 `#[align(16)]`、裸 struct 默认 offsets/size/align 与 `#[layout(C)]` 字段偏移一致、局部/全局/数组/嵌套字段运行时 `address(v) % align_of(T) == 0` 断言。
  - 负例：`layout/err_align_bad_power`（N=3，断言 `align attribute requires N to be a power of two between 1 and 16`）、`layout/err_align_too_large`（N=64）、`layout/err_align_zero`（N=0）、`layout/err_align_non_literal`（标识符或浮点）、`layout/err_align_on_func`（断言 `align attribute must precede a struct or class`）、`layout/err_packed_on_func`（断言 `layout attribute must precede a struct or class`）、`layout/err_align_on_enum`。
- 红阶段命令：`.\test.ps1 -Category layout -Compiler build\matumc.exe -NoReport` 与同参数换 `bootstrap\l2_stage3.exe`（实现前新正例与负例失败，既有 5 条通过）。
- 绿阶段命令：同上两套编译器 layout 套件全过；再跑 `.\verify.ps1`、`.\bootstrap.ps1 -NoClean -Mode l2`、`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 全量并比对 42 条既有失败集合（新增失败=0）。

## 验收

- [ ] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [ ] 绿阶段：C11 与 L2 layout 套件全绿并记录实际通过数
- [ ] `.\verify.ps1` 全绿（四项全过）
- [ ] `.\bootstrap.ps1 -NoClean -Mode l2` 固定点 12 模块 stage2==stage3 一致
- [ ] L2 全量失败集合相对基线（42 条既有）新增为 0（本卡新增用例 L2 全过）
- [ ] ADR-0049 为 Accepted 0.1 起版；ADR-0047 转 Accepted 且明确 TC-0162 S1+S4；FR-35/FR-36 与追踪矩阵同步，`check_docs.py` 与 `doc_version.py --check` 通过
- [ ] 提示音：done

## 需要同步的文档

- 第 1 批 bump：`docs/00-index.md`、`docs/03-requirements.md`、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/adr/README.md`、`docs/adr/0047-extern-data-and-linker-symbols.md`、`docs/design/keywords.md`
- 第 2 批（若正文再改）bump：上述双前端对照/布局/追踪行改「已落地」者，以及 `docs/plan/status.md`、`docs/plan/type-system-and-utf8-plan.md`

## 实际改动 / 偏离项（完成后填写）

（待实现收口时填写）
