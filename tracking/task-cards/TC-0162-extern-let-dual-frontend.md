---
card_id: TC-0162
title: 落地 extern let 外部数据符号声明（ADR-0047 S1+S4 同卡双前端）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-35]
related_adr: [ADR-0047, ADR-0032, ADR-0014, ADR-0022]
related_task: [TC-0161]
---

# TC-0162 `extern let` S1+S4 同卡双前端实现

## 目标

在 C11 前端与 L2 自举前端（`compiler/src/*.mtm`）同一任务卡内实现 ADR-0047 的 S1 外部数据符号声明 `extern let`：仅顶层、显式类型、无初值、保留原始链接名（不改名）、同类型幂等去重/类型冲突与定义性 `let` 冲突诊断、读/写/`address()` 取址受 `unsafe` 边界约束、C11 经 `IRGlobal.is_extern`（及预留 `is_readonly`）传递、后端按需发射 `EXTERN`/`extern`、8086-rom 显式拒绝。

## 依据（原文引用）

- FR-35（`docs/03-requirements.md`）验收标准原文：「`extern let` 跨 C/汇编/链接脚本符号读写与 `address()` 正例、`unsafe` 外访问/局部声明/带初值/重复类型冲突/8086-rom `compile_error` 负例双前端一致；根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致」
- `docs/06-low-level-design.md` §2 外部数据符号全局项行、§4 外部数据符号声明契约、§4 裸机调用与参数约束补充、§6 `extern let` 诊断行。
- `docs/adr/0047-extern-data-and-linker-symbols.md`（version 0.2，status: Accepted，D1～D6、C1～C6）。
- AGENTS.md §4 L2 自举前端护栏（BUG-043 / TC-0135）与 §12 跨模块可见性/枚举读取点要求。

## 变更级别与理由

L2：新增顶层语言声明形态 `extern let`、扩展 `IRGlobal`（增 `is_extern` / `is_readonly` 平台无关字段）、触及 `unsafe` 边界与 MASM/ELF64 后端发射契约、L2 同步支持。不改 `01-charter.md` I-01～I-12 不变量本身（ADR-0047 已 Accepted 授权）。

## 用户已拍板决策与提交授权（2026-12-25）

1. S1（C11 最小闭环）与 S4（L2 自举前端对齐）合并到同一张卡 **TC-0162** 一次双前端落地（I-05）。
2. 用户明确授权本卡**两次 `git commit`（不 push）**：
   - 第 1 次：任务卡 + FR-35/契约文档「实施中」状态与冲突诊断文案冻结批（受控文档各升一轮 `+0.1`）。
   - 第 2 次：C11 + L2 实现 + 测试 + 文档收口批（受控文档再升一轮 `+0.1`）。
3. 冲突诊断文案在批次 1 的 `06-low-level-design.md` §6 冻结并在测试断言逐字锁定：
   - 同名不同类型（或数组长度/元素类型不一致）：`conflicting types for extern variable '<name>'`
   - 与定义性 `let` 同名：`duplicate global variable '<name>'`

## 加载的上下文

- [x] AGENTS.md、`docs/03-requirements.md` FR-35、`docs/05-high-level-design.md` §3、`docs/06-low-level-design.md` §2/§4/§6/§12
- [x] ADR-0047（0.2 Accepted）、ADR-0032（`unsafe`）、ADR-0014（8086 门禁）、ADR-0022（x64-freestanding）
- [x] C11：`src/ast.{h,c}`、`src/parser.c`、`src/module.c`、`src/ir/{ir.h,ir.c,irgen.c}`、`src/backend/{x64_ir.c,backend.h,backend_masm.c,backend_gas.c,backend_8086.c}`
- [x] L2：`compiler/src/{ast,parser,codegen_x64,backend_8086}.mtm`

## 实现方案要点（调研结论）

1. **C11 AST / 解析**：`ASTNode` 增 `int is_extern_let`（`ast.c` 拷贝处同步复制）。`extern` 后紧跟 `let` 走 `parse_extern_let`；`parse_statement` 中遇 `extern let` 报 `extern let is only allowed at top level`；带 `= expr` 报 `extern let cannot have an initializer`；必须 `: type`，数组支持 `type[N]`；标量/聚合产出 `AST_VAR_DECL`、数组产出 `AST_ARRAY_DECL` 并标 `is_extern_let=1`。支持 `export`/`public` 前缀（沿用可见性字段）。
2. **模块**：`module_collect_symbols` 对 `is_extern_let` 符号置 `symbol->is_external = 1`，使 `canonical` 为原名、不改名、不追加模块前缀；`module.c` 为其他模块合成的跨模块外部全局声明保留 `is_extern_let=1`（含数组），使引用端同样走原名外部引用。
3. **IR 与 irgen**：`IrGlobal` 增 `int is_extern` 与 `int is_readonly`（v1 固定 0）；`extern let` 同时设 `g->is_extern=1; g->is_external=1`（复用既有 `is_external` 的存储豁免分支，不新增第二套 BSS 过滤），并在文档写明二者分工：`is_external` 只管「不分配存储」，`is_extern` 管「原始链接名 + 按需 EXTERN」。`irgen` 只产生普通 `IRV_GLOBAL`（`IR_LOAD`/`IR_STORE`/`IR_LEA`/`IR_LOAD_ARR` 等），常量折叠不假定 0 初值。在 `collect_symbols` 做同名冲突检查（`conflicting types for extern variable` / `duplicate global variable`），用独立 extern 名表 + `cx->unsafe_depth < 1` 在全局读、`!av` 直接写、`address(name)`、聚合/数组基址取址处报 `accessing extern variable '<name>' requires an unsafe block or function`。
4. **后端发射**：`x64_ir.c` 的 `mangle_global_name` 对 `is_extern` 全局跳过 `g_be->mangle_global`（不发 `matum_g_` 前缀）；替换原 `emit_extern_data` 全量循环：对 `is_extern` 全局扫描全部函数 IR 指令操作数（含 call args），仅当名字实际出现在 `IRV_GLOBAL` 操作数中才发射声明并去重，且排除出函数 `externs:PROC` 列表；宽度标量 1/2/4/8 传 `1/2/4/8`，聚合/数组传 `1`（`masm_extern_data` 对 1/2/4/8 映射 BYTE/WORD/DWORD/QWORD，其他映射 BYTE；`gas_extern_data` 输出 `extern <name>`）。跨模块 `is_external`（非 `is_extern`）保留既有行为。
5. **8086-rom**：C11 `target8086_check_ast` 与 L2 `target8086_check_ast`（`backend_8086.mtm`）在顶层/语句门禁中对 `extern let` 节点报 `extern let is not supported on the 8086-rom target` 并置失败。
6. **L2 前端**：
   - `ast.mtm` 新增节点 kind 常量 `AST_EXTERN_LET_DECL() = 45`（不占用 `sym_kind`，不动 `sr.sym_kind` 共享枚举，满足 §12 护栏；纯新增 `kind` 分支在既有 `if/elseif` 中默认不落入 `AST_VAR_DECL`/`AST_EXTERN_DECL`）。
   - `parser.mtm`：顶层 `extern` 分支看 `p.pos + 1` token 是否 `let`，是则走 `parse_extern_let_decl`（构造 kind 45，`tok_idx`=名字，`parse_type_into`，`arr_len` 支持，禁止 `=`、必须 `:`），设 `flags` 可见性位；`parse_stmt` 中 `extern` + `let` 报 `extern let is only allowed at top level`。
   - `codegen_x64.mtm`：`CodegenCtx` 增 `glob_is_extern`（与 `glob_offs` 同 malloc/free 生命周期，按下标与 `glob_*` 平行）及按需外部变量引用表（`el_ext_offs/el_ext_lens/el_ext_sizes` 或固定数组字段 + count，在 codegen 入口分配并在 defer 释放）。在 `prog` 顶层遍历处把 kind 45 注册进 `cg.glob_*`（复用 `node_type_size`/`glob_sizes`/`glob_is_arr`/`glob_elem_sizes` 等类型信息，`glob_is_extern[gi]=1`，`glob_inits=0`），不注册进 `sr.sym_*`、不进 `pub_glob`；`emit_data_section` 跳过 `glob_is_extern[g] != 0` 的项（不分配存储）。同名同类型去重、类型冲突与定义性 `let` 冲突在注册时经 `diag::diag_error` 报出（与 C11 同文案）。`find_global_idx` 命中且 `glob_is_extern` 的分支：`emit_lvalue_addr`、`emit_expr` 全局读、全局标量写（`AST_ASSIGN` 中 `gi >= 0` 分支）检查 `cg.unsafe_depth < 1` 报同一 `unsafe` 文案、记录按需外部符号宽度、发射原始名字（不调 `ab_mod_prefix`），数组元素经 `emit_lvalue_addr` 的 `AST_INDEX` 分支走 `emit_expr(cg, np.a)` 从而命中 `emit_expr` 的 extern 数组分支。在 MASM 头 `ext_data` 输出段之后输出按需 `EXTERN <原名>:BYTE/WORD/DWORD/QWORD`（`g_linux_x64` 时既有 `convert_masm_to_linux` 自动转成 `extern <name>`，宽度后缀被剥离，满足 ADR D6）。L2 `-S` MASM 亦直接输出该 `EXTERN` 行，供测试断言。
   - 全局状态切片护栏：不保存指向临时缓冲的切片；`diag` 字符串均用字面量或值拷贝。

## 允许改动的文件（白名单）

### 第 1 批（契约状态批提交）
- `.ai/task-cards/TC-0162-extern-let-dual-frontend.md`（新建）
- `.ai/task-cards/README.md`
- `docs/03-requirements.md`（FR-35 状态改实施中 + 冲突诊断文案，升一轮）
- `docs/05-high-level-design.md`（`extern let` 行状态改实施中，升一轮）
- `docs/06-low-level-design.md`（§2 `is_extern`/`is_external` 分工说明、§6 冲突文案具体化、目标态注「TC-0162 实施中」，升一轮）
- `docs/07-traceability.md`（FR-35 行状态与规划模块/用例同步，升一轮）

### 第 2 批（实现与收口提交）
- C11：`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/ir/ir.h`、`src/ir/ir.c`（如需）、`src/ir/irgen.c`、`src/backend/x64_ir.c`、`src/backend/backend_masm.c`、`src/backend/backend_gas.c`、`src/backend/backend_8086.c`
- L2：`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/backend_8086.mtm`
- 测试：新建 `tests/extern_let/`（`meta.json`、`test.ps1`、`test.py`、正/边界/负例 `.mtm` 用例文件；套件自动经 `tests/*/test.ps1` 发现）；`docs/06-low-level-design.md` §9 若列有套件清单需同步（升版与第 2 轮合并计算）
- 收口文档（第 2 轮升 `+0.1`）：`docs/03-requirements.md`、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/00-index.md`（若 `extern let` 描述行需去「待 TC-0162」）、`docs/plan/status.md`、`docs/plan/type-system-and-utf8-plan.md`、`docs/design/keywords.md`（若改 `extern` 行状态）、`docs/adr/README.md`、`docs/adr/0047-extern-data-and-linker-symbols.md`（同步去掉「代码未实现」过时表述以符合 I-07）——只改实际涉及的正文文档并各升一轮
- 非受控：`.ai/task-cards/TC-0162-extern-let-dual-frontend.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`（如发现不一致记账）、`.ai/sessions/SESSION-20261225-28.md`

明确禁止：`src/ir/` 出现寄存器/助记符/`EXTERN` 汇编字符串、`01-charter.md`、其他仓库文件、本白名单外的源码文件（除非先向用户申请扩白名单）。

## 测试计划（先于实现填写）

新建套件 `tests/extern_let/`（Python harness 输出 `MATUM_TEST_JSON`，C11 与 L2 双前端同跑，模式参照 `tests/unsafe/test.py`；`run` 正例采用 `--target=x64-freestanding` 产出 `.obj` 或 `-S` 汇编后用 `ml64`/`link` 与外部汇编定义 `.asm` 编译出的 `.obj` 真实链接成最小 PE，入口 `kernel_main` 返回 0 表示全部断言通过、非 0 为失败编号；同时断言生成汇编中的 `EXTERN` 宽度与按需发射）：

- 正例（`run`，同时跑 C11 与 L2）：
  1. `extern_let/scalar_rw_widths`：`extern let` 声明 `u8`/`u16`/`u32`/`u64`/`i32` 外部变量（外部汇编 `.data` 定义初值非 0，验证初值不被假定 0），在 `unsafe` 中读写，按宽度精确读回并写回新值。
  2. `extern_let/address_and_linker_sym`：`extern let __bss_like_start: byte;` 链接脚本式符号仅用 `address()` 取址，`pointer(byte)` 指针算术访问相邻字节，验证取址不改名与 `address()` 正确性。
  3. `extern_let/array_and_struct_ref`：外部数组/聚合声明取址或元素读写（宽度声明对聚合用 `BYTE`），同类型重复 `extern let` 声明幂等不重复报错、不重复发射 `EXTERN`。
  4. `extern_let/unreferenced_no_extern`：声明多个从未读写的 `extern let`（外部根本不定义对应链接符号），仅声明不引用时编译链接成功且 `.asm` 中无对应 `EXTERN`/`extern` 行（验证按需发射、不污染链接器）。
  5. `extern_let/export_public_prefix`：`export extern let` / `public extern let` 合法解析且保留原始链接名。
- 边界：同类型重复声明合并为一条 `EXTERN`；局部同名变量遮蔽 `extern let` 时不把局部访问误判为外部访问；非 1/2/4/8 大小聚合体按 `BYTE` 发射 `EXTERN`。
- 负例（`compile_error`，断言非零退出码 + 精确文案片段）：
  1. `err_extern_let_local`（函数内 `extern let`）→ `extern let is only allowed at top level`
  2. `err_extern_let_init`（`extern let x: u64 = 1;`）→ `extern let cannot have an initializer`
  3. `err_extern_let_no_type`（缺 `: type`）→ 非零退出码（`expected :` 诊断）
  4. `err_extern_let_read_not_unsafe`（安全函数内读）→ `accessing extern variable 'g_x' requires an unsafe block or function`
  5. `err_extern_let_write_not_unsafe`（安全函数内写）→ 同上文案
  6. `err_extern_let_addr_not_unsafe`（安全函数内 `address(g_x)`）→ 同上文案
  7. `err_extern_let_type_conflict`（同名 `extern let` 不同 `: type`）→ `conflicting types for extern variable 'g_x'`
  8. `err_extern_let_vs_let`（同模块 `let g_x` 与 `extern let g_x`）→ `duplicate global variable 'g_x'`
  9. `err_extern_let_8086`（`--target=8086-rom` 合法顶层 `extern let` 声明）→ `extern let is not supported on the 8086-rom target`

TDD 顺序：先建测试目录并在实现前跑 C11（`build\matumc.exe`）与 L2（`bootstrap\l2_stage3.exe`）记录红阶段数字，再实现转绿。

## 门禁与验收命令

1. `.\build.ps1 -SkipTest` 编译 C11 通过。
2. `.\test.ps1 -Category extern_let -NoReport`（C11）与 `.\test.ps1 -Category extern_let -Compiler bootstrap\l2_stage3.exe -NoReport`（L2）全绿，用例三路径覆盖。
3. `.\bootstrap.ps1 -NoClean -Mode l2` 12 模块固定点 OK（记录实际输出）。
4. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 全量：提取失败用例集合与基线 `.build_tmp/l2_baseline42_clean.txt`（42 个既有失败）比对，新增失败 = 0（失败数不得高于基线，若减少如实记录）。跑全量期间不并行改 `compiler/src/*.mtm` 或跑 `build.ps1`。
5. `python tools/gen_docs_site.py` 后 `.\verify.ps1` 四项全绿（C11 全量通过，退出码 0，交付说明贴实际输出数字）。
6. 两次 `git commit` 均精确 `git add` 白名单路径，绝不 `git push`。

## 偏离说明

- 任务卡模板建议一张卡一轮受控文档升版；本卡按用户显式授权「两次提交、不 push」拆分为契约状态批与实现收口批两轮，每轮每个受控文档仅 `+0.1`，与 `doc_version.py` 版本锁规则一致。
- ADR-0047 契约决策未改动；仅在实现批将其 4 处「TC-0162 待实现/代码尚未实现」状态表述同步为已落地（`0.2` → `0.3`，符合 I-07）。`is_external` 与 `is_extern` 并存关系在 `06-low-level-design.md` §2 写清，保证代码与受控文档一致。

## 实际完成记录（2026-12-25）

- C11：全部按白名单落地（`backend_gas.c` 无需改动——既有 `gas_extern_data` 已输出 `extern <name>`；`src/ir/ir.c` 无需改动——`ir_add_global` 既有 `memset` 初始化新字段为 0）。
- L2：`extern let` 使用新增 AST kind `AST_EXTERN_LET_DECL()`（45），类型解析复用 `parse_type_into`，全局槽位复用 `cg.glob_*` 并配**模块级**并行状态 `el_glob_is_extern` / `el_ext_*`（不占用 `CodegenCtx` 字段，避开 `BUG-065` 的 `nfields < 128` 静默截断缺陷，不新增 `sr.sym_kind` 值，不进 `pub_glob`）。
- 测试：TDD 红阶段实现前 C11 与 L2 `extern_let` 均 **1/14**（13 红）。实现后 C11 与 L2 `extern_let` 均 **14/14**（正例经 `ml64` 汇编 `-S` 产物并与外部数据 `.obj` 用 MSVC `link` 真实链接运行验证）。
- 验证：
  - C11 `.\verify.ps1` 实测 **691/691**，0 失败，`VERIFY OK`，退出码 0。
  - `.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0，12 模块固定点一致。
  - L2 全量实测 **510/552**（Failed 42），失败名集合与基线 `.build_tmp/l2_baseline42_clean.txt` 比对**新增 0、消失 0**。
- 顺手发现未修（已记账，未扩大范围）：`BUG-064`（外部 `tatum` COFF64 长符号名编码缺陷，已发 `../tatum/.ai/inbox/` 交接单）、`BUG-065`（L2 `register_struct` 128 字段上限静默截断，已在 `06` §12 增列护栏）。
