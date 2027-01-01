---
title: ABI 边界与节区控制（#[section] / #[export_name] / extern "<abi>"）
adr_id: ADR-0053
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0053：ABI 边界与节区控制

## 状态

`Accepted`（2026-12-27 用户批准：按 S1 开工；用户同日补充质询后确认决策 8 对 I-02 的解释口径——
源码级 FFI 标签与用户给的节名/导出名字符串随 IR 传递，目标寄存器/方言/默认节名仍只在后端——
「认可，按 ADR-0053 开工 TC-0177」）。对应 [plan/next-phase-plan.md](../plan/next-phase-plan.md) 的
**NP-06**（Wave 2 / B2）。由任务卡按「决策 10」的切片实施；S1 卡见
`.ai/task-cards/TC-0177-abi-export-name-and-section.md`（S1）、
`.ai/task-cards/TC-0178-abi-extern-abi-c11.md`（S2，C11）与
`.ai/task-cards/TC-0179-abi-extern-abi-l2.md`（S3，L2 同步）。S1/S2/S3 均已落地（2026-12-27），NP-06 闭环。

## 背景

1. **当前没有外部符号名、节区与调用约定的语言入口。** 顶层函数与全局变量的符号名由模块合并与后端
   mangle 规则决定（非根模块 `<模块>__<原名>`、MASM 用户函数 `matum_fn_<原名>`、重载 `__ovN`）；
   函数/全局只能落在目标默认的代码/数据/BSS 节；`extern function f(...);` 只能声明外部函数，符号原名、
   使用目标默认调用约定，且 `extern` 只能声明（`src/parser.c` 的 `parse_func_def` 对 `extern` 强制 `;`）。
2. **内核/UEFI 需要三项边界能力**（[os-language-plan.md](../plan/os-language-plan.md) B2、
   [design/next-gen-architecture.md](../design/next-gen-architecture.md) §3.3/§3.7 的语法示意）：
   - 把指定函数/全局放进链接脚本可选的节（如 `.boot`、`.init`、`.bss_boot`）；
   - 指定对外导出的符号名（如 `#[export_name("efi_main")]`、`#[export_name("isr_timer")]`）；
   - 对单个函数声明/定义显式调用约定（`extern "C"` / `"win64"` / `"sysv64"` / `"efiapi"`），
     其中 `efiapi` 是 NP-07 `--target=uefi`（ADR-0031）的前置。
3. **既有约定与实践**：`#[naked]` / `#[interrupt]` / `#[panic_handler]` / `#[linker_symbol]` /
   `#[must_use]` / `#[align(N)]` 已由两套前端的前缀属性机制落地（ADR-0049、ADR-0051 先例）；
   `docs/low-level-design.md` §3 已冻结 x86-64 两族调用约定（Windows Win64 与 Linux SysV）的
   参数/返回/聚合/i128/`String`/sret 表，但后端把「汇编方言」与「调用约定」合在同一个
   `Backend` 结构体里（`src/backend/backend.h`），`x64_ir.c` 用全局 `sysv_enabled()` 与
   `g_be->...` 判定；L2 自举前端（`compiler/src/codegen_x64.mtm`）固定发射 Win64 约定代码，
   Linux 目标靠 `convert_masm_to_linux` 与手写 shim 承接运行时。
4. **Tatum 实测（2026-12-27，`tatum/build/release/bin/tatum.exe`）**：
   - `section NAME(exec, align=16)`、`section NAME(write, alloc)`、`section NAME(nobits, write, alloc)`
     在 `--syntax=tatum` 与 `--syntax=masm`、`-f elf64` 与 `-f win64` 下均接受；
     MASM 方言可从 `.code` 切入自定义节再切回 `.code`，ELF64/COFF 产物的节名与标志正确。
   - 节名含内部点号不支持：`section .text.boot` 报 `AS153: unexpected token after section name`
     （词法器把 `.` 与 `text`、`boot` 拆开）；`section ".text.boot"` 报 `AS149`。可用形状为
     `^\.?[A-Za-z_][A-Za-z0-9_]*$`。
   - `MATUM_TOOLCHAIN=msvc` 的 ml64 回退路径不识别 Tatum 的 `section NAME(...)` 语法（默认路径用
     Tatum，ADR-0021）。
5. **需求关联**：FR-13（函数与目标调用约定）、FR-20（目标后端）、FR-24（诊断）、FR-30
   （x64-freestanding 与 OS 原语）、NFR-03（跨平台）；不变量 I-02、I-05、I-06、I-10。

## 约束

- 不引入新依赖；目标代码仍经外部汇编器/链接器（I-04、ADR-0006、ADR-0021、ADR-0041）。
- **I-02**：`src/ir/` 不得出现 MASM/GAS 文本、寄存器名、段名或 ABI 常量（`tools/check_docs.py` 扫描）。
- **I-05**：涉及语言语法/语义的切片，C11 与 L2 自举前端必须同步实现且 12 模块固定点一致；L2 写入
  全局状态/表的字节切片必须值拷贝（LLD §12）。
- **I-06**：每个特性配正/负/边用例；`compile_error` 断言诊断文案片段。
- 既有程序（不使用新语法/属性）的 `.asm` 产物逐字节不变——L2 固定点与既有套件不得回归。
- `--target=8086-rom` 对不支持项显式拒绝（ADR-0014 先例）。
- 不扩大语言类型系统：不改 `function(...)` 函数指针类型表示、不改类型布局、不放开 `extern`
  结构体按值返回（既有诊断保持）。
- 不改变裸 `extern function` 的语义与 `extern let`（ADR-0047）契约。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳）：三项能力做成独立属性/语法（`#[export_name]`、`#[section]`、`extern "<abi>"`），按 S1/S2/S3 切片 | 每项可独立验收；先解符号名/节区阻塞，再动 ABI 后端；不互相绑架 | S2/S3 需把方言与 ABI 拆成两维并补 L2 双 ABI 代码生成，工作量大 | **采纳** |
| B：用单一 `#[abi("C")]` 属性代替 `extern "C"` | 只增属性机制，不改 `extern` 语法 | 与计划/蓝图的 `extern "<abi>"` 术语不符；`extern "<abi>"` 天然同时表达「外部符号原名+C 链接」的定义/声明 | 拒绝 |
| C：把 ABI 写进函数指针类型（`extern "C" function(...)`）作为完整解 | 指针调用也安全 | 改类型系统、类型相等、IR 与双前端泛型交互；范围远超 NP-06；有真实需求再另立 ADR | 拒绝（本 ADR 用「非默认 ABI 函数禁止取址」兜底） |
| D：`#[section]` 只校验非空字符串，其余交汇编器 | 实现最快 | 错误延后到汇编期且各汇编器行为不一致；无法给源文件行列诊断；Tatum 内部点号会直接失败 | 拒绝 |
| E：显式 ABI 由编译器生成 wrapper/thunk 转成默认 ABI | 后端只做一种 ABI | 参数/栈/寄存器搬运无法用现有语言表达；thunk 命名、可见性、性能与间接调用语义都不可控 | 拒绝 |
| F：只允许声明外部非默认 ABI 函数，不允许本单元定义 | 不用做被调侧 ABI | UEFI/内核入口必须在 Matum 侧定义；跨调用约定验证会依赖本机没有的外部工具链 | 拒绝 |
| G：IR 不带约定标签，用后端侧表/AST 直连后端传 ABI | 字面满足 I-02 的「ABI 常量」措辞 | 引入平行元数据通道，破坏单向管线（I-01）与 L2 同构；标签会按符号名散落匹配 | 拒绝（见「决策 8」的 I-02 合规说明） |

## 决策

### 1. 语法与适用对象

1. **`#[section("NAME")]`、`#[export_name("SYM")]`**：参数是单个字符串字面量，须写在声明最前面
   （沿用 `#[naked]`/`#[align(N)]` 的前缀属性机制）。只允许修饰紧随其后的**顶层函数定义**或
   **顶层 `let` 全局定义**（含未初始化的全局）；`extern function` 声明、`extern let`、前向声明、
   类型/`struct`/`class`/`enum`/`trait`、模块、类方法均为非法目标，报属性目标诊断。
   同一声明重复同一属性报 `duplicate section attribute` / `duplicate export_name attribute`；
   缺参数、非字符串或空串报诊断。
2. **`extern "<abi>"`**：`extern` 后允许一个字符串字面量标签，合法值仅 `"C"`、`"win64"`、
   `"sysv64"`、`"efiapi"`（大小写敏感）；其他值报 `unknown ABI '<值>'`。
   带标签的 `extern` 函数既可只写 `;`（外部声明），也可带函数体（本单元定义）；
   裸 `extern`（无标签）维持现状，只能声明。可见性修饰位于 `extern` 之前
   （`public extern "C" function ...`），只允许顶层自由函数，不适用于类方法/泛型参数以外的形态。
3. **C 链接与公开性**：带 `#[export_name]` 或 `extern "<abi>"` 的定义默认以源函数名/指定名作为
   对外符号并总是公开导出；再写 `public`/`export` 合法且冗余，写 `private` 或 `package` 报错
   （外部链接符号不能私有）。声明（无函数体）沿用原可见性语义。
4. **`--target=8086-rom`**：`#[section]`、`#[export_name]` 与带标签的 `extern "<abi>"` 均编译期拒绝
   （flat 镜像无节与外部 ABI）。

### 2. 名称校验

| 名称 | 形状 | 上限 | 冲突/禁止 |
| --- | --- | --- | --- |
| `#[section]` 节名 | `^\.?[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z0-9_]+)*$`（TC-0180 放宽，对齐 Tatum TC-454） | 127 字节 | 不得为默认节名（字节比较）：`.text`、`.data`、`.bss`、`.rodata`、`.rdata`、`.const`；禁止连续点号 `..` 与尾随点号 `.`（非法形态报 `invalid section name`） |
| `#[export_name]` 符号、`extern "<abi>"` 定义的符号 | `^[A-Za-z_][A-Za-z0-9_]*$` | 127 字节 | 同一翻译单元（合并全部模块后）内唯一；与任何其它显式外部链接名或导出的同名冲突报 `duplicate exported symbol '<sym>'` |

- 校验在语义检查阶段完成（I-03），错误带源文件与行号；两前端诊断文案一致。
- 名称按字节原样传给汇编器；不在编译器侧做大小写折叠。

### 3. 链接名解析与模块合并

- 每个函数/全局在 IR 与后端里区分**逻辑名**（跨模块可见性、重载、别名解析使用）与**链接名**
  （实际写进汇编的符号）。链接名按优先级唯一确定：

  1. 有 `#[export_name(S)]` → `S`；
  2. 否则是带标签 `extern "<abi>"` 的**定义** → 源函数名（或全局源名）；
  3. 否则走现状：模块前缀规则（`<模块>__`）+ 方言 mangle 规则（`matum_fn_`、`__ovN`、堆钩子例外等）。

- 第 1/2 类声明在模块合并的顶层改名遍历中跳过 `<模块>__` 前缀改写（别名表仍以逻辑名建立），
  并在 `PUBLIC`/`global` 发射中按链接名导出；全局变量同样处理。跨模块调用/访问经逻辑名解析后
  用同一链接名发射；调用点、取址点与符号名解析集中到单一 helper，禁止在各后端各算一遍。
- `--entry <name>` 保持按**逻辑函数名**匹配（现状）；导出名只改变对外符号名。需要外部链接器按
  导出名找入口时，用户须自行让 `--entry`/链接脚本与导出名一致（LLD 记此规则）。
- 类方法、泛型单态化实例（`__T<hash>`）、标准库预置符号、运行时/堆钩子符号不由本机制改名。

### 4. 节区归属与发射

- 未写 `#[section]` 的函数/全局继续落在默认节（`.text`/`.code`、`.data`、`.bss`；字面量常量仍在
  默认只读节）。`#[section(S)]` 只覆盖该条声明的存放节，不改变其调用约定、可见性、初始化方式。
- 发射由后端以 Tatum 接受的 `section NAME(...)` 指令完成（与 `-f elf64` / `-f win64` 两个目标、
  `--syntax=tatum` / `--syntax=masm` 两个方言组合均已实测）：
  - 代码节：`section S(exec, alloc, align=16)`，位于其内的每个函数用既有 `PROC`/标签形态发射；
  - 已初始化数据节：`section S(write, alloc)`，符号前沿用既有对齐指令（`ALIGN`/`align`）；
  - 未初始化数据节：`section S(nobits, write, alloc)`，用既有 BSS 指令。
  - 需要回到默认节时按方言发射既有默认节指令（MASM `.code`/`.data`/`.data?`、Tatum 原生
    `section .text` 等），不改变现有节之间的相对顺序与字节内容。
- **同一编译单元内混用约束**：同一节名不得同时承载代码与数据，也不得同时承载已初始化与未初始化
  数据（报节用途冲突诊断）；保证每个自定义节的属性声明只出现一次、语义唯一。
- `#[section]` 不参与 8086-rom 发射（决策 1.4）。

### 5. 显式调用约定的语义表

| 标签 | Windows x64 目标 | Linux x86-64 目标 | 8086-rom |
| --- | --- | --- | --- |
| （裸 `extern`，无标签） | Win64（现状） | SysV（现状） | 现状（目标门禁） |
| `"C"` | Win64 | SysV | 拒绝 |
| `"win64"` | Win64 | Win64 | 拒绝 |
| `"sysv64"` | SysV | SysV | 拒绝 |
| `"efiapi"` | Win64 | Win64 | 拒绝 |

- 四种标签描述的是**调用约定**，不是宿主；`"efiapi"` 在 x86-64 上与 Microsoft x64 的整数/浮点
  参数寄存器、影子空间、栈对齐与聚合/`sret`/`i128`/`String` 规则一致（当前语言无 varargs）；
  若未来 UEFI 规范在 x86-64 上出现不同于 MS x64 的规则，另立 ADR 修订。
- 每个函数（声明或定义）与每个直接调用点携带一个标签；标签决定被调侧参数读取/返回发射与调用侧
  实参落位/栈恢复。参数分类、聚合值、`sret`、`String` 双槽、`i128` 双槽全部沿用
  `docs/low-level-design.md` §3 对应 ABI 的既有表；本 ADR 不新增分类规则、不放开
  `extern` 结构体按值返回的既有拒绝。
- `"C"` 是「目标默认 C ABI」的别名：标签本身不改符号链接规则（链接名由决策 3 与 `extern` 定义
  决定），也不因宿主不同产生不同 IR。

### 6. 调用点、被调侧与取址规则

1. **直接调用**：调用目标为该单元内定义或 `extern` 声明的函数时，按被调方的标签发射跨 ABI 调用序列
   （实参落位、影子空间、栈对齐、返回值/`sret`、栈清理均按被调 ABI）。被调函数体按自身标签发射
   序言、参数读取与返回。
2. **跨 ABI 寄存器保护**：调用方按其**自身 ABI** 拥有「被调方必须保留」的寄存器集合；若被调 ABI
   会把其中某些寄存器当作易失寄存器，调用点必须保存并在返回后恢复（典型：Win64 调用方调用
   SysV 被调方时的 `RDI`/`RSI` 与 `XMM6`–`XMM15`；SysV 调用 Win64 时由调用方预留 32 字节影子
   空间）。不得依赖被调方恰好没破坏这些寄存器。
3. **间接调用与函数指针类型**：`function(...)` 类型不携带 ABI 标签，经函数指针的调用一律按
   **目标默认 ABI** 发射（Windows Win64，Linux SysV）。
4. **非默认 ABI 取址禁止**：对显式标签与目标默认 ABI 不相同的函数使用 `address(f)`、把函数名
   当函数指针值传递/存储（含传给 `extern` 参数与全局函数指针初始化）一律编译报错，诊断指出
   该函数使用显式调用约定且目标默认 ABI 不同。与目标默认 ABI 相同的标签（如 Windows 上的
   `"C"`/`"win64"`/`"efiapi"`，Linux 上的 `"C"`/`"sysv64"`）取址合法。
   `#[export_name]` 与 `#[section]` 不影响 ABI，也不触发本限制。
5. **裸函数**：`#[naked]` 可与显式标签组合，编译器不生成序言/参数读取，调用点仍按该标签发射；
   函数体（手写汇编）须自行遵守所声明 ABI。

### 7. 类型、布局与函数指针

- 不改任何类型布局、对齐或函数指针类型表示；ABI 只影响调用序列与参数/返回落位。
- 聚合值按值参数/返回的既有能力边界（含 `extern` 结构体按值返回拒绝）保持不变；跨 ABI 调用同样
  受该边界约束。
- 需要「ABI 标注的函数指针」才能表达的回调场景不在本 ADR 范围（另立 ADR 并复审本 ADR 决策 6.4）。

### 8. IR 与后端接口形态（I-02 合规说明）

- `src/ast.h`：函数/顶层全局声明节点增加 `section_name`、`export_name`（字符串深拷贝）与函数节点的
  调用约定标签字段。
- `src/ir/ir.h`：`IrFunc` 增加 `const char *export_name`、`const char *section`、`int call_abi`；
  `IrGlobal` 增加 `const char *export_name`、`const char *section`；`IrInstr`（`IR_CALL`）增加
  `int call_abi`（仅直接调用；间接调用为默认值）。字符串在 irgen 生命周期内由程序池持有，
  释放路径一并释放。
- **调用约定标签枚举**（语义值固定，放置位置由实施卡决定并在 LLD 记录）：
  `DEFAULT`（目标默认/裸 `extern`）、`C`、`WIN64`、`SYSV64`、`EFIAPI`。后端将 `DEFAULT`/`C`
  解析为目标默认 ABI，`WIN64`/`EFIAPI` 解析为 Microsoft x64，`SYSV64` 解析为 SysV。
- **I-02 解释（本 ADR 明确记录，需随本 ADR 批准）**：上述标签是**源码级 FFI 契约**，与既有的
  `sym_plain_extern`、`is_linker_symbol`、`is_exported` 属同一类「语言层符号属性」，不是目标平台的
  寄存器名、存储类、段名、汇编文本或目标文件格式常量。`src/ir/` 仍不得出现 MASM/GAS 文本、
  寄存器名、段名或方言关键字；`tools/check_docs.py` 的 I-02 扫描规则不放宽。标签如何映射成具体
  寄存器/栈序只存在于 `src/backend/**`（以及 L2 的 `compiler/src/codegen_x64.mtm`）。
- `src/backend/backend.h`：新增**按名称发射节**的钩子（如
  `void (*emit_named_section)(CodeBuf *cb, const char *name, int kind)`，`kind` 为代码/已初始化数据/
  未初始化数据三种，平台无关枚举）；既有 `emit_*_section` 保留。链接名解析在 `x64_ir.c` 内集中为
  单一 helper（函数/全局各一），后端 mangle 回调只服务默认路径。
- **ABI 维度从方言中拆出**：`Backend` 的汇编方言部分（符号发射、节指令、mangle、`PUBLIC`/`global` 等）
  与调用约定部分（GP/XMM 寄存器表、影子空间、栈参数基址、是否 SysV 分类器等）分离成两维；
  `x64_ir.c` 按函数/调用点的 `call_abi` 选择 ABI 描述，再与方言组合发射。C11 侧两族 ABI 的现有
  发射代码（Win64 路径与 `sysv_emit_call` 等）合并到同一入口。

### 9. 跨仓与工具链边界

- **Tatum 节名内部点号（已于 2026-12-27 解除，TC-0180）**：Tatum 侧已落地 `TC-454`（含点节名决策），
  `--syntax=tatum` 与 `--syntax=masm` 现支持 `^\.?[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z0-9_]+)*$`（≤255 字节，
  禁 `..` 与尾随 `.`，不支持引号），COFF 长名经 `tatum-link` 正常链接；Matum 侧已于 `TC-0180` 放宽决策 2 校验
  并在 `tests/abi/` 补充双前端正例（`.text.boot` / `.data.ro_after_init` / `.bss.stack` / `.rodata.str1.1`）
  与非法点号负例（`..` / 尾随 `.`）。
- **`MATUM_TOOLCHAIN=msvc`**：自定义节发射使用 Tatum `section NAME(...)` 语法，ml64 不识别；
  该回退路径下使用 `#[section]` 将失败于汇编阶段。若需支持 ml64，另行评审 MASM `SEGMENT` 发射
  形式（Tatum MASM 方言当前不支持无 `AT` 的 `SEGMENT`）。
- **Linux/L2 未验证面**：Linux 宿主路径（Linux C11 与 L2 的 SysV ABI 与 GCC 互操作）在本机
  （Windows 宿主）无法运行，按 RISK-02 在 `docs/development-status.md` 未验证面登记；能运行的验证是
  本机 Windows 宿主上的 in-language 跨 ABI 调用（定义 SysV 约定被调方并由 Win64 调用方调用，
  以及 `.s`/`.asm` 形态与结果断言）。

### 10. 实施切片与验收方向

| 切片 | 内容 | 验收（可判定） |
| --- | --- | --- |
| **S1**（TC-0177） | `#[section("...")]` + `#[export_name("...")]`，C11 与 L2 双前端同步 | `tests/abi/`（或扩展 `tests/freestanding/`）：`-S` 输出断言 `section NAME(exec/write/nobits...)` 与指定导出符号/`PUBLIC`/`global`，链接运行断言；负例覆盖非法节名、默认节名、内部点号、重复属性、挂错目标、`private` 冲突、节用途混用、重复导出符号、8086-rom 拒绝（诊断文案逐字断言）；不使用新特性的既有程序 `.asm` 不变；L2 固定点 12 模块一致；`python tools/verify.py --bootstrap` 全绿 |
| **S2**（另卡） | `extern "<abi>"`：语法/语义/IR 标签、C11 方言与 ABI 拆分、跨 ABI 直接调用与寄存器保护、非默认 ABI 取址拒绝、全部诊断 | 本机 Windows：Win64 默认函数直接调用 `extern "sysv64"` 定义函数（含多参数/返回值/`i128`/聚合/`sret` 至少各一类）实跑结果；`-S` 断言寄存器与影子空间；`address()`、未知 ABI、8086 拒绝、ABI 冲突声明等负例；`extern "C"` 定义导出的符号名与 `PUBLIC`；Linux 与 GCC 互操作用例写入但按未验证面登记；既有套件零回归 |
| **S3**（另卡） | L2 自举前端同步 `extern "<abi>"`（语法、语义、双 ABI 代码生成、取址拒绝），放开 S2 中 L2 跳过用例 | `tests/abi/` 双前端全绿；S1 的 L2 证据保持；L2 12 模块固定点一致；`python tools/verify.py --bootstrap` 全绿；`status.md` 未验证面更新 |

**S2 实施记录（2026-12-27，TC-0178，C11）**：
- 语言/前端：`src/ast.h` 新增 `CallAbi` 枚举与 `ASTNode.call_abi`（`src/ast.c` 克隆同步）；`src/parser.c` 解析 `extern "<abi>"` 标签（未知报 `unknown ABI '<值>'`）、允许带标签声明/定义、`finalize_extern_abi_func` 将带标签定义置为公开导出并复用 `export_name` 源名、属性目标校验与可见性分支接受 `extern "<abi>"` 前置；`src/module.c` 跨模块克隆拷贝 `call_abi`。
- IR/语义：`IrFunc.call_abi` / `IrInstr(IR_CALL).call_abi`（`src/ir/ir.h`）；`irgen_set_target_default_abi` 由 `src/codegen.c` 按方言与 `win64_tatum` 设置；`add_function_symbol` 按有效 ABI 比较并报 `conflicting ABI for function '<name>'`；`address(fn)` 与 `cast(function(...), fn)` 两处取址点拒绝非默认 ABI；`call_sym_from_decl`/`lower_function` 传递标签。
- 后端：`src/backend/backend.h` 拆出 `BackendAbi`（`is_sysv`、参数/调用寄存器表、槽数、栈参数基址、影子空间、spill 基址），`backend.c` 导出 `backend_abi_win64`/`backend_abi_sysv`，`Backend` 只保留方言钩子与 `default_abi`（MASM→Win64、GAS→SysV、`backend_select_win64_tatum` 复制 GAS 方言设 Win64）；`x64_ir.c` 的 Win64 路径参数化为 `emit_call_win64(cx, in, abi)`、`sysv_emit_call(cx, in, abi)`、`emit_params(_sysv)` 按函数 ABI 分派；Win64→SysV 直接调用点在实参落位前 `push rdi/push rsi/sub rsp,160/movdqu [rsp+16k],xmm6..xmm15` 并在返回后逆序恢复；SysV→Win64 由 Win64 调用路径分配 32 字节影子空间；目标级宿主序列仍按目标默认；`build_externs`/`extern_needs_decl_impl` 按解析后的链接名判定已定义，避免 `#[export_name]` 定义与 `extern` 声明同名时重复 `EXTERN`；SysV 调用点浮点返回值按返回类型而非 `IRF_FLOAT` 标志写回 `xmm0`。
- `backend_8086.c`：`target8086_check_ast` 对 `call_abi != DEFAULT` 报 `'extern "<abi>"' is not supported on the 8086-rom target`（先于 `#[export_name]` 诊断）。
- 测试：`tests/abi/` 增 19 条 S2 用例（11 正例 + 8 负例；`tests/abi/linux_fixtures/` 夹具为 Linux 宿主条件执行），L2 下显式 `[SKIP]` 不计数。红阶段 C11 **24/43（19 失败）**、L2 **24/24**；绿阶段 C11 **43/43 PASS**、L2 **24/24 PASS**；`python tools/verify.py` → `VERIFY OK`（C11 全量 **797/797 PASS**）；`HelloWorld.mtm` `-S` SHA-256 改动前后一致（`F7EB4BF2…400B116`）。偏离：`extern_abi/efiapi_c_win64_defs` 的用例输入由计划笔误 `e_add(8,3)` 改为 `e_add(2,3)`（原期望 `5` 与 8+3=11 不符，仅改用例输入，期望输出与断言不变）。
- 未验证面：Windows 宿主跳过 Linux/GCC 互操作夹具；Linux 默认 SysV 路径与 SysV→Win64 反向调用未实跑；L2 同步属 S3（本切片不宣称双前端支持）。

**S3 实施记录（2026-12-27，TC-0179，L2 自举前端同步）**：
- 语言/前端：`compiler/src/ast.mtm` 增 `CallAbi` 常量函数与独立字段 `AstNode.call_abi`（与 C11 同序 `0..4`，不用 `flags` 位）；`compiler/src/parser.mtm` 在 `parse_func_or_extern` 与顶层可见性/属性路径解析 `extern "<abi>"` 标签（未知报 `unknown ABI '<值>'`）、带标签声明/定义、带标签定义置公开并复用 S1 的 `exp_off/exp_len` 源名导出（显式 `#[export_name]` 优先）、`private`/`package` 报 `extern ABI function cannot be private or package`、属性目标接受带标签定义。
- 代码生成：`compiler/src/codegen_x64.mtm` 增模块级单一配置 `g_default_abi`（`set_default_abi`/`get_default_abi`，本轮显式取 Win64——见决策 11）与 `abi_effective`/`abi_is_sysv`/`abi_is_nondefault`/`abi_tag_label`；`emit_func` 按有效 ABI 分派被调侧参数读取（Win64 分支逐句未改；SysV 分支 GP `rdi/rsi/rdx/rcx/r8/r9`、FP `xmm0..xmm7` 独立计数、`i128` 两 GP 或 16 字节对齐入栈、`String`/聚合沿用 L2「源地址 + 本地槽 `__matum_mem_copy`」约定、隐藏 sret 先占 `rdi`、方法 `self` 占下一 GP、栈参 `[rbp+16+…]`；`#[naked]` 跳过参数读取）；调用点按解析函数/声明/调用点标签分派：SysV 路径把实参先求值到函数帧临时槽（GP/FP/stack 分配、`i128` 两 GP、溢出 16 字节对齐入栈、无影子空间、sret 入 `rdi`），Win64 调用方直接调 SysV 被调方在调用前 `push rdi`/`push rsi`/`sub rsp,160`/`movdqu [rsp+16k], xmm6..xmm15` 并在返回后逆序恢复；间接调用按 `g_default_abi` 发射。`emit_fn_addr_typed` 拒绝非默认 ABI 取址；`check_unit_abi_conflicts` 对同签名声明/定义有效 ABI 不同报 `conflicting ABI for function '<name>'`；`target8086_check_panic` 对 `call_abi != DEFAULT` 先于属性检查拒绝；带标签声明在同名定义存在时不发 `EXTERN`，`resolve_func_call` 对无重载名称回退匹配对外链接名（`decl_only_sysv64`）。
- 测试：`tests/abi/test.py` 移除 S2 用例的 L2 跳过（19 条参与 L2 计数），`tests/abi/meta.json` 更新为双前端 43 条；偏离——`extern_abi/c_export_module` 断言放宽为接受 L2 单单元 `-S` 的 `EXTERN c_mod_add:PROC` 形态（与 S1 `export_name/module_prefix_bypass` 既有双前端写法一致，期望输出与其余断言不变）。红阶段 L2 **24/43（19 失败）**（旧 L2 对 `extern "..."` 报 `expected 'function'`），C11 保持 43/43；绿阶段 L2 **43/43 PASS**、C11 **43/43 PASS**、L2 全量 **605/605 PASS**；`python tools/bootstrap.py --mode l2` 12 模块二进制固定点一致（SHA-256 `4933631177E75A65680C9CB2DEB9C23548BBEEBC85E91798A2A1AF52A28DD08C`）；无标签抽样对照：7 个既有无标签 `tests/` 程序 `-S` 输出与 HEAD 版 L2 编译器逐字节一致（含 `HelloWorld.mtm` `2AB339DAD1C2B410967059D6053F37FDAB4A584E455898CE267E27FEC2A0555A`）；`python tools/verify.py --bootstrap` 退出码 0。
- 未验证面：Windows 宿主跳过 Linux/GCC 互操作夹具（L2 不宣称）；L2 Linux 目标下 `"C"`/`DEFAULT` 仍为 Win64（决策 11 已登记偏差）。

- 落地顺序 S1 → S2 → S3。S2 若需把 C11 先落地而 L2 尚未同步，新增用例必须在 L2 下显式跳过并
  在任务卡与 `docs/development-status.md` 登记为未验证面，不得宣称双前端已支持；S3 完成才算 NP-06 闭环。
- 总验收：`python tools/verify.py --bootstrap` 全绿；两个前端对同一源输出逐字节相同的确定性保持
  （固定点）；受控文档按切片各升一轮 `+0.1`；`docs/traceability.md` 的 FR-13 / FR-20 / FR-24 /
  FR-30 行补证据。

### 11. L2 自举前端的目标默认 ABI 配置（模型 C，2026-12-27 用户裁定）

- L2 自举前端当前的平台模型是「统一 Win64 约定代码生成 + `--target=linux-x64` 经
  `convert_masm_to_linux` 与 Win32 符号垫片承接运行时」，没有按目标切换默认 ABI 的代码生成路径。
  因此决策 5 语义表中的「目标默认」在 L2 上由**显式单一配置** `g_default_abi`（codegen_x64
  模块级，配 `set_default_abi`/`get_default_abi` 入口）给出；本轮明确取 Win64，发射路径不散落
  字面量判断，后续切换只改配置点。
- 明确记录的偏差：同一源码在 C11 `--target=linux-x64` 下 `"C"`/未标注解析为 SysV，在 L2
  `--target=linux-x64` 下解析为 Win64；L2 与 Linux/GCC 互操作必须显式 `"sysv64"` 且仍受 L2
  Linux 运行时形态限制，L2 对 Linux/GCC 互操作不宣称。本偏差不作为「实现细节」隐去，
  `docs/low-level-design.md` §3/§12 与 `docs/development-status.md` 未验证面同步记录。
- 后续切片（另立 ADR 获批后开卡）：L2 `--target=linux-x64` 原生 SysV 运行时与默认切换
  （`_start`、Win32 符号 shim、注入库、`convert_masm_to_linux`、L2 运行时）；完成后本节偏差
  消除并复审本 ADR。

## 理由

1. **三项能力分开切片**：符号名与节区是纯「分类与命名」能力，不动调用约定发射，能最快解掉链接脚本
   与内核入口的阻塞；显式 ABI 必须把 `Backend` 的方言与 ABI 拆成两维并补 L2 双 ABI 代码生成，
   是高风险大改，单独成卡才能逐步取证、失败可回退。
2. **`extern "<abi>"` 而不是 `#[abi]`**：C/Rust 的 `extern "C"` 同时表达两件事——外部链接（原名、
   公开）与调用约定；带函数体时就是「用指定约定定义并导出」，与 UEFI 入口 `extern "efiapi"` 的
   需求一一对应，不需要再引入第二种属性语法。裸 `extern` 保持「只能声明」不破坏既有程序。
3. **名称提前校验**：Tatum 的节名语法客观只接受单点前缀标识符；在编译器里提前报错能给出源位置，
   也避免把 Tatum 版本差异泄漏成汇编器报错。多点名是明确的后续跨仓事项（决策 9），而非静默不支持。
4. **ABI 只落在 IR 的函数/调用元数据、不进寄存器/段名**：与既有 `sym_plain_extern` 同构；后端据标签
   选 ABI 表，方言保持独立。这样 L2 前端可以按同一字段模型跟进，且 I-02 的原文约束（`src/ir/` 无方言
   文本/寄存器/段名/目标格式常量）不被突破。把 ABI 推到函数指针类型会牵动类型相等、单态化与双前端
   表示，当前没有必须先做的理由；用「非默认 ABI 禁止取址」在 S1 保证不会静默错编。
5. **跨 ABI 调用点的寄存器保护是正确性要求而非优化**：两族 ABI 的保留寄存器集合不同
   （Win64 保留 `RDI`/`RSI`/`XMM6`–`XMM15`，SysV 不保留），不保存就会在混合调用后破坏调用方局部值；
   影子空间方向也不同。把它写进决策 6.2，测试才能以实跑数值而非指令形态判定。
6. 结论可证伪：若按 S1/S2/S3 落地后仍有任何场景下合法程序因 ABI 混淆得到错误数值、或 `-S` 中出现与
   决策 4/5 不符的节指令/调用序列，或既有程序输出变化，本 ADR 即未达成。

## 后果

- **正面**：内核/引导可用 `#[section]` 把函数与数据放入链接脚本节，用 `#[export_name]` 精确命名导出符号；
  UEFI 入口与跨 ABI 互操作（`efiapi`/`sysv64`/`win64`）有语言级入口；`extern` 声明的调用约定显式化为
  可检查契约；ABI 与方言拆分后两端代码生成路径统一，为后续 NP-07 铺路。
- **负面**：`#[section]` 依赖 Tatum 的 `section NAME(...)` 语法，`MATUM_TOOLCHAIN=msvc`（ml64）路径不可用；
  节名暂不支持内部点号（`.text.boot` 等），需等 Tatum 支持；显式 ABI 使测试与验证矩阵扩大（两方言 ×
  两 ABI × 两前端），S2/S3 工作量显著且 L2 双 ABI 代码生成是主要成本；非默认 ABI 函数不能取址，
  相关回调需求需等函数指针类型携带 ABI 的后续 ADR；Linux 与外部 C 互操作用例在本机无法运行，属未验证面。
- **负面**：I-02 的解释被本 ADR 明确为「源码级 FFI 标签可进入 IR」，与原文「ABI 常量」的字面理解有偏差；
  若审批不认可该解释，S2/S3 需退回旁路方案 G 或修订宪章条款。
- **中性 / 后续义务**：`docs/low-level-design.md` 补节区/导出名/ABI 标签契约与诊断清单；
  `docs/traceability.md` 更新 FR-13 / FR-20 / FR-24 / FR-30 行；`docs/development-status.md` 登记未验证面；
  向 `tatum/.ai/inbox/` 发多点节名交接单；S2/S3 开卡；NP-07（ADR-0031）在 S2 后开卡。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 管线仍为 lexer → parser → module → irgen → backend → platform；ABI 标签随 IR 传递，不由后端反查 AST |
| I-02 | 是（解释性澄清） | 源码 FFI 调用约定标签进入 `IrFunc`/`IR_CALL` 元数据；`src/ir/` 仍无寄存器名、汇编方言文本、段名与目标格式常量，扫描规则不变（决策 8） |
| I-03 | 否 | 名称校验、ABI 合法性、冲突与取址限制都在语义阶段一次完成；后端只按标签发射 |
| I-04 | 否 | 目标仍由外部汇编器/链接器产出（自定义节经 Tatum `section` 指令） |
| I-05 | 是 | 双前端同步与 L2 固定点为验收门槛（S1/S2/S3 切片；未同步前显式跳过并登记） |
| I-06 | 是 | 每项能力配正/负/边用例，`compile_error` 断言诊断文案（决策 10） |
| I-07 | 是 | 文档须与实现同步：LLD §3/§7、追踪矩阵、`status.md` 未验证面（本轮只立 ADR，随切片更新） |
| I-08 | 是 | 本 ADR 与相关受控文档按切片 `+0.1` 升版 |
| I-09 | 否 | 不改生成物为事实源 |
| I-10 | 是 | 本 ADR 即 L2/L3 变更的授权记录；实施须待本 ADR `Accepted` 与任务卡 `Confirmed` |
| I-11 | 是 | FR-13 / FR-20 / FR-24 / FR-30 与测试证据在切片中补入 `traceability.md` |
| I-12 | 否 | 平台相关发射仍只在 `src/backend/**`、`src/platform/**` 与 `compiler/src/codegen_*.mtm` |

## 复审触发条件

- 需要「ABI 标注的函数指针类型」或通过函数指针调用非默认 ABI 函数（本 ADR 决策 6.3/6.4 的边界）时。
- Tatum 支持节名内部点号后（放宽决策 2 校验并补用例）。
- `MATUM_TOOLCHAIN=msvc` 需要支持自定义节时（重审决策 4/9 的发射语法）。
- 新增 x86-64 之外的 x64 目标或 UEFI 规范与 MS x64 调用约定出现差异时（重审决策 5）。
- 同一前端连续两次 `verify.py --bootstrap` 出现固定点或 ABI 相关失败时。

## 关联

- 需求：FR-13、FR-20、FR-24、FR-26、FR-30、NFR-03
- 计划：`docs/plan/next-phase-plan.md` NP-06（Wave 2 / B2）、`docs/plan/os-language-plan.md` B2、NP-07 / ADR-0031
- ADR：ADR-0005（模块 mangling）、ADR-0006（外部汇编器/链接器）、ADR-0014（8086-rom）、ADR-0021（Win64 去 CRT/Tatum）、ADR-0022 / ADR-0040（freestanding 与 Linux SysV）、ADR-0026（函数指针）、ADR-0047（`extern let`）、ADR-0049（布局属性）、ADR-0051（`#[panic_handler]` 属性先例）
- 设计/契约：`docs/low-level-design.md` §3（调用约定表）、§7（CLI 与符号契约）、§6（诊断）
- 追踪矩阵：`docs/traceability.md` FR-13 / FR-20 / FR-24 / FR-30 行
- 任务卡：S1 = `TC-0177`（已落地，2026-12-27，`tests/abi/` 双前端 24/24 PASS，L2 12 模块固定点一致，`verify.py --bootstrap` 全绿）；S2 = `TC-0178`（已落地 C11，2026-12-27，`tests/abi/` C11 43/43、L2 24/24 且 S2 用例显式跳过，`verify.py` 797/797；Linux 互操作夹具与 L2 同步待验）；S3 = `TC-0179`（已落地，2026-12-27，`tests/abi/` 双前端 43/43、L2 全量 605/605，L2 12 模块固定点一致，`verify.py --bootstrap` 全绿；决策 11 登记 L2 默认 ABI=Win64 偏差，Linux 原生 SysV 另立切片）
