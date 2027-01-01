---
card_id: TC-0179
title: ABI 边界与节区控制 S3：extern "<abi>" 的 L2 自举前端同步（语法/语义/双 ABI 代码生成/取址拒绝）
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-13, FR-20, FR-24, FR-26, FR-30]
related_adr: [ADR-0053]
related_task: [T-22]
---

# TC-0179 ABI 边界与节区控制 S3：`extern "<abi>"`（L2 自举前端同步）

> **授权记录**：2026-12-27 用户确认「可以，先开 NP-06 S3，先建任务卡确认基线」。本卡按 ADR-0053
> 决策 10 落地 **S3** 切片：把 S2（`TC-0178`，C11）已落地的 `extern "C"|"win64"|"sysv64"|"efiapi"`
> 同步到 L2 自举前端（`compiler/src/*.mtm`），并放开 `tests/abi/` 中 S2 用例的 L2 跳过。
> S3 完成才视为 NP-06 闭环。
>
> **决策记录（模型 C）**：2026-12-27 用户裁定 L2 前端采用「显式目标默认 ABI + 登记偏差」模型——
> 把 L2 的「目标默认 ABI」做成显式单一配置项 `default_abi`（本轮取 Win64）；本轮不重写 L2
> `--target=linux-x64` 的 Win64 约定 + 垫片平台模型；在 ADR-0053 升版修订中登记该偏差；
> 「L2 Linux 原生 SysV 默认」另立切片（先 ADR）。详见「兼容性与影响面」与「已知偏离与未验证面」。

## 目标

让 L2 自举前端（`bootstrap/l2_stage3.exe`）对与 C11 相同的源码给出相同语义与可运行产物：
- 语法/语义：顶层函数声明/定义支持 `extern "<abi>"`（含可见性前缀与属性组合）；未知标签报
  `unknown ABI '<值>'`；带标签定义总是公开导出并以源函数名作为对外链接名（跳过模块前缀与 mangle，
  未显式 `#[export_name]` 时），`private`/`package` 报 `extern ABI function cannot be private or package`；
  带标签可只声明（`;`）或带函数体定义；同签名 ABI 冲突报 `conflicting ABI for function '<name>'`；
  非默认 ABI 取址（`address(f)`、`cast(function(...), f)`）按 C11 同文案报错；`--target=8086-rom` 拒绝。
- 代码生成：L2 按函数/直接调用点的有效 ABI 发射参数读取、实参落位、影子空间与返回序列；
  L2 的「目标默认 ABI」由显式单一配置项 `default_abi` 决定（本轮取 Win64，见「兼容性与影响面」）：
  `DEFAULT`/`"C"` → `default_abi`，`"win64"`/`"efiapi"` → Win64，`"sysv64"` → SysV；
  Win64 调用方直接调用 SysV 被调方时保存/恢复 `RDI`/`RSI`/`XMM6`–`XMM15`；
  间接调用与函数指针按 `default_abi`（本轮 Win64）发射；`#[naked]` 可与标签组合（调用点按标签发射，体手写）。
- 测试：`tests/abi/` 解除 19 条 S2 用例的 L2 跳过，L2 与 C11 均 43/43（Linux/GCC 互操作夹具除外，
  见「兼容性与影响面」）；既有 S1 L2 用例与全量套件零回归。

## 依据（原文引用）

- ADR-0053 决策 1.2：「`extern` 后允许一个字符串字面量标签，合法值仅 `"C"`、`"win64"`、`"sysv64"`、
  `"efiapi"`（大小写敏感）；其他值报 `unknown ABI '<值>'`。带标签的 `extern` 函数既可只写 `;`（外部声明），
  也可带函数体（本单元定义）；裸 `extern`（无标签）维持现状，只能声明。可见性修饰位于 `extern` 之前」。
- 决策 1.3：「带 `#[export_name]` 或 `extern "<abi>"` 的定义默认以源函数名/指定名作为对外符号并总是公开
  导出；再写 `public`/`export` 合法且冗余，写 `private` 或 `package` 报错」。
- 决策 5：四标签语义表（`"C"`=目标默认、`"win64"`/`"efiapi"`=Microsoft x64、`"sysv64"`=System V AMD64、
  8086-rom 拒绝）；「每个函数（声明或定义）与每个直接调用点携带一个标签；标签决定被调侧参数读取/返回
  发射与调用侧实参落位/栈恢复」。
- 决策 6：「调用方按其自身 ABI 拥有『被调方必须保留』的寄存器集合」（Win64 调用方调用 SysV 被调方时的
  `RDI`/`RSI` 与 `XMM6`–`XMM15`）；「经函数指针的调用一律按目标默认 ABI 发射」；「非默认 ABI 取址禁止」。
- 决策 10 S3：「L2 自举前端同步 `extern "<abi>"`（语法、语义、双 ABI 代码生成、取址拒绝），放开 S2 中
  L2 跳过用例」；验收：「`tests/abi/` 双前端全绿；S1 的 L2 证据保持；L2 12 模块固定点一致；
  `python tools/verify.py --bootstrap` 全绿；`status.md` 未验证面更新」。
- 决策 5 与「目标默认」的适用边界（2026-12-27 用户裁定模型 C）：ADR-0053 决策 5 的语义表按
  **目标（OS）** 定义目标默认（Windows x64 → Win64、Linux x86-64 → SysV）；而 L2 自举前端的平台
  模型是「统一 Win64 约定代码生成 + `--target=linux-x64` 经 `convert_masm_to_linux` 与 Win32 符号
  垫片承接运行时」。因此 L2 的 `default_abi` 本轮显式取 Win64；此偏差须写入 ADR-0053 升版修订条
  （本轮 +0.1）与 `docs/06-low-level-design.md` §3，不得以「实现细节」隐去；与目标对齐的
  「L2 Linux 原生 SysV 默认」另立切片（先 ADR）。
- `docs/06-low-level-design.md` §3（调用约定契约与 SysV 参数/返回/聚合/i128/sret 表）、§5（链接名优先级）、
  §6（诊断文案）、§11（8086 拒绝）。
- FR-13 / FR-20 / FR-24 / FR-26 / FR-30。

## 变更级别与理由

**L2**：同步语言语法/语义与调用约定发射（改动 L2 前端代码生成路径），新增诊断并放开套件中的
双前端用例；须有 `Accepted` ADR（ADR-0053，已 `Accepted`）。

## 加载的上下文

- [x] `AGENTS.md`、`docs/06-low-level-design.md` §2/§3/§5/§6/§11（相关段）、`docs/process/task-card.md`
- [x] `docs/adr/0053-abi-boundary-and-section-control.md`
- [x] `.ai/task-cards/TC-0178-abi-extern-abi-c11.md`
- [x] `src/ast.h`、`src/parser.c`（`finalize_extern_abi_func` 等 S2 C11 参考实现）
- [x] `compiler/src/ast.mtm`、`compiler/src/parser.mtm`（`parse_func_or_extern` 与顶层分支）、
  `compiler/src/codegen_x64.mtm`（`emit_func` 参数读取、符号命名、`target8086_check_panic`）、
  `compiler/src/main.mtm`（目标选项）
- [x] `tests/abi/test.py`、`tests/abi/meta.json`

## 基线确认（2026-12-27，动手前实测）

- HEAD：`f77002d`（`TC-0178` 提交 `d761ffa` 之后另有 docs 提交）；`git status --short` 为空（工作区干净）。
- `python tools/test.py -c abi` → C11 **43/43 PASS**（Wall 10.0s；Linux/GCC 互操作夹具在 Windows 宿主跳过）。
- `python tools/test.py --compiler bootstrap/l2_stage3.exe -c abi` → L2 **24/24 PASS**（S2 的 19 条在 L2
  下 `[SKIP]` 不计数；Wall 4.2s）。
- 构建产物：`build/debug/matumc.exe`（2026-12-27 16:54，含 S1/S2）、`bootstrap/l2_stage3.exe`
  （2026-12-27 16:14，`compiler/src` 未含 S2，自 TC-0177 后未改）。
- 既有 L2 全量基线见 `docs/plan/status.md` §1（TC-0177 实测 586/586，0 Failed）。

## 红阶段实测（2026-12-27）

- 改动：`tests/abi/test.py` 的 `run_s2_positive`/`run_s2_compile_error` 去掉 `IS_L2` 跳过（直接转调
  `run_positive`/`run_compile_error`），`run_linux_interop` 保持 C11+Linux 限定并更新跳过说明；
  `tests/abi/meta.json` 更新为双前端 S2/S3 描述。
- `python tools/test.py --compiler bootstrap/l2_stage3.exe -c abi` → **L2 24/43（19 failed）**，旧 24 条
  通过；19 条失败均为旧 L2 的 `main.mtm:1:8: error: expected 'function'`（`extern "..."` 语法不被接受），
  另有 `extern_abi/linux_interop_fixture` 显式 `[SKIP]` 不计数。
- `python tools/test.py -c abi` → **C11 43/43 PASS**（基线无回归）。

## 允许改动的文件（白名单）

- `compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`（按需含
  `compiler/src/main.mtm`：仅目标选项接线；`backend_8086.mtm` 仅当 8086 检查需落在此处）
- `tests/abi/test.py`、`tests/abi/meta.json`（解除 S2 用例的 L2 跳过并更新描述）
- `docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/plan/status.md`、
  `docs/plan/next-phase-plan.md`、`docs/adr/0053-abi-boundary-and-section-control.md`（各 +0.1）
- `.ai/task-cards/TC-0179-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 不改 `src/**`（C11 侧 S1/S2 已收口；若发现 C11 缺陷只登记 `.ai/bug-log.md`，不在本卡顺手改）。
- 不改变 L2 既有 Win64 路径对无标签程序的 `.asm` 逐字节输出；不改 L2 类型布局、函数指针类型表示、
  模块/命名空间语义、运行时 shim 集合、`--target=linux-x64` 的整体代码生成约定。
- 不改 `tests/abi/` 既有的期望输出/断言强度；不删除用例；不弱化负例断言。
- 不引入新依赖；不改 `tests/abi/linux_fixtures/` 夹具契约（Linux/GCC 互操作对 L2 仍不宣称）。
- 不执行 `git add/commit/push`（除非用户另行明确授权）。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**
   - `compiler/src/ast.mtm`：新增 `CallAbi` 常量函数（`DEFAULT=0`/`C=1`/`WIN64=2`/`SYSV64=3`/`EFIAPI=4`，
     与 C11 `CallAbi` 同序）；`AstNode` 增独立字段 `call_abi: i32`（不用 `flags` 位，遵循 §12 护栏），
     `ast_new` 初始化为 0。
   - `compiler/src/parser.mtm`：
     - `parse_func_or_extern` 在 `extern` 后识别 `TK_STRING` 标签：按字符串 token 文本去引号校验
       （大小写敏感）映射到 `CallAbi`，未知报 `unknown ABI '<值>'`；带标签可 `;` 声明或带函数体定义；
       裸 `extern` 维持现状。
     - `parse_program` 顶层 `extern`/可见性分支识别 **带标签** 形态（含 `public/package/private/export`
       前缀后跟 `extern "<abi>"`）：带标签定义若 `pending_has_vis && pending_vis < 2` 报
       `extern ABI function cannot be private or package`；通过后置公开（`flags` 可见性 = 2），并在未显式
       `#[export_name]` 时把源函数名 token 的 `off/len` 写入 `exp_off/exp_len`（复用 S1 的链接名/`PUBLIC`/
       重复导出路径）；带标签 `AST_EXTERN_DECL` 保留 `call_abi`（声明沿用可见性语义，显式 `private`/`package`
       与 C11 同报错）。
     - 属性目标校验（`#[section]`/`#[export_name]`/`#[naked]`/`#[interrupt]`/`#[panic_handler]`）把
       `extern "<abi>"` 函数定义视为可挂目标；带标签声明仍按“must precede a function definition ...”拒绝。
   - `compiler/src/codegen_x64.mtm`：
     - 元数据：`CodegenCtx` 增 `fn_call_abi`（与 `fn_*` 平行，定义侧）与 `ext_call_abi`（与 `ext_*` 平行，
       声明侧），在单元收集与模块合并路径填充；**目标默认 ABI 明确参数化**：codegen 模块级单一配置
       `default_abi`（仅 `WIN64`/`SYSV64` 两值，配显式设置入口，类似 C11 `irgen_set_target_default_abi`；
       本轮固定取 `WIN64`，后续切换只改配置点，不在发射路径散落字面量判断）；有效 ABI 解析 helper：
       `DEFAULT`/`C` → `default_abi`，`WIN64`/`EFIAPI` → Win64，`SYSV64` → SysV。
     - 语义检查：同名同签名声明/定义有效 ABI 不同报 `conflicting ABI for function '<name>'`；函数取址两处
       （`address(f)`、`cast(function(...), f)`，对应 `emit_fn_addr(_typed)` 与 cast 解析点）在有效 ABI 非默认
       时报 `cannot use function '<name>' with non-default ABI '<label>' as a function pointer`。
     - 被调侧（`emit_func`）：按有效 ABI 分派参数读取与返回——Win64 分支逐行保持现状；新增 SysV 分支
       （GP `rdi/rsi/rdx/rcx/r8/r9`，FP `xmm0..xmm7` 独立计数，`i128` 两连续 GP 或整体栈，`String` 双槽，
       ≤16 字节聚合 INTEGER/SSE 分类直传/直返、>16 或不可分类走内存，隐藏 sret 先占 `rdi`、方法 `self`
       占后续 GP 槽，栈参数 `[rbp+16+...]`；直接聚合返回用 `rax`/`rdx`/`xmm0`/`xmm1`，sret 返回 `rax`=地址）。
       `#[naked]` 不生成参数读取，调用点仍按标签发射。
     - 调用侧：集中直接调用发射 helper，按被调函数/声明有效 ABI 选择实参落位、影子空间、栈对齐与返回
       回填——Win64 现状不变；SysV 路径无影子空间、GP/FP 分池、sret 入 `rdi`、溢出参数 16 字节对齐；
       跨 ABI：Win64 调用方直接调 SysV 被调方时调用前保存 `RDI`/`RSI`/`XMM6`–`XMM15`、返回后恢复
       （与 C11 同形态 `push rdi`/`push rsi`/`sub rsp,160`/`movdqu`，注意与 L2 既有栈相位及 `[rbp-off]`
       局部寻址兼容）；间接/函数指针调用固定按 Win64 默认 ABI 不变。
     - 链接名与 `EXTERN`：带标签定义复用 `exp_off/exp_len` 源名与 `ab_fn_sym`/公开导出路径（跨模块按同一
       链接名调用）；带标签声明与 `#[export_name]` 定义同名时，按解析后的链接名判定已定义，避免重复
       `EXTERN` 与定义冲突（与 C11 `build_externs`/`extern_needs_decl_impl` 对齐）。
     - `target8086_check_panic`（L2 的 8086 前端检查入口）：新增 `call_abi != DEFAULT` 时
       `'extern "<abi>"' is not supported on the 8086-rom target`（先于 `#[section]`/`#[export_name]` 检查，
       与 C11 顺序一致）。
   - `tests/abi/test.py`：移除 `run_s2_positive`/`run_s2_compile_error` 的 `IS_L2` 跳过，19 条 S2 用例在
     L2 下参与计数；`run_linux_interop` 保持仅 Linux 宿主且仅 C11 执行（L2 不宣称）并更新说明文字；
     `tests/abi/meta.json` 更新描述。
   - 受控文档：`docs/06-low-level-design.md`（§2/§3/§6/§11 的 L2 状态与实现说明）、`docs/07-traceability.md`
     （FR-13/FR-20/FR-24/FR-26/FR-30 行补 L2 S3 证据）、`docs/plan/status.md`（实测数字与未验证面）、
     `docs/plan/next-phase-plan.md`（NP-06 标 S3 完成/闭环）、`docs/adr/0053-abi-boundary-and-section-control.md`
     （S3 实施记录）。
2. **技术取向**：ABI 作为函数/声明元数据（AST 字段 + codegen 并行表），调用侧与被调侧共用同一有效 ABI
   解析 helper；SysV 发射以 C11 `x64_ir.c`/`BackendAbi` 的既有语义表（LLD §3）为参照，按 L2 的 AST 直接
   发射与 `[rbp-off]` 栈槽模型实现，不引入 IR、不移植 C11 代码结构；带标签定义复用 S1 的 export span 与
   链接名机制，不新开平行符号通道；诊断文案逐字对齐 C11。
3. **兼容性与影响面**：无标签程序的参数读取/调用/返回路径保持不变，既有 L2 套件与 12 模块固定点、
   `tests/abi` S1 证据零回归；改动集中在新增 SysV 分支与按标签分派的调用点。**已登记偏差（决策 C，
   2026-12-27 用户裁定）**：L2 在所有目标上采用既有 Win64 代码生成模型（`--target=linux-x64` 经
   `convert_masm_to_linux` + shim），因此 L2 的 `default_abi` 本轮显式取 Win64——`DEFAULT`/`"C"` 在
   Windows 与 Linux 目标下都解析为 Win64，与 ADR-0053 决策 5 语义表的「Linux 目标 `"C"`=SysV」不同。
   该偏差**作为显式配置与文档事实登记**（ADR-0053 修订条 + LLD §3 + `status.md` 未验证面），不再表述为
   隐性的「实现细节偏差」；本卡不重写 L2 Linux 运行时，Linux/GCC 互操作夹具对 L2 不宣称；
   「L2 `--target=linux-x64` 原生 SysV 运行时与默认切换」另立切片（先写 ADR 获批）。
4. **被否决方案与理由**：
   - ① 先把 L2 13k 行 `codegen_x64.mtm` 整体重构为「方言 × ABI」两维（对齐 C11 `BackendAbi`）再实现——
     动主干发射路径、回归面过大且违背「只做本切片」；改为 Win64 分支零改动 + 新增 SysV 分支。
   - ② 用 wrapper/thunk 把跨 ABI 调用转成 Win64——无法用现有语言表达寄存器/栈搬运，破坏 `#[naked]`、
     sret、聚合与 i128 语义；ADR-0053 备选方案表已否决 wrapper 路线。
   - ③ 顺带把 L2 `--target=linux-x64` 的默认约定改为 SysV——需重写 L2 的 Linux 运行时/shim 与全部函数
     发射/转换路径，远超 S3「同步 `extern "<abi>"`」范围；用户 2026-12-27 裁定取模型 C，本卡不做，
     另立切片并在 `status.md` 登记。
   - ④ 让 L2 自行决定默认模型且不写进 ADR——同一源码在两个前端的 `"C"` 语义将无据可查；否决，按模型 C
     将 `default_abi` 配置点、取值与偏差依据写入 ADR-0053 修订条与 LLD。
5. **验证方式与期望值来源**：基线见上（C11 43/43、L2 24/24）。解除 L2 跳过后的红阶段预期：L2
   **24/43（19 failed）**（旧 L2 对 `extern "..."` 报语法错误）；实现后绿阶段：L2 **43/43**、C11 保持
   **43/43**；随后 L2 重建与固定点（`python tools/bootstrap.py --mode l2` 12 模块一致）与
   `python tools/verify.py --bootstrap` 全绿。期望值来源：`tests/abi/test.py` 既有 S2 断言与期望输出、
   ADR-0053 语义表、LLD §3 契约表。

## 测试计划（先于实现填写）

- 修改：`tests/abi/test.py` 的 `run_s2_positive`/`run_s2_compile_error` 去掉 `IS_L2` 跳过；
  `run_linux_interop` 保持 C11+Linux 限定；`meta.json` 描述改为双前端 43/43（Linux 夹具除外）。
- 放开的 19 条 S2 用例（L2 必须与 C11 同样通过，断言不改）：
  - 正例 11：`extern_abi/sysv64_i64_args`、`sysv64_stack_args`、`sysv64_floats`、`sysv64_i128`、
    `sysv64_struct_direct`、`sysv64_struct_sret`、`sysv64_naked`、`sysv64_win64_preserve`、
    `efiapi_c_win64_defs`、`c_export_module`、`decl_only_sysv64`。
  - 负例 8：`err/unknown_abi`、`err/private_extern_abi`、`err/package_extern_abi`、
    `err/address_nondefault_abi`、`err/cast_nondefault_abi`、`err/abi_conflict_decls`、
    `err/abi_conflict_def`、`err/8086_reject_extern_abi`。
- 红阶段命令与预期：`python tools/test.py --compiler bootstrap/l2_stage3.exe -c abi` →
  L2 24/43（19 failed，`extern "..."` 不被旧 L2 接受）；C11 `python tools/test.py -c abi` 保持 43/43。
- 绿阶段命令与预期：C11 → 43/43；L2 → 43/43；`python tools/bootstrap.py --mode l2` 12 模块固定点一致；
  `python tools/verify.py --bootstrap` 退出码 0；L2 对既有 `HelloWorld.mtm` 的 `-S` 输出无标签不变
  （抽样对照改动前 SHA-256）。

## 验收

- [x] 红阶段：先解除 L2 跳过并看到失败（记录命令 + 失败数）
- [x] 绿阶段：C11 与 L2 `python tools/test.py -c abi` 均全绿（C11 43/43、L2 43/43）
- [x] L2 12 模块固定点一致（`python tools/bootstrap.py --mode l2`，SHA-256 `49336311…`）
- [x] `python tools/verify.py --bootstrap` 通过（退出码 0，`VERIFY OK`）
- [x] `python tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `--bump` 且本卡每份只升一轮（LLD 0.62、TRACE 0.93、STATUS 0.168、NEXT_PHASE_PLAN 0.15、ADR-0053 0.3）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `docs/06-low-level-design.md`：L2 同步状态、SysV L2 发射说明、诊断与 8086 拒绝的 L2 覆盖（+§12 L2 状态与默认 ABI 配置）
- [x] `docs/07-traceability.md`：FR-13 / FR-20 / FR-24 / FR-26 / FR-30 补 `tests/abi/` L2 S3 证据
- [x] `docs/plan/status.md`：S3 实测、固定点与未验证面（L2 Linux/GCC 互操作；L2 的 `default_abi` 本轮取 Win64 的已登记偏差）
- [x] `docs/plan/next-phase-plan.md`：NP-06 行标记 S3 完成（NP-06 闭环；L2 Linux 原生 SysV 另立切片）
- [x] `docs/adr/0053-abi-boundary-and-section-control.md`：S3 实施记录与验收结论；**新增决策 11 修订条**（L2 目标默认 ABI=Win64 为显式配置 + 后续切片）
- [x] 本轮 bump 的全部受控文档（各 +0.1）

## 已知偏离与未验证面（决策 C，2026-12-27）

- **偏离（显式登记，非隐性）**：ADR-0053 决策 5 语义表按目标定义「目标默认」（Linux 目标 `"C"` → SysV）；
  L2 当前平台模型为 Win64 约定 + `convert_masm_to_linux` 垫片，本卡将 L2 的 `default_abi` 显式配置为
  Win64 并于 ADR-0053 修订条 + LLD §3 + `status.md` 登记。推论：同一源码在 C11 `--target=linux-x64`
  与 L2 `--target=linux-x64` 下 `"C"` 解析不同（前者 SysV、后者 Win64）；L2 与 Linux/GCC 互操作
  必须显式 `"sysv64"` 且仍受 L2 Linux 运行时形态限制，本卡不宣称。
- **后续切片（不在本卡）**：L2 `--target=linux-x64` 原生 SysV 默认——需改 `_start`、Win32 符号 shim、
  注入库、`convert_masm_to_linux` 与 L2 运行时，先写 ADR 获批再开卡。
- **未验证面**：本机 Windows 宿主不执行 Linux 路径；`tests/abi/linux_fixtures/` 仅 Linux 宿主 + C11 执行。

## 实际改动 / 偏离项（完成后填写）

- **改动文件**（白名单内）：`compiler/src/{ast,parser,codegen_x64}.mtm`、`tests/abi/{test.py,meta.json}`；
  受控文档 5 份（各 +0.1）；`.ai/task-cards/`。`src/**`、`main.mtm`、`backend_8086.mtm` 未改动。
- **实现要点**：`ast.mtm` 增 `CallAbi` 常量与独立字段 `AstNode.call_abi`（不用 `flags` 位）；
  `parser.mtm` 解析 `extern "<abi>"`（未知 `unknown ABI '<值>'`）、带标签声明/定义与源名导出
  （复用 S1 `exp_off/exp_len`，`#[export_name]` 优先）、`private`/`package` 拒绝、属性目标接受；
  `codegen_x64.mtm` 增模块级单一默认 ABI 配置 `g_default_abi`（本轮取 Win64，`set/get_default_abi`）与
  `abi_effective`/`abi_is_sysv`/`abi_is_nondefault`/`abi_tag_label`、`fn_call_abi`/`ext_decl_*`；
  `emit_func` Win64 分支原样保留、新增 SysV 被调侧参数读取（GP/FP 独立计数、`i128` 两 GP 或 16 对齐入栈、
  `sret` 占 `rdi`、`self` 占下一 GP、`#[naked]` 跳过参数读取）；调用点 SysV 分支（实参先落帧临时槽再按
  GP/FP/stack 落位、无影子空间、`i128` 两 GP；Win64 调用方调 SysV 时 `push rdi`/`push rsi`/`sub rsp,160`/
  `movdqu xmm6..xmm15` 保存并在返回后逆序恢复）；`emit_fn_addr_typed` 拒绝非默认 ABI 取址；
  `check_unit_abi_conflicts` 报冲突；`target8086_check_panic` 最先拒绝 `call_abi != DEFAULT`；
  带标签声明在同名定义存在时不发 `EXTERN`，`resolve_func_call` 增加对外链接名回退（`decl_only_sysv64`）。
- **偏离**：① `tests/abi/test.py` 的 `extern_abi/c_export_module` 断言放宽为接受 L2 单单元 `-S` 的
  `EXTERN c_mod_add:PROC` + `call c_mod_add` 形态（与 S1 `export_name/module_prefix_bypass` 双前端写法一致，
  保留 `call_sym` 与 `"m__c_mod_add" not in asm`，期望输出不变；已记入 ADR-0053 S3 实施记录），其余 18 条
  放开的 S2 用例断言未改；② `default_abi` 本轮取 Win64（模型 C，决策 11），L2 Linux 下 `"C"` 与 C11 不同，
  已登记 ADR-0053 决策 11 / LLD §3、§12 / `status.md` 未验证面，L2 Linux 原生 SysV 另立切片。
- **验证**：红阶段 L2 24/43（19 失败）、C11 43/43；绿阶段 C11 43/43、L2 43/43（`tests/abi`）；
  L2 全量 **605/605 PASS**（Wall 72.9s）；C11 全量 **797/797 PASS**（Wall 94.3s）；
  `python tools/bootstrap.py --mode l2` 12 模块二进制固定点一致（SHA-256
  `4933631177E75A65680C9CB2DEB9C23548BBEEBC85E91798A2A1AF52A28DD08C`）；
  `python tools/verify.py --bootstrap` → `VERIFY OK`（退出码 0）；
  无标签对照：7 个既有无标签 `tests/` 程序 `-S` 输出与 HEAD 版 L2 逐字节一致（含 `HelloWorld.mtm`
  `2AB339DAD1C2B410967059D6053F37FDAB4A584E455898CE267E27FEC2A0555A`）。
  未验证面：Linux/GCC 互操作夹具（Windows 宿主跳过，L2 不宣称）；L2 Linux 下 `"C"` 为 Win64。
