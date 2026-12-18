---
card_id: TC-0097
title: T-19c 受限函数指针（function 类型 + address(fn) 取址 + fp(args) 间接调用，双前端同步）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-18
related_fr: [FR-13, FR-28]
related_adr: [ADR-0026]
related_task: [T-19]
---

# TC-0097 T-19c 受限函数指针

## 目标

按 ADR-0026 的可执行边界，在 C11 前端（`src/`）与 L2 自举前端（`compiler/src/`）同步落地受限函数指针：

1. 类型表达式 `function(T1, T2, ...): R`（仅出现在类型位置；`R` 为 `void` 表示无返回；v1 不做 `type` 别名、不做嵌套函数类型、不做可变参数）。
2. 值语义：指针宽度（x64 8 字节）、可空（可赋值 `null`）。
3. `address(fn)` 返回 `function(...): R` 值；重载函数名不可直接取址，必须 `cast` 到具体 `function` 类型消歧后才允许。
4. 间接调用 `fp(args)`，`fp` 为 `function` 类型，参数/返回约定与直接调用完全一致（Win64 ABI）。
5. 结构式精确匹配（参数列表 + 返回类型逐一相等），无协变/逆变/隐式转换；`function` 与 `pointer(T)` 互不隐式转换，仅允许显式 `cast` 到 `pointer(byte)`/`pointer(u8)` 做未检查往返。
6. IR：`IR_CALL` 增加 `IRF_INDIRECT` 标志，被调方为操作数 `a`（函数指针值）；`IR_LEA` 接受函数符号产出函数地址。不新增汇编方言/寄存器名。
7. x64 发射：函数地址用 RIP 相对 `lea` 载入易失寄存器，随后 `call <reg>`；其余（shadow space、GP 槽、sret）不变。
8. `8086-rom`：`function` 类型与间接调用一律 `compile_error`（16 位 far call 不支持），符合 FR-28。
9. 双前端同步实现，`bootstrap.ps1` 固定点复验通过。

v1 禁止项（ADR-0026 决策第 10 条）：闭包/lambda/捕获、嵌套函数类型、可变参数函数指针、第二个调用约定、`type` 别名、重载函数地址的自动消歧。

## 依据（原文引用）

- `documents/adr/0026-restricted-function-pointers.md`（Accepted，2026-12-18 批准）决策第 1～10 条：「新增 `function(T1, T2, ...): R`…」「重载函数名不可直接取址，必须 `cast` 到具体 `function` 类型消歧后才允许」「`IR_CALL` 增加间接标志 `IRF_INDIRECT`，被调方为操作数 `a`」「`8086-rom`：`function` 类型与间接调用一律 `compile_error`」「C11 与 L2 同步实现；固定点复验通过」。
- `documents/03-requirements.md` FR-13（原文）：「函数：定义、调用、重载解析与歧义诊断、前 4 个 GP 槽 + 栈溢出参数、`String` 占 2 槽、结构体占 1 槽」——本卡将 FR-13 验收标准补充函数指针用例（正例 + `compile_error` 负例）。
- `documents/03-requirements.md` FR-28（原文）：`8086-rom` 对不支持特性必须显式 `compile_error`，不得静默降级。
- ADR-0026「不变量合规检查」：I-02 / I-03 / I-05 / I-06 / I-10 均受影响，实现须逐项满足。

## 变更级别与理由

L2（红区）：新增语言特性，触及类型系统（`VarType` 编码 + 函数签名注册表）、解析器（`function` 类型语法）、IR 指令集（`IRF_INDIRECT` 标志 + `IR_LEA` 函数符号）、x64 后端（`lea`/`call reg` 发射）与自举前端（`codegen_x64.mtm`）。已有 Accepted ADR-0026 授权（I-10）。双前端同步（I-05）强制本卡不可拆分。

## 加载的上下文

- [x] AGENTS.md（含红区与不变量）
- [x] documents/adr/0026-restricted-function-pointers.md（本卡授权边界）
- [x] documents/plan/status.md（v0.107，全量 389/389）
- [x] documents/plan/roadmap.md（T-19 行）
- [x] documents/03-requirements.md（FR-13、FR-28）
- [x] documents/05-high-level-design.md §4（函数类型目标语法）
- [x] documents/06-low-level-design.md（类型系统与 IR 指令集）
- [x] documents/process/task-card.md（模板）
- [x] src/ast.h、src/ast.c（类型编码与 struct 注册表先例）
- [x] src/parser.c（`parse_type_spec_with_struct`）
- [x] src/ir/ir.h、src/ir/irgen.c（IR 指令与 `address`/间接调用落位）
- [x] src/backend/x64_ir.c、src/backend/x64_common.c（发射与 `type_size`）
- [x] compiler/src/codegen_x64.mtm（自举前端同步面）
- [x] tests/functions/test.ps1、meta.json（FR-13 测试结构）
- [x] .ai/task-cards/TC-0092-*.md（同级别 L2 任务卡格式参考）

## 允许改动的文件（白名单）

- `src/ast.h`、`src/ast.c`（`TYPE_FN` 类别 + 函数签名注册表 + 类型工具函数）
- `src/parser.c`（`function(...): R` 类型解析）
- `src/ir/ir.h`（`IRF_INDIRECT` 标志）、`src/ir/irgen.c`（`address(fn)`、间接调用 lowering、签名匹配/消歧）、`src/ir/ir.c`（`--ir` dump）
- `src/backend/x64_ir.c`（`IR_LEA` 函数符号 + `IR_CALL` 间接发射）、`src/backend/x64_common.c`（`type_size`/`is_64bit_type` 认函数类型）、`src/backend/backend_8086.c` 等（8086 对 `function` 显式 `compile_error`）
- `compiler/src/codegen_x64.mtm`（自举前端同步：`function` 类型、`address(fn)`、间接调用、8086 拒绝）
- `tests/functions/`（正例 + `compile_error` 负例 + `test.ps1` 登记）
- `.ai/task-cards/TC-0097-*.md`（本卡）
- `.ai/sessions/SESSION-20261218-*.md`（交接记录，新建）
- 受控文档（各 `+0.1`）：`documents/03-requirements.md`（FR-13 用例数）、`documents/07-traceability.md`、`documents/plan/roadmap.md`（T-19 状态）、`documents/plan/status.md`（数字）、`documents/05-high-level-design.md`（§4 语法）、`documents/06-low-level-design.md`（签名注册表 + `IRF_INDIRECT`）

## 明确禁止

- 不得引入闭包/lambda/捕获环境；不得引入嵌套函数类型（`function` 参数/返回再为 `function`）；不得引入可变参数函数指针；不得引入第二个调用约定；不得引入 `type` 别名；不得对重载函数地址做自动消歧（ADR-0026 v1 禁止项）。
- 不得在 IR 层引入汇编方言文本、寄存器名、段名或 ABI 常量（I-02）。
- 不得触碰 `tests/x64_os/`、`tests/rom8086/` 内核/引导器资产（本卡只允许在 8086 后端加拒绝诊断，不实现 8086 函数指针）。
- 不得实现 T-19d 堆钩子（`malloc`/`free`/`new`/`delete`）或高半核迁移——后续子切片。
- 不得自行 `git commit`（提交需用户另行授权）。

## 实现要点

1. **类型编码（`src/ast.h`/`src/ast.c`）**：新增 `TYPE_FN` 类别（复用高位编码，仿 `TYPE_POINTER_FLAG` 的位编码思路），函数类型编码为 `TYPE_FN | (sig_id << 8)`；新增函数签名注册表（仿 `struct_registry`）：记录返回类型 + 参数个数 + 参数类型数组 + 参数结构名数组，`fn_sig_register`/`fn_sig_lookup` 去重。`var_type_name` 打印 `function(...): R`；`type_size` 返回 8、`is_64bit_type` 返回 1。
2. **类型解析（`src/parser.c`）**：`parse_type_spec_with_struct` 识别 `TOK_FUNCTION`，解析参数类型列表与 `:` 后的返回类型，注册签名并返回 `TYPE_FN | (sig_id << 8)`。
3. **取址（`src/ir/irgen.c`）**：`address` 分支新增 `AST_IDENT` 命中函数符号的分支——按函数名在 `g_functions` 解析：0 个报「未声明函数」、1 个取签名、多个（重载）报「重载函数名不可直接取址，需 cast 消歧」；构造 `function` 类型 temp，发射 `IR_LEA`（`a.kind = IRV_FUNC`，并带 `sym_*` 字段）。
4. **间接调用（`src/ir/irgen.c`）**：调用 lowering 识别被调表达式为 `function` 类型（`AST_IDENT` 解析为局部/全局 `function` 变量，或 `address(...)` 直接调用），发射 `IR_CALL` + `IRF_INDIRECT`，`a` 为函数指针值操作数；签名匹配（参数逐一相等）在 irgen 完成，不匹配报 `compile_error`。
5. **IR（`src/ir/ir.h`/`ir.c`）**：`IR_CALL` 加 `IRF_INDIRECT`；`--ir` dump 间接调用标注 `.indirect`。
6. **x64 发射（`src/backend/x64_ir.c`）**：`IR_LEA` 的 `a.kind == IRV_FUNC` 走 `emit_symbol_lea`（RIP 相对 `lea`）存入目标；`IR_CALL` 带 `IRF_INDIRECT` 时先把 `a` 载入易失寄存器（`rax`/`r10`/`r11`），再 `call <reg>`，其余 ABI 落位不变。
7. **8086 拒绝（`src/backend/backend_8086.c`）**：解析到 `function` 类型或 `IRF_INDIRECT` 时显式 `compile_error`。
8. **自举同步（`compiler/src/codegen_x64.mtm`）**：`node_type_tag`/`expr_type_tag` 增加 `function` 分支；类型解析、`address(fn)`、间接调用、8086 拒绝同口径；固定点复验。
9. **测试（`tests/functions/`）**：正例（函数指针传参/返回、`struct` 字段回调、`null` 赋值、间接调用）；负例（签名不匹配、重载未消歧、`8086-rom` 拒绝）；`test.ps1` 登记。

## 测试计划（先于实现填写）

- 新增用例：`tests/functions/` 下新增正例若干（`test_function_pointers.mtm` 等）与负例若干（`err_fp_sig_mismatch.mtm`、`err_fp_overload_uncast.mtm`、`err_fp_8086.mtm`）。
- 红阶段：只落测试（`test.ps1` 登记 + 用例文件），运行 `.\test.ps1 -Category functions -NoReport`，预期新增用例全部 FAIL（类型/语法当前不支持，编译报错或输出不符），原有 functions 用例保持 PASS。
- 绿阶段：实现后 `.\test.ps1 -Category functions -NoReport` 全绿。

## 验收

- [ ] 红阶段：新增用例先失败且原有用例不回退（接手时实现已半落地，本次未见可复现的红阶段记录；不补写假证据）
- [x] 绿阶段：`functions/` 全绿（14/14，新增 3 正例 + 3 负例）
- [ ] `.\test.ps1 -NoReport` 全量通过：实测 388/395；7 条 `git/` 用例被宿主 MSYS 命名对象权限错误阻塞（见偏离项），退出码 1
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点复验通过（12 模块 SHA256 一致，本轮两次重建均通过）
- [x] `--ir` 可观察 `IRF_INDIRECT` dump 与函数符号 `IR_LEA`（`call.indirect(...)`、`lea, func:add`）
- [x] 8086-rom 对 `function`/间接调用显式 `compile_error`（双前端手跑均报 `function pointer is not supported on target 8086-rom`）
- [x] 受控文档已 `--bump` 且本卡只升一轮；`doc_version.py --check` 0 error、`check_docs.py` 0 error/0 warning、`gen_docs_site.py --check` 0 error
- [ ] 提示音：done（实际发 `attention`：统一门禁因宿主环境红）
- [ ] DoD 任务级清单全部勾选（受上项宿主环境阻塞）

## 需要同步的文档

- [x] `documents/plan/roadmap.md` — T-19 状态推进（函数指针评估已落地）
- [x] `documents/plan/status.md` — 实测数字 + TC-0097 摘要（含宿主 git 阻塞说明）
- [x] `documents/03-requirements.md` — FR-13/FR-28 验收标准补充函数指针用例与 8086 拒绝
- [x] `documents/07-traceability.md` — FR-13/FR-28 行补充函数指针用例（TC-0097）
- [x] `documents/05-high-level-design.md` — §3 对照表登记双前端能力（L1 未实现）、§4 数据流加 `IR_LEA`/`IRF_INDIRECT`
- [x] `documents/06-low-level-design.md` — 登记签名注册表、`IRF_INDIRECT`、函数类型布局与间接调用约定

## 实际改动 / 偏离项（完成后填写）

- 实现范围与卡一致，双前端同步；L2 额外补齐了 L2 侧的签名个数/类型诊断与重载未消歧
  诊断（卡内只要求「结构式精确匹配」「重载不可自动消歧」，未限定诊断只由 C11 给出）。
- L2 间接调用采用 `call qword ptr [rax]`（先把函数指针落到暂存槽）：`tatum` 拒绝
  `call rax`，MASM 亦接受该形式；与 ADR-0026「`call <reg>`」的措辞有语法差异，语义等价。
- L1 自举前端 `matumc.mtm` 未支持函数指针，已在 HLD §3 登记（RISK-01 覆盖），
  本卡白名单不含 L1，未改。
- 全量门禁因宿主 Git-for-Windows `sh.exe` 的 `NtCreateDirectoryObject(...): 0xC0000022`
  权限错误未能通过：`git/` 7/8 失败，其余 30 套件含 `functions` 14/14 全绿；
  `.\verify.ps1` 同样止步于 build+test 的这 7 条。未改测试、未放宽断言、未伪造通过。
- 受控文档各 +0.1，仅升一轮；`documents/site/` 已重新生成（66 页）。
- 未执行 `git commit`（卡内明确禁止）。交接见 `.ai/sessions/SESSION-20261218-01.md`。
