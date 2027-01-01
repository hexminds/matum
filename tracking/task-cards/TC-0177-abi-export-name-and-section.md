---
card_id: TC-0177
title: ABI 边界与节区控制 S1：#[export_name] 与 #[section]（双前端）
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-13, FR-20, FR-26, FR-30]
related_adr: [ADR-0053]
related_task: [T-22]
---

# TC-0177 ABI 边界与节区控制 S1：`#[export_name]` 与 `#[section]`（双前端）

> **授权记录**：2026-12-27 用户问答「批准 ADR 并按 S1 开工」——批准 ADR-0053（`Accepted`）并确认本卡
> （`Confirmed`）；用户补充质询 I-02 口径后明确「认可，按 ADR-0053 开工 TC-0177」。本卡只做 NP-06 的
> S1 切片（符号导出名与自定义节区）；`extern "<abi>"` 显式调用约定属于 S2/S3，另卡。

## 目标

让顶层函数定义与顶层 `let` 全局定义可以用属性 `#[export_name("sym")]` 指定对外导出符号名
（绕过模块前缀与方言 mangle，始终公开导出），用 `#[section("name")]` 把该函数或全局放进指定的
自定义节；C11 与 L2 自举前端同步实现，非法名称/目标/用法在语义阶段报可断言诊断。
`extern "<abi>"` 的语法、ABI 标签与跨调用约定能力不在本卡（ADR-0053 决策 10 的 S2/S3）。

## 依据（原文引用）

- ADR-0053 决策 2：「`#[section]` 节名 `^\.?[A-Za-z_][A-Za-z0-9_]*$`，1–127 字节；不得为默认节名
  `.text`/`.data`/`.bss`/`.rodata`/`.rdata`/`.const`；不得含内部点号」；导出符号
  「`^[A-Za-z_][A-Za-z0-9_]*$`，1–127 字节；同一翻译单元内唯一」。
- ADR-0053 决策 3：「有 `#[export_name(S)]` → 链接名 = `S`；跳过模块前缀改写并总是公开导出」。
- ADR-0053 决策 4：自定义节的发射形态（代码 `section S(exec, alloc, align=16)`、已初始化数据
  `section S(write, alloc)`、未初始化数据 `section S(nobits, write, alloc)`），同一单元内同一节名
  不得混用代码/数据或已初始化/未初始化数据。
- ADR-0053 决策 1.4：`--target=8086-rom` 对 `#[section]`/`#[export_name]` 编译期拒绝。
- FR-13：「函数：定义、调用、重载解析与歧义诊断；调用约定按目标平台区分」（本卡不改调用约定）。
- FR-20 / FR-30：Windows COFF64 与 Linux ELF64 产物；freestanding 目标。
- FR-26：CLI `-S`/`-o` 产物契约（本卡复用 `-S` 产物校验 `.asm` 节指令）。

## 变更级别与理由

**L2**：新增语言层属性与公开符号/节区发射契约，改 AST/IR 字段与 `Backend` 接口（新增按名发射节的
钩子），跨 `src/` 与 `compiler/src/` 双前端；须有 `Accepted` ADR（ADR-0053）。

## 加载的上下文

- [ ] `AGENTS.md`、`docs/01-charter.md`（I-02/I-05/I-06）、`docs/06-low-level-design.md` §3/§6/§7/§12
- [ ] `docs/adr/0053-abi-boundary-and-section-control.md`
- [ ] `src/ast.h`、`src/parser.c`（属性前缀机制与顶层声明分派）、`src/module.c`（`rename_top_level_declarations`
      与别名表）、`src/ir/{ir.h,irgen.c,ir.c}`
- [ ] `src/backend/{backend.h,backend_masm.c,backend_gas.c,backend.c,x64_ir.c}`
- [ ] `compiler/src/{parser.mtm,ast.mtm,codegen_x64.mtm}`（L2 属性、AST 标志/字符串表、节与符号发射）
- [ ] `tests/l2_tmp_isolation/test.py`（Python 套件结构参照）、`tools/test.py` 套件发现规则

## 允许改动的文件（白名单）

- `src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`
- `src/ir/ir.h`、`src/ir/irgen.c`、`src/ir/ir.c`
- `src/backend/backend.h`、`src/backend/backend_masm.c`、`src/backend/backend_gas.c`、`src/backend/backend.c`、`src/backend/x64_ir.c`
- `compiler/src/parser.mtm`、`compiler/src/ast.mtm`、`compiler/src/codegen_x64.mtm`（按需含同目录被其调用的模块）
- `tests/abi/**`（新增套件：`test.py`、`meta.json`、`test.ps1`、样例 `.mtm`）
- `docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/plan/status.md`、`docs/plan/next-phase-plan.md`、`docs/adr/0053-abi-boundary-and-section-control.md`（各 +0.1）
- `.ai/task-cards/TC-0177-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 不改 `extern "<abi>"` 语法、ABI 标签枚举、`IrFunc/IrInstr` 的 `call_abi`（S2/S3）。
- 不改 `Backend` 的调用约定字段与两族 ABI 发射（S2）。
- 不实现多点节名（`.text.boot`）、不修改 Tatum 仓库（另发 `.ai/inbox/` 交接单）。
- 不改 `-S`/`-o` 的产物路径契约、不改中间汇编清理（ADR-0052）。
- 不弱化既有测试断言；不使用新特性的既有程序 `.asm` 输出须逐字节不变。
- 不执行 `git add/commit/push`（未获授权）。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**
   - `src/ast.h` / `src/ast.c`：`ASTNode` 增 `char *section_name`、`char *export_name`（深拷贝、释放、
     clone/复制路径同步）；属性挂在 `AST_FUNC_DEF`、顶层 `AST_VAR_DECL`/`AST_ARRAY_DECL`。
   - `src/parser.c`：属性块识别 `section("...")`、`export_name("...")`：参数必须是单个字符串字面量，
     做名称形状/长度/保留默认节名校验，重复属性报 `duplicate section attribute`/`duplicate export_name
     attribute`；作为 pending 属性应用到下一顶层函数定义或顶层 `let`，其它目标报
     `section attribute must precede a function definition or a global variable definition` /
     `export_name attribute must precede a function definition or a global variable definition`
     （`extern function` 声明与 `extern let` 同样报此错）；`private`/`package` 显式可见性与二者组合报
     `export_name cannot be private`（文案由实现与 LLD 锁定，测试逐字断言）。
   - `src/module.c`：合并改名遍历对带 `export_name` 的函数/全局跳过模块前缀，但别名/跨模块引用解析
     仍以逻辑名解析并按链接名绑定；在全部模块合并后检查显式导出符号唯一性，冲突报
     `duplicate exported symbol '<sym>'`。
   - `src/ir/ir.h` / `src/ir/irgen.c` / `src/ir/ir.c`：`IrFunc`/`IrGlobal` 增 `const char *export_name`、
     `const char *section`（`NULL` 表示默认），从 AST 填充并在释放路径释放；不增 ABI 字段。
   - `src/backend/backend.h` / `backend.c` / `backend_masm.c` / `backend_gas.c`：`Backend` 增
     `void (*emit_named_section)(CodeBuf *cb, const char *name, int kind)`（`kind`：代码/只读常量/
     已初始化数据/未初始化数据，平台无关常量）；MASM 与 GAS/Tatum 方言按 ADR-0053 决策 4 发射
     `section NAME(...)`；`backend_select_win64_tatum` 复用 GAS 钩子。
   - `src/backend/x64_ir.c`：新增集中链接名解析（`fn_export_name ? 导出名 : mangle_func(...)`、
     `global_export_name ? 导出名 : mangle_global(...)`），覆盖函数标签、调用目标、函数取址、
     全局标签与引用、`PUBLIC`/`global` 导出、外部声明收集；节区状态机在函数与全局发射前按
     `section` 切节（首次自定义节按类别声明属性，回默认节按方言既有指令），无 `#[section]` 的程序
     发射文本与现状逐字节一致。
   - `compiler/src/parser.mtm` / `ast.mtm` / `codegen_x64.mtm`：L2 同构实现属性解析（字符串跨 token
     拼接/值拷贝进既有字符串池，遵守 LLD §12「写入全局状态的字节切片必须值拷贝」）、AST 属性存储、
     符号表与导出名、节状态机发射；`convert_masm_to_linux` 对 `section NAME(...)` 行原样透传并只做
     既定 `.code`/`PUBLIC` 转换。
   - `tests/abi/**`：新增套件（`test.py` + `meta.json` + `test.ps1`），双前端运行。
   - 受控文档：LLD §3/§7 补契约与诊断清单；追踪矩阵 FR-13/FR-20/FR-26/FR-30 行补证据；
     `status.md` 实测与未验证面；`next-phase-plan.md` NP-06 状态；ADR-0053 实施记录。
2. **技术取向**：链接名解析集中在 `x64_ir.c` 的单点 helper（不散落到各后端）；节区发射用 `Backend`
   新钩子 + `x64_ir` 内的当前节状态（自定义节属性各声明一次）；L2 在 `codegen_x64.mtm` 用并行
   字符串池/标志数组承载属性，避免指针悬挂到临时源缓冲。
3. **兼容性与影响面**：不使用新属性的程序 AST/IR/发射路径保持不变（新增字段为 NULL 时走原分支）；
   模块前缀改名/重载/堆钩子/`extern let`/`--entry`/`--user-program`/KEX/8086 路径不改变语义
   （8086 仅新增拒绝诊断）；`-S` 产物路径不变，只新增行形态。
4. **被否决方案与理由**：见 ADR-0053「备选方案」D/E/G；卡内具体否决：「把导出名只写在 backend 的
   `mangle_func` 里按函数名表查」——会要求后端依赖 AST/模块表，破坏管线单向（I-01）；改为 IR 字段
   集中解析。
5. **验证方式与期望值来源**：红阶段先在 `tests/abi/` 写用例并用旧前端运行确认失败（未知属性
   / 源目录/产物断言失败）；绿阶段双前端通过、`verify.py --bootstrap` 全绿；期望值来自 ADR-0053
   决策 2/3/4/1.4 与 LLD §3 契约。

## 测试计划（先于实现填写）

| 用例（名待实现定稿） | 前端 | 类型 | 断言 |
| --- | --- | --- | --- |
| `export_name/function` | C11+L2 | run | `#[export_name("my_entry")] public function f(): i32 { return 7; }` 经 `-S` 断言标签 `my_entry PROC`/`my_entry:` 与 `PUBLIC my_entry`/`global my_entry`，且无 `matum_fn_` 前缀；编译运行正常 |
| `export_name/global` | C11+L2 | run | `#[export_name("g_export")] let g: i64 = 5;` 断言导出符号名与数据段标签 |
| `section/function` | C11+L2 | run | `#[section(".boot_text")]` 函数经 `-S` 断言 `section .boot_text(exec, alloc, align=16)` 与函数落在节内，前后默认节切换正确；Windows 执行运行用例 |
| `section/data_init` | C11+L2 | run | `#[section(".boot_data")] let x: i64 = 9;` 断言 `section .boot_data(write, alloc)` 与标签在其后 |
| `section/bss` | C11+L2 | run | `#[section(".boot_bss")] let z: i64;` 断言 `section .boot_bss(nobits, write, alloc)` |
| `export_name/module_prefix_bypass` | C11+L2 | run | 非根模块（`module m;`）函数带 `#[export_name]` 后导出名为指定名，不带属性仍 `<m>__` 前缀；跨模块调用仍解析成功 |
| `err/bad_section_name`、`err/section_default`、`err/section_dotted`、`err/bad_export_name` | C11+L2 | compile_error | 分别断言名称/默认节/内部点号/符号名校验诊断片段 |
| `err/section_mixed_code_data`、`err/section_mixed_init_bss` | C11+L2 | compile_error | 同一节名混用用途的诊断 |
| `err/duplicate_export_name`、`err/export_private`、`err/section_wrong_target`、`err/export_wrong_target`、`err/duplicate_attr` | C11+L2 | compile_error | 重复导出符号（同模块与跨模块各一）、`private` 冲突、挂错目标（`extern function`/`extern let`/类型）、重复属性 |
| `err/8086_reject_section`、`err/8086_reject_export` | C11+L2 | compile_error | `--target=8086-rom` 拒绝诊断 |

- 红阶段命令：`python tools/test.py` 套件内单跑 + `tools/verify.py --bootstrap`（记录失败数与失败断言）。
- 期望值来源：ADR-0053 决策 1/2/3/4/10；`-S` 文本以 Tatum 实测语法为据；运行断言用进程退出码与 stdout。

## 验收

- [x] 红阶段：先写用例并看到失败（`python tools/test.py -c abi` C11 0/24；L2 0/24）
- [x] 绿阶段：`python tools/test.py -c abi` 双前端全绿（C11 24/24 PASS、L2 24/24 PASS），相关回归（`freestanding` 28/28、`l2_tmp_isolation` 11/11 / L2 8/8、`extern_let` 23/23）零退化
- [x] 不使用新属性的既有样例 `.asm` 产物与改动前逐字节一致（`tests/basics/HelloWorld.mtm` SHA-256：C11 `F7EB4BF22A93622F9A64B03504360C773B03FE816DC8CCBB3E865C2DE400B116`、L2 `2AB339DAD1C2B410967059D6053F37FDAB4A584E455898CE267E27FEC2A0555A`，改动前后完全一致）
- [x] `python tools/verify.py --bootstrap` 通过（C11 778/778 PASS，L2 固定点 12 模块一致 SHA-256 `07FFE74BD23A74E16FF080850612671763B1DA975869475788F5294FF6FBCB67`，L2 全量 586/586 PASS）
- [ ] 向 `tatum/.ai/inbox/` 发多点节名交接单（待用户确认是否本轮投递）
- [x] `python tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `--bump` 且本卡每份只升一轮
- [x] 提示音：done / attention

## 需要同步的文档

- [x] `docs/06-low-level-design.md`：§6/§11 补 `#[export_name]`/`#[section]` 契约、节发射形态、诊断清单、`--entry` 与导出名关系及 8086-rom 拒绝
- [x] `docs/07-traceability.md`：FR-13 / FR-20 / FR-26 / FR-30 行补 `tests/abi/` 证据
- [x] `docs/plan/status.md`：实测与未验证面（`MATUM_TOOLCHAIN=msvc`、内部点号节名待 Tatum）
- [x] `docs/plan/next-phase-plan.md`：NP-06 行标记 S1 进展与 ADR-0053 状态
- [x] `docs/adr/0053-abi-boundary-and-section-control.md`：实施记录（新文档保持 `0.1`）

## 实际改动 / 偏离项（完成后填写）

- **C11 前端**：`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/ir/ir.h`、`src/ir/ir.c`、`src/ir/irgen.c`、`src/backend/backend.h`、`src/backend/backend_masm.c`、`src/backend/backend_gas.c`、`src/backend/backend_8086.c`、`src/backend/x64_ir.c`。
- **L2 自举前端**：`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/main.mtm`。
- **测试套件**：新增 `tests/abi/{meta.json,test.ps1,test.py}`（24 条双前端用例）。
- **白名单补充说明**：原白名单遗漏 `src/backend/backend_8086.c`（C11 8086-rom 目标门禁唯一落点，对应测试计划 `err/8086_reject_section` / `err/8086_reject_export`）与 `compiler/src/main.mtm`（`collect_structs_from_file_mod` 补 `diag_error_count() > 0` 打印，使跨模块重复导出符号诊断正常输出）；均属本卡测试计划必需改动。
- **跨仓交接单**：向 `tatum/.ai/inbox/` 投递内部点号节名（如 `.text.boot`）交接单标为待办，待用户确认后投递。
