---
title: Matum 需求规格
doc_id: REQ
version: 0.48
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: true
---

# 需求规格

## 1. 背景与问题

Matum 最初是为了回答一个问题：**一门语言能不能小到一个人能读完、同时又大到能编译自己？** 现有的系统语言要么把语义留在"实现相关"里（整数宽度、溢出、字符串表示），要么大到必须先有成熟工具链才能自举（本身需要编译器/构建系统支持）。

Matum 的取舍是：语义全部写死、编译链路全部自己走、只借外部汇编器与链接器落地。因此需求集中在**语言行为可判定**与**编译链路可验证**两件事上；性能、生态、工具链完备性不在当前范围（非目标见 `01-charter.md` §3.2）。

## 2. 角色与场景

| 角色 | 特征 | 关键约束 |
| --- | --- | --- |
| 语言使用者 | 手写 `.mtm` 程序，多为底层/教学代码 | 类型宽度明确、诊断可定位、无隐藏运行时 |
| 编译器维护者 | 改前端、加后端、修降级逻辑 | 分层清晰、改动可局部验证、固定点不破 |
| 自举维护者 | 维护 `matumc.mtm` 与 C 前端的一致性 | 差异可枚举、固定点可复现 |
| 测试/审计 | 加用例、核文档 | 用例可声明式登记、报告可读、门禁可自动跑 |

| ID | 场景 | 角色 | 触发 → 结果 | 关联 FR |
| --- | --- | --- | --- | --- |
| UC-01 | 写一个 Hello World 并编译运行 | 使用者 | `matumc hello.mtm -o hello.exe` → 输出 `Hello, World!` | FR-01, FR-13, FR-21, FR-26 |
| UC-02 | 用定宽整数实现位运算与回绕 | 使用者 | 声明 `u8`/`i64` 并按宽度回绕 → 输出符合语义 | FR-05, FR-07 |
| UC-03 | 用指针与数组实现字节缓冲 | 使用者 | `pointer(byte)` + `address`/`dereference` → 读写正确 | FR-08, FR-09, FR-19 |
| UC-04 | 把程序拆成多个文件模块 | 使用者 | `module`/`import ... as` → 符号隔离、别名访问 | FR-17, FR-18 |
| UC-05 | 修改降级逻辑并确认没破坏语言行为 | 维护者 | 改 `irgen.c` → 全量套件 + 固定点复验 | FR-23, NFR-01 |
| UC-06 | 定位一个编译错误 | 使用者 | 非法字面量 → stderr 给文件名、行号与原因，退出码非 0 | FR-02, FR-24 |
| UC-07 | 以 Package 为单位组织并复用多模块工程（**目标态，未实现**） | 使用者 | `matum.toml` 声明依赖 → 解析 `matum.lock` → 按 Package 身份隔离同名 Namespace → 导入 Module 公共接口 | FR-29 |

## 3. 功能需求（FR）

优先级：`M` = 必须有（当前已实现且被测试覆盖）、`S` = 应该有、`C` = 可以有。**状态列不在此维护**，以 `07-traceability.md` 为准。

| ID | 需求 | 优先级 | 验收标准 | 关联 |
| --- | --- | --- | --- | --- |
| FR-01 | 词法分析：关键字、标识符、运算符、分隔符、`//` 注释与空白跳过 | M | 每个关键字与运算符至少被一个套件用例覆盖；注释与空行不影响 AST。`::` token 专用于限定名、`.` 专用于成员访问（ADR-0017，已实现；旧 `m.add` 写法升为 error） | I-01 |
| FR-02 | 整数字面量：十进制 / `0x` / `0o` / `0b`，`_` 分隔符，超出 32 位按 `i64`，超出 `i64` 报错 | M | `basics/test_literals`、`basics/test_octal_separators`、`basics/test_literal_contexts` 通过；非法分隔/八进制/前缀负号各有 `compile_error` 用例断言诊断片段 | ADR-0003 |
| FR-03 | 字符串字面量与转义：`\n \t \r \" \\ \uXXXX \UXXXXXXXX` 与直接 UTF-8 | M | `strings/test_string`、`strings/test_unicode` 通过；`--tokens` 对控制字符转义输出可读 | ADR-0008 |
| FR-04 | 表达式与优先级：`\|\|`、`&&`、比较、加减、乘除取模、一元负号；`&&`/`\|\|` 短路 | M | 优先级与结合性用例通过；短路路径不执行右操作数（副作用用例可观测） | I-03 |
| FR-05 | 定宽整数语义：`i8`–`i64`、`u8`–`u64`、`usize`/`isize`；窄类型提升到 `i32`；64 位优先；无符号优先；按宽度回绕；移位规则 | M | `datatypes/test_i8`…`test_u64`、`test_narrow_signed`、`test_unsigned_ops`、`test_usize_isize`、`test_i64_wide` 通过 | ADR-0003 |
| FR-06 | 浮点语义：`f32`/`f64`、字面量宽度推断、隐式转换位置、IEEE 754 NaN 比较语义、打印格式 | M | `datatypes/test_f32`、`test_f64`、`test_float_conversion`、`test_float_print`、`test_float_print_special`、`test_float_nan_compare` 通过 | ADR-0003 |
| FR-07 | 显式转换：`to_i8`…`to_u64`、`to_usize`/`to_isize`、`to_int`/`to_byte`/`to_char`、`to_number`；`cast(T, x)` 用于指针 | M | 截断与符号扩展用例（`to_i8(300)==44`、`to_u8(-1)==255`）通过；浮点转整数向零取整 | ADR-0003 |
| FR-08 | 指针 `pointer(T)`：`address`/`dereference`、指针算术按元素大小缩放、同类型相减得 `isize`、`null`、`pointer(C)` 上的 `.field`/`.method()` 自动解引用 | M | `arrays/test_pointer` 通过；指针与整数比较只允许 `==`/`!=` | ADR-0003 |
| FR-09 | 固定长度数组：声明、下标读写、数组形参 `T[]`、数组表达式退化为首元素指针 | M | `arrays/test_arrays`、`class/test_class_struct_field` 通过；越界不做运行期检查（已知边界） | I-02 |
| FR-10 | `struct`：值类型、字段访问、按值传参与按值返回（sret） | M | `datatypes/test_struct`、`test_struct_by_value`、`test_struct_by_value_spill`、`class/test_class_struct_by_value` 通过；`test_struct_by_value_err` 断言非法形态 | ADR-0003 |
| FR-11 | `class`：方法、`init` 构造、单继承与多级继承、方法覆盖、`self` 派发、`new`/`delete`；freestanding 下 `new`/`delete` 经未 mangled `malloc`/`free` 保留符号接线，未提供分配器报 `compile_error`（ADR-0027） | M | `class/` 下 12 个正例与 4 个 `compile_error` 用例通过；`tests/freestanding/` 堆钩子 3 条（`heap_hook_unmangled_symbols` 正例 + `heap_hook_missing_malloc`/`heap_hook_missing_free` 负例）通过 | ADR-0003、ADR-0027 |
| FR-12 | `enum`：显式赋值、未赋值递增、`Color.RED` 访问、`to_number` 转整数 | M | `datatypes/test_enum_to_number` 通过；枚举值按 4 字节有符号整数 | ADR-0003 |
| FR-13 | 函数：定义、调用、重载解析与歧义诊断；调用约定按目标平台区分（Windows 使用既有 x64 约定，Linux 使用 SysV AMD64 的 GP/SSE 寄存器、栈参数与聚合值分类）；受限函数指针 `function(T1,...): R`、`address(fn)` 取址与 `fp(args)` 间接调用（ADR-0026） | M | `functions/` 覆盖语言调用；`tests/freestanding/test_linux.py` 通过 GCC C 调用方验证 SysV 聚合参数/返回、栈回退与字符串；`extern` struct 按值返回仍由 IR 前端拒绝 | ADR-0007、ADR-0026、ADR-0040 |
| FR-14 | 控制流与局部确定性清理：`if`/`else`、`while`、`break`、`continue`、`return`、`defer`（LIFO）、`errdefer`（仅 `Result` 返回函数，与 `defer` 共享 LIFO 栈，`Ok` 路径零开销跳过，`?`/`Err`/动态 `Err` 返回执行）、局部变量确定性初始化检查（标量严格两态格 + M1 聚合/数组过渡兼容边界）及 `linear` 线性资源（`linear struct`/`enum`/`type`、聚合传染性与禁存全局变量、三态 `Uninit`/`Init`/`Consumed` 消费检查、`defer`/`errdefer` 消费终点联动、`unsafe` 零指令原语 `linear_into_raw`/`linear_from_raw`） | M | `control_flow/test_control_flow`、`defer/`、`definite_init/`（6 用例：分支/`match`/聚合过渡正例与未初始化读取/部分分支/循环保守/`borrow`/未写聚合整体读 `compile_error`）、`errdefer/`（C11 5 / L2 6 用例：`Ok` 跳过、`Err`/`?`/动态 `return res;` 共享 LIFO 正例与非 `Result`/块内 `return`/`?`/`break`/8086-rom 拒绝 `compile_error`）、`linear/`（11 用例：`linear_basic` 正例与 10 条 `compile_error` 负例，覆盖传染性、全局禁止、泄漏、use-after-move、覆盖赋值、分支不一致、循环消费、`defer` 重复消费、`unsafe` 边界拒绝）通过，双前端诊断文案逐字一致 | I-03、ADR-0058、ADR-0059 |
| FR-15 | 内联汇编 `asm { ... }`：词法阶段按花括号深度捕获原文，发射阶段按 tatum 汇编语法子集解析并按目标方言渲染（ADR-0013）；子集外的写法报错，不退回透传 | M | `asm/test_inline_asm` 与 `asm/test_inline_asm_features`（标签/跳转/`lock`/索引寻址/符号+位移/语句分隔）通过；缺 `{`、未闭合 `}` 与 6 条子集拒绝路径（`ptr`、`;` 注释、伪指令、宽度歧义、未闭合块注释、符号与寄存器混用）各有 `compile_error` 用例，断言带 `文件名:行:` | I-04 |
| FR-16 | 全局变量：已初始化进 `.data`，未初始化 / 数组 / String 进 BSS | M | `datatypes/test_global_typed` 通过；`--ir` 可观察全局声明 | ADR-0007 |
| FR-17 | 模块系统：`module name;`、`import "path" [as alias];`、`export`；合并时顶层符号改名 `<模块>__<原名>`；私有符号跨模块访问报错 | M | `modules/` 13 个用例通过（含循环导入、重复模块名、别名冲突、私有访问） | ADR-0005 |
| FR-18 | 库搜索路径：`-L`/`--lib-path` > `MATUM_LIB_PATH` > `--config` > 内置默认；`;`（Windows）/`:`（POSIX）分隔 | M | `libpath/` 5 个用例通过；缺失库给出可读诊断 | ADR-0005 |
| FR-19 | 预置与系统库：`stdio`（`print`/`println`/`putchar`/`getchar`）、`memory`（`alloc`/`dealloc`/`realloc`/视图类型）、`buffer`（`ByteBuffer`/`StrBuf`/`Vec`）、`fileio`、`jsonc`；不可恢复错误入口 `panic(msg: String)`（ADR-0051）：编译器内建而非库函数，hosted 目标未提供处理器时向 stderr 打印 `panic: <msg>` 并以退出码 101 终止，用户 `#[panic_handler]` 优先于默认行为 | M | `io/`、`memory/`、`arrays/test_bytebuffer`、`jsonc/` 共 19 个用例通过；`panic/` 覆盖 hosted 默认行为（stderr 文案与退出码 101）、用户处理器优先与跨模块处理器（C11 与 L2 双前端） | ADR-0051 |
| FR-20 | 目标后端：Windows x64 使用 MASM/COFF64 与既有调用约定；Linux x86-64 C11 前端使用 Tatum 原生 `#` 方言，普通目标生成 Linux 可执行文件，`x64-freestanding` 生成 ELF64 relocatable object 并遵守 SysV AMD64 ABI。Linux ABI 覆盖标量、浮点、String 与至多 16 字节可分类聚合值；较大/不可分类聚合值按内存传递，extern struct 按值返回仍不支持。macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受：Tatum `macho64` + Darwin 运行时），按 `plan/macos-hosted-target-plan.md` 的 `MAC` 切片实施中，未落地前不宣称可用 | M | Windows MASM 回归；`tests/freestanding/test_linux.py` 验证 Linux 普通目标、无宿主胶水 ELF64、确定性及 GCC C 调用方/被调方互操作；macOS 验收随 `MAC` 切片补齐（当前未实现） | ADR-0007、ADR-0040、ADR-0054 |
| FR-21 | 平台抽象：汇编+链接、默认产物名、源文件后缀、路径列表分隔符、`stdio` 与 `std.sys` 平台实现文件选择；OS 原语统一经平台无关 `std.sys` 面访问，文本统一 UTF-8、Windows 边界严格 `UTF-8 ↔ UTF-16LE`（ADR-0055，Accepted 2026-12-29，按切片实施；未落地前旧 Win32 垫片仍为现状） | M | 全部用例经 `platform_assemble_link` 产出可执行文件；`-S` 只产汇编不调用链接；`std.sys` 平台探针随切片补齐（S1（上）已实施：`tests/std_sys/` 6 夹具 C11/L2 双前端 + `compiler_pkg` 4 条 `__syscall6` 拒绝探针，TC-0211；S1 剩余域与 S2–S4 未实施） | ADR-0006、ADR-0055 |
| FR-22 | 调试输出：`--tokens`、`--ast`、`--ir`，只输出输入文件产生的函数与全局变量 | M | 三者可同时启用且互不干扰；测试运行器据此生成三份中间表示快照 | FR-25 |
| FR-23 | 自举与固定点：Windows 与 Linux 自举前端可由前一阶段编译；相邻阶段汇编/目标固定点一致；自举前端对非法字面量的诊断与 C 前端一致 | M | Windows 由根 `bootstrap.ps1` 比对 `stage1.asm` / `stage2.asm` 的 SHA256；Linux 由 `bootstrap.sh` 验证 L1/L2 固定点，默认 Tatum 原生语法并保留 NASM 兼容路径；`bootstrap/` 套件覆盖 stage1 夹具断言与错误诊断用例 | ADR-0004、ADR-0041 |
| FR-24 | 诊断：编译失败写 stderr，含文件、行号与原因；退出码非 0；成功时退出码 0 | M | 所有 `compile_error` 用例断言 stderr 片段；`--help` 退出码 0 | P-05 |
| FR-25 | 测试框架与报告：套件自动发现、`meta.json` 中英文名与排序、`results.json` + `report.html`（含 Token/AST/IR 折叠区） | M | `.\test.ps1` 一条命令跑全部套件并产出报告；失败时退出码非 0 | ADR-0009 |
| FR-26 | 命令行接口：`-o`、`-c`、`-S`、`-L/--lib-path`、`--config`、`--verbose`、`--help` | M | 每个选项至少被一个用例或脚本覆盖；`--help` 文案与实现一致 | — |
| FR-27 | 规模上限：符号表、字面量池、结构体/枚举注册表按需扩容，无固定条目上限；扩容失败显式终止 | M | `limits/test_many_symbols`、`limits/test_many_literals` 通过；自举前端的固定数组限制在 `05-high-level-design.md` §3 登记 | I-07 |
| FR-28 | 16 位 8086 实模式目标（`--target=8086-rom`）：整数子集发射为 16 位汇编，经外部 NASM `-f bin` 产出 flat ROM（无链接步骤）；`f32/f64`、`String`、`new`/`delete` 与 `function` 类型/间接调用在该目标上显式拒绝；堆钩子契约（ADR-0027）不新增 16 位分配器 | S | S1 探针：可启动 ROM 在 Bochs 里留下可比对证据；不支持特性有 `compile_error` 用例，不静默降级；`functions/err_fp_8086` 断言双前端都报错；8086-rom 维持 `new`/`delete`/`String` 显式拒绝 | ADR-0014、ADR-0026、ADR-0027 |
| FR-29 | 四层代码组织模型（Package / Module / Namespace / Symbol） | C | **当前状态：已实现（T-16 ①–⑤ 切片全部落地，2026-12-30 收口）**：Package 分发与依赖（`TC-0029`～`0036`、`TC-0136`～`0139`、`TC-0141`、`TC-0235`，CLI 归 C11 驱动层）、Module 多源文件/DAG/三层可见性（`TC-0042`/`0043`）、Namespace 分隔符与逻辑层（`TC-0024`～`0028`、`TC-0044`）、三层标准库与分层门禁（`TC-0132`～`0134`）、双前端固定点复验均已交付（`BUG-043` 已于 2026-12-24 随 `TC-0135` 修复） | ADR-0016 |
| FR-30 | x64 裸机目标（`--target=x64-freestanding`、`--no-runtime`、`--entry <sym>`）与 OS 原语（`#[naked]`、`#[interrupt]`、系统指令内联汇编、volatile 读写内建 `volatile_read`/`volatile_write`、原子操作与内存屏障内建 `atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`）：不注入宿主运行时胶水；分层裁剪按 ADR-0030 决策 5 只允许 `core`/`alloc`，声明 `std` / `std.*` 的模块显式拒绝；Windows 产出 COFF64，Linux C11 产出 ELF64，均可与外部引导器链接；ADR-0044 增加显式 Win64 COFF 与 Atalanta 静态用户代码，KEX 链接依赖 Tatum 支持；`panic` 内建与 `#[panic_handler]`（ADR-0051）：freestanding 程序使用 `panic` 时必须提供恰好一个 `unsafe function <name>(msg: String): void` 处理器，缺失与重复均报编译期诊断，处理器返回点与调用点由编译器追加终止序列（freestanding 为 `ud2`），8086-rom 显式拒绝 `panic` 与 `#[panic_handler]` | S | `tests/freestanding/` 覆盖 Windows COFF64 与 Linux ELF64 目标生成、宿主胶水边界及 GCC C ABI 互操作；TC-0134 补 `core`/`alloc` 正例与 8 条越层 `compile_error` 负例（断言 `std layer module` 诊断与文件行号，双前端一致）；`tests/x64_os/` 与 `tests/os_primitives/` 覆盖既有 Windows/L2 裸机能力；`panic/` 覆盖 freestanding 缺处理器与重复处理器的 `compile_error` 负例、有处理器时的终止序列汇编断言，以及 8086-rom 对 `panic` / `#[panic_handler]` 的拒绝（双前端） | ADR-0022、ADR-0023、ADR-0024、ADR-0025、ADR-0030、ADR-0040、ADR-0051 |
| FR-31 | 单态化泛型：`type` 参数化类型别名（`type Vec[T] = struct { ... }`）与泛型函数（`function id[T](x: T): T`）；类型实参用方括号（`Vec[i32]`）仅限类型位置，值位置无 turbofish（实参推断或局部标注）；`irgen` 阶段单态化展开，实例符号 `__T<hash>`（类型实参规范串 FNV-1a 32 位、8 位小写十六进制），确定性、无 RTTI、零运行期分配 | M | `tests/generics/` 正例（`Vec[i32]` 与 `Vec[u8]` 各自实例、泛型函数实参推断与显式标注、跨模块实例符号确定性）与 `compile_error` 负例（类型实参不匹配、实参无法推断、turbofish 位置非法）；C11 与 L2 双前端一致，根 `bootstrap.ps1` 固定点复验 | ADR-0028 |
| FR-32 | 引用类型 `ref(T)`（只读，不可写透）与 `mut ref(T)`（可变，可写透），及只读原始指针 `pointer(immut T)`（可空、可算术、不可写透），与可变原始指针 `pointer(T)` 并存（对齐 Rust `&T`/`&mut T`/`*const T`/`*mut T`）；通用 `const` 限定符（不可重赋值绑定，`const i32`、`const pointer(T)`、`const pointer(immut T)`、`const String` 均允许），与 `immut`（pointee 只读）正交。类型检查：`ref(T)` 与 `pointer(immut T)` 禁止写透、`mut ref(T)` 与 `pointer(T)` 允许写透、`const` 绑定重赋值报错；cast 纪律：`pointer(T)` → `pointer(immut T)` 免费宽化、反向需显式 `cast`；冲突/重复形式编译报错。引用创建：内建 `borrow(x)` → `ref(T)`、`borrow_mut(x)` → `mut ref(T)`（支持局部变量、数组元素、结构体字段路径，安全操作，要求左值，`borrow_mut` 要求非 `const` 绑定）；解引用：显式 `dereference(r)`，作用于 `ref(T)`/`mut ref(T)` 为安全操作，作用于 `pointer(...)` 仍须 `unsafe`；重绑定：默认可重赋值，`const` 禁止。M3a（B1/G1/G2）：禁止将引用存入 `struct` 字段或全局变量；裸可变全局变量访问限 `unsafe`。M3b（XOR/R1/字段拆分/`linear` 冻结）：函数内精简版 Polonius CFG/loan 数据流、同结构体非重叠字段拆分借用（`s.a` vs `s.b`）、活跃借用期间禁止消费 `linear` 变量、调用实参重叠别名检查、R1 返回引用须有引用形参与调用点借用传递 | S | **当前状态：已交付（TC-0107/TC-0108 + TC-0181 C4 局部逃逸 + TC-0264 M3a + TC-0265 M3b-1 + TC-0266 M3b-2）**。验收：`tests/refs/`（含 C4 局部逃逸与参数/全局借用返回）、`tests/borrow_b1_g2/`（B1/G1/G2 正负例）、`tests/borrow_xor/`（Polonius 顺序/先查再改/条件返回分支、非重叠字段拆分、R1 返回借用绑定与调用点传递、实参别名、`linear` 冻结、`unsafe` 原始指针正负例）双前端通过且诊断文案逐字一致 | ADR-0033、ADR-0060 |
| FR-33 | 显式分配器契约（**部分实现**，v1 第一/第二/第三刀已落地）：新增 `trait` 关键字声明分配器签名族（`alloc_raw(size, align)` 返回 `Result`；`free_raw(slice, align)` 为 Sized Free；实现类型显式传入，不用全局可变状态）；v1 仅静态单态化分派，在 `irgen` 展开为具体实例，无虚表/RTTI/运行期间接调用；动态擦除（`ptr + vtable`）不在 v1，须先复审 ADR-0028 并新开 ADR；方法返回参数化 `Result(T,E)`（ADR-0028 决策 2 的 `struct` 形式）；`alloc` 层容器带显式 `Allocator` 参数，`core` 层保持无堆，纯用户态 `Arena` 为首个参考实现（Buddy/SLUB/TLSF 归 atalanta 仓，不在本仓）；未显式传分配器而调用需分配的 `alloc` 层 API 报 `compile_error`；8086-rom 维持 FR-28 拒绝，不提供 16 位分配器；语法沿用圆括号骨架，不引入尖括号/`ptr`/`p.*`/`[]T`/`using allocator` | C | **当前状态：部分实现（v1 第一/第二/第三刀，ADR-0035 / TC-0116、TC-0122、TC-0125）**：已落地 `trait` 声明（`trait Name { function m(...): R; }`，首参隐含实现类型，不带 `Self`）、泛型函数类型参数 `A: TraitName` 约束标注、`irgen` 签名族注册与单态化一致性静态校验（缺实现或签名不匹配报 `does not implement trait '<Trait>'`；重复 trait 名报 `duplicate trait '<Name>'`），分派静态展开为具体实现的直接 `call`（实例符号沿用 `__T<hash>`；无虚表/`call.indirect`）；第三刀落地 `alloc` 层标准库模块 `src/lib/alloc.mtm`（`module alloc;`，导出 `Result(T,E)` 参数化别名、`Allocator` trait、纯用户态 `Arena`/`ArenaState` 参考实现与显式分配器容器 `VecCore` 及 `vec_init`/`vec_push`/`vec_deinit`，操作函数显式携带分配器参数；容器名 `VecCore` 规避 prelude 无模块声明 `class Vec` 的全局结构体注册表同名覆盖），未显式传入分配器却调用需分配的 `alloc` 层泛型 API 报 `compile_error`（`cannot infer type arguments for generic function`）；C11 与 L2 双前端一致，`tests/allocator/` 14 条（6 正例 + 8 `compile_error` 负例，含 `alloc_raw` + `free_raw`/Sized Free 完整签名族校验、纯用户态 `Arena` 参考实现、`import "alloc"` + `VecCore` 完整生命周期正例与缺分配器参数负例）通过，根 `bootstrap.ps1 -Mode l2` 固定点 12 模块 SHA256 一致。**未实现**：`Result(T,E)` 推广（跨模块 trait 实现缺口 BUG-031 已修复；导出泛型跨模块实例化缺口 BUG-032 第一例已由 TC-0124 修复，第二例跨模块结构体按值返回 sret 已由 TC-0123 修复）；动态擦除不在 v1（须先复审 ADR-0028）。剩余验收按上列未实现项分切片补齐 | ADR-0034、ADR-0035、ADR-0036 |
| FR-34 | 错误处理与 `Result(T,E)` 推广（**目标态**，ADR-0036）：扩展 `enum` 支持带负载变体（判别联合，`enum Result(T,E) { Ok(T), Err(E) }`，判别位 + 变体 payload）；`Result(T,E)` 归 `core` 层（ADR-0030，从 `alloc.mtm` struct 别名迁出）；新增 `match` 关键字做变体解构（穷尽性检查）；新增后缀 `?` 运算符做错误传播（`Ok` 取 payload、`Err` 按 `defer` LIFO 早退返回，零成本降级为条件分支，无 unwinding）；错误码枚举化并全库迁移（`alloc`/`memory`/`buffer` 的错误返回从 `i32`/null 迁到 `Result(T, Error)`）；tagless enum（FR-12）语义不变，带负载为扩展；不引入闭包/组合子（ADR-0026）、不引入动态擦除（ADR-0028） | C | **当前状态：部分实现（ADR-0036 已 Accepted；S1 带负载枚举已由 ADR-0037 / TC-0126 在 C11 与 L2 双前端落地；S2 `match` 已由 ADR-0038 / TC-0127 在 C11 与 L2 双前端落地；S3 `?` 错误传播已由 ADR-0039 / TC-0128 在 C11 与 L2 双前端落地并通过固定点与套件验证；S4 已落 `core.Result(T,E)`、`core.AllocError`、`core.StringError`，`alloc.mtm` 与 UTF-8 `Result(usize,StringError)` 新 API 已接线，旧 struct/int API 兼容保留）**。验收按切片：S1 带负载枚举判别位布局（纯语言能力，正例 + 判别位/布局断言；`Result` 迁 `core` 并入 S4）；S2 `match` 变体解构与穷尽性（ADR-0038：变体模式、可选标量负载绑定、`_` 通配、穷尽性检查；正例 + 10 条 `compile_error`）；S3 `?` 传播与 `defer` LIFO（ADR-0039：3 正例 + 5 `compile_error`，双前端 `generics 38/38`、`datatypes 36/36`，固定点 12 模块一致）；S4 `Result(T,E)` 迁 `core` + 错误码枚举化 + 全库迁移（存量用例迁移 + 固定点复验）；每个切片 C11 与 L2 双前端一致 + 根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致 | ADR-0036、ADR-0037、ADR-0038、ADR-0039、ADR-0030、ADR-0028、ADR-0026 |
| FR-35 | 外部数据符号声明 `extern let [immut] name: Type;` 与 `#[linker_symbol]`（ADR-0047）：仅允许顶层、必须显式 `: type` 且禁止初始化表达式；不占本单元存储、不改名、不受模块前缀影响，允许同类型同修饰重复声明幂等去重、类型或修饰不一致或与定义性 `let` 同名冲突报错；读写与经其 `volatile`/`atomic` 访问须在 `unsafe` 块或 `unsafe function` 内，`address()` 取址亦限 `unsafe`；S2（`immut`）静态禁止写入（含经 `address()` 别名写透），S2（`#[linker_symbol]`）静态禁止直接读写符号值、只允许 `address()`；IR 以平台无关 `IRGlobal.is_extern`/`is_readonly`/`is_linker_symbol` 传递，后端按需发射 `EXTERN`/`extern`（仅实际引用符号），Windows MASM 按宽度 `BYTE/WORD/DWORD/QWORD`（聚合用 `BYTE`），Linux/Atalanta 走 RIP-relative，8086-rom 显式拒绝；v1（TC-0162）S1 与 S4 合并为 C11+L2 同卡双前端落地，S2 已由 TC-0168 双前端落地；S3 `weak`/TLS/PIC 与 UEFI 目标留后续切片 | S | **已交付（ADR-0047 Accepted，TC-0162 S1+S4、TC-0168 S2 均已完成 C11+L2 双前端实现）**。验收：`extern let` 跨 C/汇编/链接脚本符号读写与 `address()` 正例、`extern let immut` 只读读取与 `#[linker_symbol]` 真实链接地址差值断言正例、`unsafe` 外访问/局部声明/带初值/重复类型冲突（`conflicting types for extern variable '<name>'`）/与定义性 `let` 同名（`duplicate global variable '<name>'`）/只读写入（`cannot write to immutable extern variable '<name>'`）/纯地址直接读写（`linker symbol '<name>' is address-only and cannot be read or written`）/属性误挂/8086-rom `compile_error` 负例双前端一致；根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致 | ADR-0047、ADR-0032、ADR-0033、ADR-0014、ADR-0022 |
| FR-36 | 显式布局属性与统一默认布局（ADR-0049）：`#[packed]` 为 `#[layout(packed)]` 等价简写（无括号，共用布局模式槽与诊断）；`#[align(N)]` 修饰 `struct`/`class`（含可见性前缀），v1 N 合法域为 `{1,2,4,8,16}`，字段偏移仍按基础布局规则计算不变（非 packed 下嵌套 struct 字段的字段对齐取子结构体 `total_align`），`total_align = max(基础 total_align, N)`，`size_of` 向上补齐到 `total_align` 整数倍（可与 `#[layout(...)]`/`#[packed]` 叠加）；裸 struct 默认布局 C11 字段对齐与 `LAYOUT_C` 一致并保留最小 `size_of=8`（与 L2 mode 0 一致）；x86-64 局部栈变量、全局变量、struct 数组元素与嵌套 struct 字段真实地址满足 `address(v) % align_of(T) == 0`（N>16 高对齐与 8086-rom 存储对齐不在 v1 承诺内） | S | `#[packed]` 与 `#[layout(packed)]` 字段偏移/size_of/align_of 完全一致；`#[align(N)]` 字段偏移保持基础布局不变、`align_of = max(基础对齐, N)`、`size_of` 为 `align_of` 整数倍；裸 struct 默认字段偏移与 `#[layout(C)]` 一致且 C11/L2 默认 `size_of`/`align_of` 一致；N ∉ {1,2,4,8,16} 或非整数字面量报 `align attribute requires N to be a power of two between 1 and 16`，非 struct/class 目标报 `layout attribute must precede a struct or class`（`#[packed]`/`#[layout]`）或 `align attribute must precede a struct or class`（`#[align(N)]`）；x86-64 局部、全局、数组元素、嵌套字段运行时地址均满足 `% align_of(T) == 0`；C11 与 L2 双前端一致并通过根 `bootstrap.ps1` 固定点 | ADR-0049 |
| FR-37 | 条件编译属性 `#[cfg]`（v1 顶层声明与导入）：语言级编译期静态剔除，避免跨平台代码编译不可达平台分支或依赖运行期平台判断；谓词为封闭集合，结果只取决于目标常量快照 | S | `#[cfg(<predicate>)]` 在 v1 仅允许修饰顶层函数定义与声明（含 `extern`/`extern "<abi>"`/`unsafe`）、全局 `let` 与 `extern let`、`import`/`use`、`struct`/`class`/`enum`/`type`/`trait`（可带既有可见性与属性修饰），不支持 `module` 语句、语句级、表达式级、字段或方法级挂载；谓词支持 `target_os` 取 `"windows"`、`"linux"`、`"darwin"`、`"uefi"`、`"none"` 与 `target_arch` 取 `"x86_64"`、`"x86"` 的字符串键值对，裸谓词 `freestanding`，以及 `all(...)`/`any(...)`（1..n 个参数，禁空括号与尾逗号）和 `not(...)`（恰 1 个参数）的嵌套组合；同一项多个 `#[cfg]` 按逻辑与处理。未激活项在顶层连续属性块预扫描求值后、调用任何 `parse_*` 函数前按括号配平跳过完整 token 区间，不注册 struct/enum 等全局类型、不产生 AST 节点、不进入 `module.c` 合并与 `.mtmi` 导出、不加载未激活 `import` 的文件路径；同一目标下不同 `#[cfg]` 分支可声明同名 `struct` 或同名函数；被激活代码引用被裁掉的符号时按现有规则报未定义符号。未激活项内部不做语法与类型检查，但词法及圆/方/花括号配平必须合法，扫描至 EOF 未闭合或多出闭合括号须报错。cfg 谓词自身的未知键、未知值、非法算子参数或括号结构、裸 `#[cfg]` 以及挂载位置非法必须报错，错误文案与 ADR-0056 §5 表逐字一致，`compile_error` 断言文件名、行号与文案片段。C11 目标快照由 `src/platform/` 提供目标 OS 查询并结合驱动目标参数组装、在解析前注入 parser，parser 内不出现平台预处理宏。不含 `#[cfg]` 的既有程序 `-S` 汇编输出与改动前逐字节一致，`python tools/verify.py --bootstrap` 全绿且 L2 Stage2==Stage3 固定点自洽并登记新 SHA-256。**当前状态：已交付**（ADR-0056 Accepted，`TC-0214` 已在 C11 与 L2 双前端落地，新增 `tests/cfg/` 套件锁定行为与诊断，2026-12-29） | ADR-0056、ADR-0055 |

## 4. 非功能需求（NFR）

| ID | 需求 | 验收标准 | 关联 |
| --- | --- | --- | --- |
| NFR-01 | 确定性：同一源码 + 同一编译器版本 + 同一目标平台产出逐字节相同的汇编；不同平台允许方言与目标格式不同 | Linux `tests/freestanding/test_linux.py` 重复编译汇编逐字节相同；根 `bootstrap.ps1` 的 stage1/stage2 SHA256 比对通过；无时间戳、无绝对路径写入输出 | I-05、ADR-0040 |
| NFR-02 | 零第三方运行时依赖：编译器本体只用 C11 与 Win32/POSIX API | `CMakeLists.txt` 无第三方 `find_package`；`src/` 无 vendor 代码 | P-06 |
| NFR-03 | 跨平台：Windows x64 与 Linux x86_64；Linux C11 后端使用 Tatum 原生语法及 SysV AMD64 ABI，stage0 使用 GCC；Linux L1/L2 自举使用 Tatum 原生语法；macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受），实施中、未落地前不宣称可用；平台文本语义统一 UTF-8、错误模型统一原语错误枚举（ADR-0055，2026-12-29 接受，按 S1–S4 切片实施中） | Windows 回归；Linux `tests/freestanding/test_linux.py` 覆盖普通目标、freestanding ELF64 与 SysV C 互操作；`tests/bootstrap_linux/test.py` 覆盖自举固定点；macOS 目标当前未实现，验收随 `plan/macos-hosted-target-plan.md` 的 `MAC` 切片补齐；`std.sys` 原语面与编码往返验收随 ADR-0055 切片补齐（S1（上）：`tests/std_sys/`，TC-0211） | ADR-0006、ADR-0040、ADR-0041、ADR-0054、ADR-0055 |
| NFR-04 | 构建可重复：CMake Debug/Release 均可构建，不依赖机器特化配置 | `.\build.ps1` 与 `.\build.ps1 -Release` 均可成功 | ADR-0002 |
| NFR-05 | 内存与资源：显式分配/释放，无泄漏与重复释放；容量不足显式终止而非静默截断 | 代码审查 + `memory/` 套件；`grow_array` 失败即终止；自举前端的定长符号表在写入点查容量并报 `error: too many … (limit N)`（上限表见 `06-low-level-design.md` §1.2），`bootstrap/stage1_limit_*` 3 条用例覆盖 `tok_*`/`loc_*`/`glob_*` | P-01 |
| NFR-06 | 诊断可读：错误信息含行号与原因，中文说明为主，不出现裸数字错误码 | `compile_error` 用例断言文案片段 | P-05 |
| NFR-07 | 文档与实现一致性：文档描述能力与测试覆盖一致，未实现项显式标注 | `python tools/check_docs.py` 0 error；追踪矩阵无 `—` | I-07 |
| NFR-08 | 许可合规：MIT 开源协议，无 GPL/LGPL 等强传染性依赖 | 根 `LICENSE` + 依赖清单审查 | `01-charter.md` §8 |

## 5. 编号规则

- `FR-xx`：功能需求，两位编号，**永不复用**。新增 FR 需同步 `07-traceability.md`，属 L2 变更（需 ADR）。FR-29 由 L3 的 ADR-0016 引入，状态为「目标态/未实现」，优先级 `C`。
- `NFR-xx`：非功能需求，同上。
- 编号只表达"一条可验收的需求"，不表达优先级；优先级单独列。
- 一个 FR 可以映射到多个测试套件与多个任务；一条测试用例也可以服务多个 FR，但矩阵必须双向可查（`check_docs.py` 校验 FR 覆盖率）。
