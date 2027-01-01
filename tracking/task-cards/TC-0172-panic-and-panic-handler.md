---
card_id: TC-0172
title: 落地 ADR-0051：panic 与 #[panic_handler]（S1 属性面 → S2 运行期 → S3 目标边界）
level: L2
status: Done
owner: funnyddq
created: 2026-12-26
related_fr: [FR-19, FR-30]
related_adr: [ADR-0051]
related_bug: [BUG-070, BUG-071]
---

# TC-0172 落地 ADR-0051：`panic` 与 `#[panic_handler]`

## 目标

按 ADR-0051（2026-12-26 用户批准）分三片落地 `panic` 与 `#[panic_handler]`：

- **S1（属性面）**：`#[panic_handler]` 可声明、可登记、全程序至多一个；语法与签名前置校验；
- **S2（运行期）**：`panic` 成为编译器内建（`panic(msg: String)`），调用点发射用户处理器 +
  目标终止序列；hosted 缺处理器时走默认行为（stderr 打印 `panic: <msg>` + 退出码 101）；
- **S3（目标边界）**：freestanding 缺处理器诊断、8086-rom 显式拒绝、需求与追踪矩阵同步。

## 依据（原文引用）

- ADR-0051 决策 1：`panic` 是编译器内建，语法 `panic(msg: String): void`。
- ADR-0051 决策 2：处理器形态 `#[panic_handler] unsafe function handler(msg: String): void`，
  全程序至多一个；语言暂无 `never`，靠编译器在处理器返回点追加目标终止序列兜底。
- ADR-0051 决策 3：hosted 未提供处理器时打印 `panic: <msg>` 到 stderr 并以退出码 101 终止；
  hosted 下用户处理器优先于默认行为。
- ADR-0051 决策 4：freestanding 下**用到 `panic` 时**必须有且仅有一个处理器；缺失诊断
  `error: freestanding target requires a #[panic_handler] function`（挂 `panic` 调用点）；
  重复诊断 `error: duplicate #[panic_handler] function`（挂第二个声明处）。
- ADR-0051 决策 5：8086-rom 显式拒绝 `panic` 与 `#[panic_handler]`。
- `docs/06-low-level-design.md` §3 调用约定（`String` 实参占 2 个整数槽）、§6 诊断契约。

## 变更级别与理由

**L2**：改动 C11 前端（`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/irgen.c`、`src/ir/ir.h`、
`src/backend/x64_ir.c`）与 L2 自举前端（`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、
`compiler/src/codegen_x64.mtm`），涉及语言面（新增内建名与属性）、IR 指令集（S2 的终止序列内建）、
诊断契约（新增文案）。ADR-0051 已 `Accepted`，本卡按其决策分片实施；不改不变量 `I-01`～`I-12`，
双前端锁步（I-05），能力正例 + 负例诊断（I-06）。

## 加载的上下文

- [x] AGENTS.md、`.ai/bug-log.md`、`docs/plan/status.md`、`docs/plan/next-phase-plan.md`（NP-05）
- [x] `docs/adr/0051-panic-and-panic-handler.md`（本卡的上位决策）
- [x] `src/parser.c`（顶层属性解析：`layout`/`packed`/`align`/`must_use`/`naked`/`interrupt`/`linker_symbol`）
- [x] `src/ast.h`、`src/ast.c`（节点属性位与克隆拷贝）
- [x] `src/ir/irgen.c`（`check_must_use_expr`、函数定义降级）
- [x] `compiler/src/parser.mtm`（顶层属性解析与 `flags` 位：4=must_use、8=vis、32=naked、64=interrupt）
- [x] `compiler/src/ast.mtm`（`AstNode` 字段与 `ast_new` 显式初始化）
- [x] `compiler/src/codegen_x64.mtm`（函数登记表 `cg.fn_*` 与 `fn_must_use` 赋值点）
- [x] `src/lib/stdio.mtm`、`compiler/src/codegen_x64.mtm` 运行时 helper（`__matum_print_str`
      用 `GetStdHandle(-11)` 写 stdout；stderr 用 `-12`）

## 设计方案（五要素，编码前必填）

1. **改动点与文件**（2026-12-26 编码前细化；诊断落点按实际代码结构修正）：
   - **S1（属性面）**：
     - C11：`src/ast.h`（`ASTNode` 新增 `int is_panic_handler`）+ `src/ast.c`（克隆拷贝该字段）+
       `src/parser.c`（顶层属性分派新增 `panic_handler` 分支、pending 应用点、位置校验）+
       `src/ir/irgen.c`（`add_function_symbol` 登记/重复判定 + `lower_function` unsafe 与签名校验）。
     - L2：`compiler/src/ast.mtm`（`AstNode` 新增 `is_panic_handler: i32`，`ast_new` 显式清零）+
       `compiler/src/parser.mtm`（属性分派 + pending 应用 + 位置校验）+
       `compiler/src/codegen_x64.mtm`（`fn_is_panic_handler` 登记表 + 重复判定 + unsafe/签名校验）。
     - 测试：新增 `tests/panic/`（收口时 15 条：运行器原生 12 + 自定义检查 3，见「测试计划」；首版 11 条）。
   - **S2（运行期）**：
     - C11：`src/ir/ir.h`（`IRI_PANIC_DEFAULT` + `IRI_TRAP` 两个新内建）+ `src/ir/ir.c`（`--ir` 打印无需表）
       + `src/ir/irgen.c`（`lower_call_expr` 识别 `panic`，`lower_panic` 降级：有处理器 → `lower_call` 调处理器
       + `IRI_TRAP`；无处理器 hosted → `IRI_PANIC_DEFAULT` + `IRI_TRAP`；RET 点追加 `IRI_TRAP`）+
       `src/backend/x64_ir.c`（`IRI_PANIC_DEFAULT` = `GetStdHandle(-12)` + `WriteFile` + `ExitProcess(101)`；
       `IRI_TRAP` = hosted `ExitProcess(101)` / freestanding `ud2`；freestanding 缺处理器诊断在此前的 irgen）。
     - L2：`compiler/src/codegen_x64.mtm`（调用分派识别 `panic`；有处理器 → 备参 rcx/rdx 后
       `call <handler>` + 终止序列；无处理器 hosted → `call __matum_panic_default` + 终止序列；handler 收尾与
       函数体落空处追加终止序列；`emit_runtime_helpers` 新增 `__matum_panic_default`（`GetStdHandle(-12)` +
       `WriteFile` + `ExitProcess(101)`））。跨模块处理器：导入方符号来自 `struct_reg_collect_mod` 对依赖
       单元**源文件**的收集（`m_panic_handler` / `m_ph_mod` 并行数组），别名条目上的 extern 由
       `emit_unit_mod` 直接发射（本单元源码里没有处理器的文本引用，无法走源码 span 的 ext 表）。
   - **S3（目标边界）**：
     - C11：`src/ir/irgen.c`（`g_freestanding` 下 `panic` 调用点缺处理器诊断）+
       `src/backend/backend_8086.c`（`target8086_check_ast` 拒绝 `panic` 调用与 `#[panic_handler]` 声明）。
     - L2：`compiler/src/codegen_x64.mtm`（`is_lib == 2` 下缺处理器诊断；另提供
       `target8086_check_panic`：扫描 AST 拒绝 `panic` 调用与 `#[panic_handler]` 声明）+
       `compiler/src/main.mtm`（`compile_8086_rom` 在既有 `target8086_check_ast` 之前调用它）。
       说明：L2 的 8086 闸门本体在 `compiler/src/backend_8086.mtm`，该文件不在本卡白名单，
       故检查函数落在 `codegen_x64.mtm`、由 `main.mtm` 接线，不扩白名单。
     - 文档：`docs/03-requirements.md`（FR-19 / FR-30 增补）、`docs/07-traceability.md`、
       `docs/06-low-level-design.md` §2（新内建）/§6（诊断契约）、`docs/plan/status.md`。
2. **技术取向**：
   - 属性用**独立节点字段**（`is_panic_handler`）而非复用 `flags` 位——避开 L2 自举前端
     「共享表新增标志位须全仓 grep 读取点」的护栏，也避免既有 `flags` 掩码读点被误触发；
     两侧 `ast_new`/克隆路径显式初始化，杜绝未初始化读（确定性 I-05）；
   - 全程序唯一性在**函数登记处**判定：C11 在 irgen `add_function_symbol`（函数定义与 extern 声明
     统一经过该函数，登记序即程序序；多模块合并路径下全部定义可见）；L2 在 `cg.fn_*` 登记循环
     （本单元定义 + 导入别名条目；`-o` 模式下入口单元会以「定义 + 别名」登记两次，须按名字与模块归属
     排除自身），与 `fn_must_use` 同层；
   - `panic` 定位为编译器内建（与 `volatile_read`/`atomic_load` 同族），不占标准库命名空间；
   - 终止序列以 **两个平台无关 IR 内建**承载：`IRI_PANIC_DEFAULT`（hosted 缺省行为：stderr 打印
     `panic: <msg>` + `ExitProcess(101)`，仅 hosted 发射）与 `IRI_TRAP`（终止兜底：hosted
     `ExitProcess(101)`、freestanding `ud2`）——IR 文本不含方言（I-02），序列由后端按目标发射；
     调用点与处理器 RET 点**双重**兜底（ADR-0051 决策 2 + TC S2 契约）；
   - L2 跨模块处理器：导入方符号来自 `struct_reg_collect_mod` 对依赖单元**源文件**的收集
     （`m_panic_handler` / `m_ph_mod` 并行数组），别名条目上的 extern 由 `emit_unit_mod` 直接发射
     ——不改接口格式，不改既有 flags 位（原「经 mtmi 回读」的表述基于错误前提，见否决 E）。
3. **兼容性与影响面**：
   - `#[panic_handler]` 从「unknown attribute」编译错误变为可用属性（新增语言面）；
   - `panic` 作为新内建名占用标识符（此前是自由名）——按 ADR-0051 决策 1 接受；
   - S2/S3 改动 L2 生成物形态 → 须重跑 L2 12 模块固定点与 L2 全量；
   - C11 前端与 L2 前端必须同片锁步（I-05），不得只落一侧；
   - 已知边界（登记不修）：C11 manifest 多单元包路径下，跨单元 extern 声明克隆
     （`module.c` `clone_extern_from_func`）不携带 `is_panic_handler`——入口单元对库模块
     （`k==0` 内联）不受影响；用户模块经 manifest 多单元编译且处理器在非入口单元的场景，
     处理器不可见。本卡白名单不含 `src/module.c`，该缺口记入 `.ai/bug-log.md` 待后续卡片处理。
4. **被否决方案与理由**：
   - **否决 A：把 `panic` 做成 `core` 层标准库函数**。理由：库函数要调用用户程序里的处理器，
     编译器必须隐式注入符号，与 ADR-0030 决策 2「一律显式 import，编译器不隐式注入」相悖。
   - **否决 B：`panic!` 宏**。理由：当前无宏系统（属 NP-14 / T4），宏展开点难双前端一致，
     且诊断契约需另立；ADR-0051 已列为复审触发条件。
   - **否决 C：freestanding 无条件要求处理器**。理由：每个不 panic 的裸机程序都要写处理器，
     缺失诊断无处挂位置，既有用例需全量改写；ADR-0051 备选表已记录。
   - **否决 D：复用 `flags` 高位承载 `is_panic_handler`**。理由：L2 前端 `flags` 已被
     4/8/32/64/256/512/1024/2048/65536/131072 占用，且存在 `flags == 0` 与掩码读点，
     新增位须全仓 grep 全部读取点并显式过滤（AGENTS §4 护栏），收益低于独立字段。
   - **否决 E：经 mtmi 接口文本携带 `#[panic_handler]` 让导入方回读**。编码前核对代码后否决：
     L2 导入方的符号由 `struct_reg_collect_mod` 直接解析依赖单元**源文件**得到，`.mtmi` 只是输出产物、
     没有任何回读路径；改接口文本对功能无贡献，还会改动无关模块的接口输出。跨模块可见性改由收集期的
     `m_panic_handler` 并行数组承载。
5. **验证方式与期望值来源**：
   - TDD 红：先写 `tests/panic/` 首版 11 条用例，改前 C11 与 L2 全套失败（属性用例报
     `unknown attribute`，`panic` 调用用例报 `call to undeclared function 'panic'`）；
   - 绿：改后 C11 与 L2 双前端全绿；`python tools/bootstrap.py --mode l2` 12 模块固定点一致；
     `python tools/verify.py --bootstrap` 全绿；
   - 期望值来源：诊断文案取自 ADR-0051 决策 4 的原文；退出码 101 取自 ADR-0051 决策 3；
     语法/签名校验文案沿用 `#[naked]` 既有句式（`'#[panic_handler]' function must be declared
     'unsafe function'` 等）；不写死运行数字。

## 测试计划（先于实现填写）

新增套件 `tests/panic/`（`test.ps1` + 用例文件；`tools/test.py` 目录扫描自动发现，无需中央注册）。
运行器原生用例 12 条 + 自定义检查 3 条（沿用 `tests/modules/test.ps1` 的「`Invoke-TestCases` 之后
自定义编译并并入结果计数」模式）：

| # | 用例 | 类型 | 期望 |
| --- | --- | --- | --- |
| 1 | `panic/panic_default` | `run` | 无处理器，先 `print("before\n")` 再 `panic("boom")`；stdout `before` + stderr `panic: boom`，`ExpectExit = 101`（决策 3） |
| 2 | `panic/custom_handler` | `run` | 处理器打印后返回；期望 `handler: custom`、`ExpectExit = 101`（处理器优先于默认行为） |
| 3 | `panic/xmod_handler` | `run` | 处理器在导入模块 `panic_xmod_lib.mtm`；期望 `xmod: cross`、`ExpectExit = 101`（跨模块可见） |
| 4 | `panic/err_duplicate` | `compile_error` | 两个 `#[panic_handler]`；`duplicate #[panic_handler] function`（决策 4） |
| 5 | `panic/err_not_unsafe` | `compile_error` | 非 `unsafe` 处理器；`must be declared 'unsafe function'` |
| 6 | `panic/err_sig` | `compile_error` | 处理器参数非 String；`must take exactly one String parameter` |
| 7 | `panic/err_position` | `compile_error` | `#[panic_handler]` 挂在 `let` 前；`panic_handler attribute must precede a function` |
| 8 | `panic/err_freestanding_missing` | `compile_error`（`--target=x64-freestanding`） | 用 `panic` 无处理器；`freestanding target requires a #[panic_handler] function`（决策 4） |
| 9 | `panic/err_panic_args` | `compile_error` | `panic()` 零实参；`panic() requires 1 argument` |
| 10 | `panic/err_panic_type` | `compile_error` | `panic(42)`；`panic() requires a String argument` |
| 11 | `panic/err_8086_panic` | `compile_error`（`--target=8086-rom`） | 用 `panic`；`panic is not supported on the 8086-rom target`（决策 5） |
| 12 | `panic/err_8086_handler` | `compile_error`（`--target=8086-rom`） | 声明 `#[panic_handler]`；`'#[panic_handler]' is not supported on the 8086-rom target`（决策 5） |
| 13 | `panic/freestanding_handler_asm` | 自定义汇编断言（`--target=x64-freestanding -S -c`） | 处理器 + `panic`；汇编含对处理器的 `call` 且 `ud2` ≥ 2 处（处理器收尾 + 调用点） |
| 14 | `panic/user_program_handler_asm` | 自定义汇编断言，仅 C11（L2 无 `--user-program`） | `--target=x64-freestanding --user-program`；汇编含 `mov rdi, 101` 与 `mov eax, 1`（Atalanta `sys_exit`） |
| 15 | `panic/diag_positions` | 自定义诊断位置断言 | 允许可选列号的正则：duplicate 挂第二个处理器声明行；freestanding 缺处理器挂 `panic` 调用行；8086 拒绝 `panic` 挂调用行 |

- 运行器没有通用的「汇编包含」用例类型（`asm_expect` 专用于 `__T<8hex>` 泛型实例符号断言），
  故 13/14/15 用自定义检查；双前端诊断格式不同（C11 `文件:行:`、L2 `文件:行:列:`），
  故位置断言用 `:行(?::列)?:` 形式的正则。
- 红阶段命令与实测：`python tools/test.py -c panic`（C11）与
  `python tools/test.py -c panic --compiler bootstrap/l2_stage3.exe`（L2）。首版 11 条用例
  红阶段实测两端均 **0/11**（属性用例报 `unknown attribute`，`panic` 调用用例报
  `call to undeclared function 'panic'`）；第 9、10、14、15 条为编码中按错误路径与位置覆盖补入，
  其红阶段证据见「实际改动 / 偏离项」。
- 绿阶段命令：同上两命令全绿（C11 15/15、L2 14/14）；随后
  `python tools/bootstrap.py --mode l2`（固定点）、`python tools/verify.py --bootstrap`（全绿）。

## 允许改动的文件（白名单）

- `src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/ir.h`、`src/ir/irgen.c`、`src/backend/x64_ir.c`
- `src/backend/backend_8086.*`、`src/main.c`
- `compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/main.mtm`
- `tests/panic/**`
- `.ai/bug-log.md`、`.ai/task-cards/TC-0172-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`
- `docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、
  `docs/plan/status.md`（各 +0.1）、`docs/site/`

## 明确禁止

- 不改 `src/ir/` 的既有指令语义、不改调用约定、不改公开 CLI、不改不变量。
- 不改 ADR-0051 已定的决策（口径变更须用户批准后另开 ADR）。
- 不弱化既有测试断言、不跳过门禁、不用 `--no-verify`。
- 不执行 `git add/commit/push` 除非用户另行授权。

## 验收标准

1. [x] S1：`tests/panic` 在 C11 与 L2 双前端全绿（4/4）。（S1 属性用例即现编号 #4～#7；全套 C11 15/15、L2 14/14。）
2. [x] S2：`panic` 在 hosted 下打印 `panic: <msg>` 到 stderr 并以退出码 101 终止；
   用户处理器优先；freestanding 下调用处理器后终止。（`panic_default` / `custom_handler` / `xmod_handler`；
   `freestanding_handler_asm`。）
3. [x] S3：freestanding 缺处理器与 8086-rom 拒绝各有 `compile_error` 用例；FR-19 / FR-30 增补。
   （`err_freestanding_missing` / `err_8086_panic` / `err_8086_handler`。）
4. [x] `python tools/bootstrap.py --mode l2` 12 模块固定点一致。
5. [x] `python tools/verify.py --bootstrap` 全绿（`VERIFY OK`）。
6. [x] 受控文档各 +0.1 一轮；`.ai` 索引与 `docs/site/` 重建后门禁全绿。

## 实际改动 / 偏离项（完成后填写）

- **改动文件**：C11 `src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/ir.h`、`src/ir/irgen.c`、
  `src/backend/x64_ir.c`、`src/backend/backend_8086.c`；L2 `compiler/src/ast.mtm`、`parser.mtm`、
  `codegen_x64.mtm`、`main.mtm`；`tests/panic/`（`test.ps1` + 15 个 `.mtm`）；`docs/03-requirements.md`
  0.40 → 0.41、`docs/06-low-level-design.md` 0.57 → 0.58、`docs/07-traceability.md` 0.85 → 0.86、
  `docs/plan/status.md` 0.160 → 0.161；`.ai/bug-log.md`（BUG-070、BUG-071）、`.ai/handoff-practices.md`、
  `.ai/task-cards/TC-0172-*.md`、`.ai/sessions/SESSION-20261227-01.md`、`.ai/*/INDEX.md`、`docs/site/`。
  白名单内未动：`src/main.c`、`src/backend/backend_8086.h`。
- **落地与方案的差异**：
  - C11 的 unsafe / 签名校验落在 `resolve_panic_handler`（`collect_symbols` 末尾按函数符号归并后判定），
    `lower_function` 只携带属性；原型与定义分写时属性按「或」归并；
  - L2 的 8086 检查 `target8086_check_panic` 落在 `codegen_x64.mtm`、由 `main.mtm` 接线——闸门本体所在的
    `compiler/src/backend_8086.mtm` 不在白名单，未扩白名单；
  - L2 `-o` 模式下入口单元会以「定义 + 别名」登记两次，唯一性判定用 `panic_entry_is_own`
    （名字 + `m_ph_mod` 模块归属）排除自身；`m_sidx` 把模块 0 与「无模块」都编码成 `-1`，故另存 `m_ph_mod`；
  - 库单元（`is_lib == 1`）里处理器收尾会 `call ExitProcess`，`emit_unit_mod` 按需补 `EXTERN`
    （`cg.panic_trap_used`）与 `EXTERN __matum_panic_default`；
  - 终止序列按目标分流：MASM `ExitProcess(101)`、Linux `exit` 系统调用、freestanding `ud2`、
    Atalanta 静态用户程序 `sys_exit(101)`；默认输出以换行结尾（ADR-0051 未规定该细节）；
  - 设计方案第 1、2 点里与 mtmi 相关的表述在收口时按实际落地改写（原表述基于错误前提，见否决 E）。
- **提交拆分**：`src/backend/backend_8086.c` 在基线就整体不符合 `.clang-format`，而 `pre-commit` 的
  `format.py --check --staged` 是整文件检查，故该文件的基线格式化（纯格式改动）按 TC-0168 `9df1e3c` 的先例
  单独成一笔 `style(backend)` 提交，功能提交只带本卡新增的行；`src/ir/irgen.c` 两处为本卡新增行的换行格式，
  已用 `python tools/format.py` 修正。
- **红阶段证据**：首版 11 条（#1～#8、#11～#13）改前 C11 **0/11**、L2 **0/11**（属性用例报
  `unknown attribute`，`panic` 调用用例报 `call to undeclared function 'panic'`）。第 9、10、14、15 条为
  编码中补入：第 9、10 条只在 L2 侧留有红阶段实测（L2 的 `panic` 落地前同样报
  `call to undeclared function 'panic'`），在 C11 侧与第 14、15 条**未单独留红阶段记录**。
  另：#13 首版用运行器的 `asm_expect` 类型，因该类型只断言 `__T<8hex>` 符号而失败，后改为自定义检查。
- **绿阶段证据**：C11 **15/15 PASS**、L2 **14/14 PASS**；`python tools/bootstrap.py --mode l2`
  12 模块二进制固定点一致（`l2_stage2.exe == l2_stage3.exe`）；C11 全量 **746/746 PASS, 0 Failed**
  （Wall 85.9s）；L2 全量 **557/557 PASS, 0 Failed**（Wall 93.3s）；`python tools/verify.py --bootstrap`
  退出码 0，`VERIFY OK`。
- **白名单外的改动**：`.ai/handoff-practices.md` 追加 6 行排障要点（该文件头要求「每轮会话学到可复用的坑时，
  先补这里」，AGENTS §13 亦要求），特此声明。
- **未解决 / 剩余风险**：`BUG-070`（`Open`，C11 manifest 多单元包路径跨单元处理器不可见）；
  `BUG-071`（`Open`，非本卡引入：C11 驱动 `-o` 模式把汇编写在源文件旁）；跨模块重复处理器的诊断位置
  （L2 不带位置，C11 带被编译文件路径与另一模块的行号）；Linux 目标路径与 Atalanta `sys_exit(101)`
  未在本机实跑；`docs/plan/next-phase-plan.md` 的 NP-05 状态未同步（不在白名单）。
- **提示音**：`done`。

## 提示音

`done`（收口时执行 `python tools/notify.py --type done`）
