---
card_id: TC-0178
title: ABI 边界与节区控制 S2：extern "<abi>" 显式调用约定（C11 前端与后端方言/ABI 拆分）
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-13, FR-20, FR-24, FR-26, FR-30]
related_adr: [ADR-0053]
related_task: [T-22]
---

# TC-0178 ABI 边界与节区控制 S2：`extern "<abi>"`（C11）

> **授权记录**：2026-12-27 用户批准 `ADR-0053` 并要求「按 ADR-0053 开工 / 继续」。本卡按 ADR-0053
> 决策 10 落地 **S2** 切片：C11 前端与 x64 后端的显式调用约定 `extern "C"|"win64"|"sysv64"|"efiapi"`
> 及方言/ABI 两维拆分；L2 自举前端同步属 **S3**（另卡），本卡新增用例在 L2 下显式跳过并登记为
> 未验证面，不宣称双前端已支持。

## 目标

让顶层函数声明/定义可在 `extern` 后带调用约定标签 `"C"` / `"win64"` / `"sysv64"` / `"efiapi"`：
- 带标签的 `extern` 函数既可只声明（`;`），也可带函数体（本单元定义）；带标签的**定义**以源函数名
  作为对外链接名（跳过模块前缀与方言 mangle）并总是公开导出（`PUBLIC`/`global`），再写 `public`/`export`
  合法且冗余，写 `private`/`package` 报错；无标签的裸 `extern` 维持「只能声明」现状。
- 每个函数（声明或定义）与每个直接调用点携带标签；编译按「本函数/被调函数的有效 ABI」发射序言、
  参数读取、实参落位、影子空间、栈参数区与返回序列，C11 后端把汇编方言与调用约定拆成两维。
- 跨 ABI 直接调用：Win64 调用方调用 SysV 被调方时在调用点保存/恢复 Win64 非易失而 SysV 易失的
  `RDI`/`RSI`/`XMM6`–`XMM15`；SysV 调用方调用 Win64 被调方时预留 32 字节影子空间。间接调用
  （函数指针）按目标默认 ABI 发射。
- 非默认 ABI 函数不得取址/当函数指针值（`address(f)`、`cast(function(...), f)`）；同一函数声明冲突 ABI 报错；
  `--target=8086-rom` 编译期拒绝带标签的 `extern`。

## 依据（原文引用）

- ADR-0053 决策 1.2：「`extern` 后允许一个字符串字面量标签，合法值仅 `"C"`、`"win64"`、`"sysv64"`、
  `"efiapi"`（大小写敏感）；其他值报 `unknown ABI '<值>'`。带标签的 `extern` 函数既可只写 `;`（外部声明），
  也可带函数体（本单元定义）；裸 `extern`（无标签）维持现状，只能声明。可见性修饰位于 `extern` 之前」。
- 决策 1.3：「带 `#[export_name]` 或 `extern "<abi>"` 的定义默认以源函数名/指定名作为对外符号并总是公开
  导出；再写 `public`/`export` 合法且冗余，写 `private` 或 `package` 报错」。
- 决策 1.4 / 决策 5：四标签的语义表；`--target=8086-rom` 对 `#[section]`、`#[export_name]` 与带标签的
  `extern "<abi>"` 均编译期拒绝。
- 决策 3：链接名优先级 `#[export_name]` → 带标签定义的源名 → 现状 mangle；跨模块调用按同一链接名发射。
- 决策 5/6：「每个函数（声明或定义）与每个直接调用点携带一个标签；标签决定被调侧参数读取/返回发射与
  调用侧实参落位/栈恢复」；「调用方按其自身 ABI 拥有『被调方必须保留』的寄存器集合」（Win64 调用方调用
  SysV 被调方时的 `RDI`/`RSI` 与 `XMM6`–`XMM15`）；「经函数指针的调用一律按目标默认 ABI 发射」；
  「非默认 ABI 取址禁止」。
- 决策 8：`IrFunc` 增 `call_abi`、`IrInstr(IR_CALL)` 增 `call_abi`；标签枚举
  `DEFAULT`/`C`/`WIN64`/`SYSV64`/`EFIAPI`；`Backend` 的方言部分与调用约定部分分离成两维，`x64_ir.c`
  按函数/调用点的 `call_abi` 选择 ABI 描述，再与方言组合发射；C11 两族 ABI 发射代码合并到同一入口。
- 决策 10 S2 验收：「本机 Windows：Win64 默认函数直接调用 `extern "sysv64"` 定义函数（含多参数/返回值/
  `i128`/聚合/`sret` 至少各一类）实跑结果；`-S` 断言寄存器与影子空间；`address()`、未知 ABI、8086 拒绝、
  ABI 冲突声明等负例；`extern "C"` 定义导出的符号名与 `PUBLIC`；Linux 与 GCC 互操作用例写入但按未验证面
  登记；既有套件零回归」。
- FR-13 / FR-20 / FR-24 / FR-26 / FR-30。

## 变更级别与理由

**L2**：新增语言语法/语义（`extern "<abi>"`）与 IR 字段（`IrFunc.call_abi`、`IrInstr.call_abi`），重构
`Backend` 的 ABI 维度并改变跨调用约定的发射序列；须有 `Accepted` ADR（ADR-0053）。

## 加载的上下文

- [x] `AGENTS.md`、`docs/01-charter.md`（I-02/I-05/I-06/I-12）、`docs/06-low-level-design.md` §2/§3/§4/§5/§6/§11
- [x] `docs/adr/0053-abi-boundary-and-section-control.md`
- [x] `src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/codegen.c`
- [x] `src/ir/ir.h`、`src/ir/ir.c`、`src/ir/irgen.c`
- [x] `src/backend/{backend.h,backend.c,backend_masm.c,backend_gas.c,backend_8086.c,x64_ir.c}`
- [x] `tests/abi/{meta.json,test.ps1,test.py}`

## 允许改动的文件（白名单）

- `src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/codegen.c`
- `src/ir/ir.h`、`src/ir/irgen.c`、`src/ir/irgen.h`、`src/ir/ir.c`
- `src/backend/backend.h`、`src/backend/backend.c`、`src/backend/backend_masm.c`、`src/backend/backend_gas.c`、`src/backend/backend_8086.c`、`src/backend/x64_ir.c`
- `tests/abi/**`
- `docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/plan/status.md`、`docs/plan/next-phase-plan.md`、`docs/adr/0053-abi-boundary-and-section-control.md`（各 +0.1）
- `.ai/task-cards/TC-0178-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 不改 `compiler/src/**`（L2 同步属 S3 另卡）。
- 不改 `#[export_name]` / `#[section]` 的既有语义与诊断（S1 已收口）。
- 不改函数指针类型表示、不放开 ABI 标注的函数指针类型、不改类型布局/聚合能力边界、不引入 varargs。
- 不改 `Backend` 的方言钩子、节区钩子与 `mangle_*` 契约；不改变既有（无标签）程序的 `.asm` 逐字节输出。
- 不改 `--target=8086-rom` 的既有能力面（只新增带标签 `extern` 的拒绝诊断）。
- 不弱化既有测试断言；不执行 `git add/commit/push`。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**
   - `src/ast.h`：新增语言层调用约定标签枚举 `CallAbi`（`CALL_ABI_DEFAULT/C/WIN64/SYSV64/EFIAPI`，
     与 ADR-0053 决策 8 顺序一致），`ASTNode` 增 `int call_abi`（默认 0）；`src/ast.c` 的 `ast_clone_subst`
     同步拷贝。
   - `src/parser.c`：`parse_func_def` 在 `extern` 后识别单个字符串字面量标签并校验（未知报
     `unknown ABI '<值>'`）；带标签时允许 `;`（`AST_EXTERN_DECL`）或函数体（`AST_FUNC_DEF`），无标签裸
     `extern` 保持只能声明；可见性分支允许 `[vis] extern ["<abi>"]`；带标签的**定义**校验
     `private`/`package` 冲突（`extern ABI function cannot be private or package`），成功则置公开导出并
     在未显式给 `#[export_name]` 时把源函数名写入 `export_name`（复用 S1 的链接名/`PUBLIC`/重复导出检查
     路径）；属性目标校验把 `extern "<abi>"` 定义纳入 `#[section]`/`#[export_name]`/`#[naked]` 等可挂目标
     （声明仍由后续 `AST_FUNC_DEF` 检查拒绝）。
   - `src/module.c`：`clone_extern_from_func` 拷贝 `call_abi`；带标签声明的 `is_extern_decl` 外部符号解析
     维持原名（已有 `is_external` 路径）。
   - `src/ir/ir.h` / `ir.c` / `irgen.c` / `irgen.h`：
     - `IrFunc.call_abi`、`IrInstr.call_abi`（仅 `IR_CALL`，直接调用；间接调用为 0）；
     - `irgen_set_target_default_abi(is_sysv)`（由 `codegen.c` 依 `CodegenTarget` + `win64_tatum` 设置）与
       有效 ABI 解析 helper（`DEFAULT`/`C` → 目标默认；`WIN64`/`EFIAPI` → Win64；`SYSV64` → SysV）；
     - `add_function_symbol` 同签名合并时比较**有效 ABI**，不同报 `conflicting ABI for function '<name>'`；
     - `call_sym_from_decl` 拷贝 `decl->call_abi`；`lower_function` 拷贝 `fn->call_abi`；
     - `address(fn)` 与 `cast(function(...), fn)` 两处函数取址点在函数有效 ABI 非目标默认时报
       `cannot use function '<name>' with non-default ABI '<label>' as a function pointer`。
   - `src/backend/backend.h` / `backend.c` / `backend_masm.c` / `backend_gas.c`：`Backend` 的调用约定字段
     抽成独立的 `BackendAbi`（`is_sysv`、参数与调用寄存器表、槽数、影子空间、spill 基址、栈参数基址），
     导出 `backend_abi_win64` / `backend_abi_sysv` 两张表；`Backend` 只保留方言/发射钩子 + `default_abi`
     指针（MASM→Win64、GAS→SysV、`backend_select_win64_tatum` 复制 GAS 方言并设 Win64 ABI）。
   - `src/backend/x64_ir.c`：
     - `abi_for_tag(tag)` 依 `g_be->default_abi` 解析有效 ABI；`abi_for_func(fn)` / 调用点解析；
     - 现有 Win64 调动路径参数化为 `win64_emit_call(cx, in, abi)`，SysV `sysv_emit_call` 同样接收 `abi`
       （`sysv_assign_arg` 增 `abi` 形参）；`emit_params` 按被调函数 ABI 分派 Win64/SysV 两套参数读取；
       `emit_sret_return_ptr` / `layout_function` 的 SysV 直接返回判定改按当前函数 ABI；
     - 跨 ABI 调用点：Win64 调用方（`cx->fn` 或 target 默认）调 SysV 被调方时在实参落位前
       `push rdi; push rsi; sub rsp,160; movdqu [rsp+16k], xmm6..xmm15`，调用返回后逆序恢复；SysV 调用方
       调 Win64 被调方时由 Win64 调用路径分配 32 字节影子空间与 spill 区；
     - 目标级宿主/OS 序列（`panic` 默认、`emit_new`/`delete` 调 `malloc/free`、I/O 内建、`emit_trap`）
       仍按目标默认 ABI 发射不变。
   - `src/backend/backend_8086.c`：`target8086_check_ast` 对 `n->call_abi != CALL_ABI_DEFAULT` 报
     `'extern "<abi>"' is not supported on the 8086-rom target`。
   - `tests/abi/test.py`：新增 S2 正/负用例（C11 实跑；L2 显式 `[SKIP]` 不计数），并补 Linux 互操作
     夹具/用例（非 Linux 宿主跳过）。
   - 受控文档：LLD §2/§3/§5/§6/§11；追踪矩阵 FR-13/FR-20/FR-24/FR-26/FR-30；`status.md` 实测+未验证面；
     `next-phase-plan.md` NP-06 行；ADR-0053 实施记录。
2. **技术取向**：ABI 作为独立描述表（`BackendAbi`）与方言（`Backend`）正交；`x64_ir` 单一入口按有效 ABI
   选表发射；调用侧与被调侧共用同一解析与同一张寄存器/栈表；跨 ABI 寄存器保护集中在调用点发射序列；
   带标签定义复用 S1 的 `export_name` 链接名与重复导出检查，不新增平行的符号路径。
3. **兼容性与影响面**：不带标签的既有程序有效 ABI 恒等于目标默认，参数读取/调用路径与改动前逐字节一致
   （Win64 路径参数化仅把 `g_be->` 字段替换为等值 `abi->` 字段；SysV 路径同理）；`Backend` 字段拆分改动
   `backend.c` 的 win64-tatum 选择；`--target=8086-rom` 既有程序不受影响；IR 新增两个 `int` 字段，
   `--ir` 文本格式不变（不打印 ABI 标签，保持既有 dump 稳定）。
4. **被否决方案与理由**：把 `extern "<abi>"` 的链接名做成独立于 `#[export_name]` 的第三套字段/改名通道——
   会与 S1 的重复导出符号检查、模块前缀绕过、`PUBLIC` 发射和 L2 同构各自分叉；改为带标签定义直接复用
   `export_name` 字段（未显式给属性时填源名），单点维护。另一否决：跨 ABI 只保存调用方实际用到的
   `RDI`/`RSI`、不存 `XMM6`–`XMM15`——违反 ADR-0053 决策 6.2「不得依赖被调方恰好没破坏这些寄存器」，
   且未来代码生成使用高编号 XMM 时会静默错编。
5. **验证方式与期望值来源**：先在 `tests/abi/test.py` 增加 S2 用例并用旧编译器确认红（未知 ABI 标签报
   语法错误/标签不被接受等）；实现后 `python tools/test.py -c abi` C11 全绿、L2 原 24 条全绿且 S2 用例
   显式跳过；`python tools/verify.py` C11 全量零回归；期望值来自 ADR-0053 决策 1/3/5/6/8 与 LLD §3 语义表。

## 测试计划（先于实现填写）

| 用例 | 前端 | 类型 | 断言 |
| --- | --- | --- | --- |
| `extern_abi/sysv64_i64_args` | C11（L2 跳过） | run | 6 个 i64 形参的 `extern "sysv64"` 定义由 Win64 默认函数调用，结果 91；`-S` 见 `sysv_sum6 PROC`/`sysv_sum6:`、`PUBLIC sysv_sum6`、`call sysv_sum6`、`rdi`/`r9` |
| `extern_abi/sysv64_stack_args` | 同上 | run | 8 个 i64 形参（第 7/8 个走 SysV 栈参数区），结果 204 |
| `extern_abi/sysv64_floats` | 同上 | run | 6 个 f64 形参（`xmm0..xmm5`，超出 Win64 的 4 个），和等于 21.0 打印 1 |
| `extern_abi/sysv64_i128` | 同上 | run | `extern "sysv64"` 的 `i128` 形参/返回跨 ABI 求值正确 |
| `extern_abi/sysv64_struct_direct` | 同上 | run | 16 字节结构体按值传参与直接返回（SysV 分类到寄存器）结果 42 |
| `extern_abi/sysv64_struct_sret` | 同上 | run | 24 字节结构体隐藏 sret（SysV 隐藏指针在 `rdi`）与栈上按值参数，结果正确 |
| `extern_abi/sysv64_naked` | 同上 | run | `#[naked] extern "sysv64"` 函数按 `rdi/rsi/rdx/rcx/r8/r9` 读取形参，结果 21 |
| `extern_abi/sysv64_win64_preserve` | 同上 | run | Win64 调用方跨 SysV 调用后 `rdi`/`rsi` 仍为调用前值（内联汇编探针写全局）；`-S` 断言含 `movdqu` 保存 `xmm6`/`xmm15` |
| `extern_abi/efiapi_c_win64_defs` | 同上 | run | `extern "C"`/`"efiapi"`/`"win64"` 定义的标签与 `PUBLIC` 用源名、无 `matum_fn_` 前缀；默认调用与 `address(c_add)` 允许；输出 5/20/5/11 |
| `extern_abi/c_export_module` | 同上 | run | 非根模块的 `extern "C"` 定义以源名导出且跨模块调用成功，`-S` 无 `<module>__` 前缀 |
| `extern_abi/decl_only_sysv64` | 同上 | run | 仅声明 `extern "sysv64" function ...;` 的调用按 SysV 约定落位，与 `#[export_name]` 定义链接 |
| `err/unknown_abi` | 同上 | compile_error | `unknown ABI 'bogus'` |
| `err/private_extern_abi` / `err/package_extern_abi` | 同上 | compile_error | `extern ABI function cannot be private or package` |
| `err/address_nondefault_abi` / `err/cast_nondefault_abi` | 同上 | compile_error | `cannot use function 'f' with non-default ABI 'sysv64' as a function pointer` |
| `err/abi_conflict_decls` / `err/abi_conflict_def` | 同上 | compile_error | `conflicting ABI for function 'f'` |
| `err/8086_reject_extern_abi` | 同上 | compile_error | `'extern "<abi>"' is not supported on the 8086-rom target` |
| `extern_abi/linux_interop_fixture` | 仅 Linux 宿主 | run | 夹具 `tests/abi/linux_fixtures/` 写入并在 Linux 宿主条件运行；本机 Windows 跳过并登记未验证面 |

- 红阶段命令：`python tools/test.py -c abi`（C11 新增用例失败；L2 仍 24/24）。
- 期望值来源：ADR-0053 决策 1/3/5/6/8；LLD §3 调用约定表；各用例的算术期望值。

## 验收

- [x] 红阶段：先写用例并看到失败（`python tools/test.py -c abi` → C11 24/43（19 failed）；L2 24/24 且 S2 用例显式跳过）
- [x] 绿阶段：`python tools/test.py -c abi` C11 43/43、L2 24/24 且 S2 用例显式跳过
- [x] `python tools/verify.py` 全绿（C11 全量 797/797 PASS，0 Failed）
- [x] 既有样例 `.asm` 输出与改动前逐字节一致（`tests/basics/HelloWorld.mtm` SHA-256 `F7EB4BF22A93622F9A64B03504360C773B03FE816DC8CCBB3E865C2DE400B116`，新旧编译器对照一致）
- [x] `python tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `--bump` 且本卡每份只升一轮
- [x] 提示音：done / attention

## 需要同步的文档

- [x] `docs/06-low-level-design.md`：§2 IR 字段、§3 显式调用约定语义与跨 ABI 规则、§5 带标签定义链接名、§6 诊断清单、§11 8086 拒绝（0.60 → 0.61）
- [x] `docs/07-traceability.md`：FR-13 / FR-20 / FR-24 / FR-26 / FR-30 行补 `tests/abi/` S2 证据（0.91 → 0.92）
- [x] `docs/plan/status.md`：S2 实测与未验证面（Linux/GCC 互操作、L2 S3 未同步）（0.166 → 0.167）
- [x] `docs/plan/next-phase-plan.md`：NP-06 行标记 S2 进展（0.13 → 0.14）
- [x] `docs/adr/0053-abi-boundary-and-section-control.md`：实施记录（+0.1，0.1 → 0.2）

## 实际改动 / 偏离项（完成后填写）

- **C11 改动文件**：`src/ast.h`（`CallAbi` 枚举、`ASTNode.call_abi`）、`src/ast.c`（克隆拷贝）、`src/parser.c`（标签解析/未知 ABI 诊断、带标签声明/定义、`finalize_extern_abi_func`、属性目标与可见性分支）、`src/module.c`（`clone_extern_from_func` 拷贝 `call_abi`）、`src/codegen.c`（按目标设置 `irgen_set_target_default_abi`）、`src/ir/ir.h`（`IrFunc.call_abi`/`IrInstr.call_abi`）、`src/ir/irgen.h`/`src/ir/irgen.c`（有效 ABI、冲突诊断、取址拒绝、标签传递）、`src/backend/backend.h`/`backend.c`/`backend_masm.c`/`backend_gas.c`（`BackendAbi` 两维拆分与 `backend_abi_win64`/`backend_abi_sysv`）、`src/backend/x64_ir.c`（按函数/调用点标签参数化参数读取与调用路径、Win64→SysV 寄存器保护、SysV 浮点返回写回修正、按链接名判定已定义 extern）、`src/backend/backend_8086.c`（带标签 `extern` 拒绝）。
- **测试改动**：`tests/abi/test.py`（S2 11 正例 + 8 负例、L2 显式跳过、Linux 互操作夹具 runner）、`tests/abi/meta.json`、`tests/abi/linux_fixtures/{interop.mtm,driver.c}`。
- **偏离 1**：`extern_abi/efiapi_c_win64_defs` 用例输入由计划笔误 `e_add(8, 3)`（8+3=11，与任务卡/期望输出 `5` 矛盾）修正为 `e_add(2, 3)`；期望输出 `5/20/5/11` 与全部断言不变，未弱化断言。
- **偏离 2**：`decl_only_sysv64` 用例采用「`extern "sysv64" function declared_add2(...);` 声明 + `#[export_name("declared_add2")] extern "sysv64" function impl_add2(...)` 定义」组合；实现侧同步修正 `build_externs`/`extern_needs_decl_impl` 按解析后的链接名判定已定义，避免同名 `EXTERN` 与 `PUBLIC`/定义冲突（这是任务卡要求的「仅声明调用按 SysV 落位并与 `#[export_name]` 定义链接」的实现必需项）。
- **实现补充**：SysV 调用点浮点返回值写回原按 `in->flags & IRF_FLOAT` 判断而 `IR_CALL` 不设置该标志，改为按 `is_float_type(in->type)` 与 Win64 路径一致（跨 ABI `f64` 返回用例需要）。
- **红阶段记录**：`python tools/test.py -c abi` → `24/43 (19 failed)`（旧编译器对 `extern "<abi>"` 报语法错误/`private must precede...`）；`python tools/test.py --compiler bootstrap/l2_stage3.exe -c abi` → `24/24`（S2 用例显式 `[SKIP]` 不计数）。
- **绿阶段记录**：`python tools/test.py -c abi` → C11 `43/43`（Linux 夹具 `[SKIP]`）；L2 `24/24`；`python tools/verify.py` → C11 全量 `797/797 PASS, 0 Failed`（Wall 83.1s），`VERIFY OK`；HelloWorld SHA-256 改动前后一致 `F7EB4BF22A93622F9A64B03504360C773B03FE816DC8CCBB3E865C2DE400B116`。
- **未验证面**：`tests/abi/linux_fixtures/` 的 Linux/GCC 互操作仅在 Linux 宿主运行，本机 Windows 跳过并已登记 `docs/plan/status.md` §2；Linux 默认 SysV 路径与 SysV→Win64 反向调用未在宿主实跑；L2 自举前端同步属 S3 另卡。
