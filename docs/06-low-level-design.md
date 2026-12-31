---
title: Matum 低层设计（契约索引）
doc_id: LLD
version: 0.80
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: true
---

# 低层设计（契约索引）

本文件是**跨模块契约的索引**：把散落在 `design/`、`implementation/` 中的细节收在一处，并钉住几条"改了就破坏兼容"的约定。详细算法与数据结构在这些文档里，本文件不重复正文，只做权威摘要与指针。

> 冲突裁决：契约条款以本文件为准；实现细节以代码与 `design/architecture.md` 为准；语言行为以 `design/keywords.md`、`design/design.md` 为准。

## 1. 编译单元与阶段契约

| 阶段 | 输入 | 输出 | 失败表现 |
| --- | --- | --- | --- |
| 词法 | 源文本（UTF-8） | `Token[]`（类型、字面值、行号；`asm` 块整体一个 token） | 未闭合字符串/`asm`、非法字符 → 诊断并退出 1 |
| 语法 | `Token[]` | `ASTNode*` 根程序 | 语法错误 → 诊断 + 行号，退出 1 |
| 模块 | 根 AST + `import` 列表 | 合并后的根 AST（非根模块符号已改名） | 模块名冲突、循环导入、私有访问、别名冲突 → 诊断，退出 1 |
| 降级 | 合并后的 AST | `IrProgram`（`IrFunc[]`、`IrGlobal[]`、字面量池） | 未知符号、类型不匹配、重载歧义 → 诊断，退出 1 |
| 发射 | `IrProgram` + `Backend` | 汇编文本（`CodeBuf`） | 内部不变量失败 → 终止并报错（视为 bug） |
| 平台 | 汇编文本 | `.asm` 文件或可执行文件 | 汇编器/链接器失败 → 透传其 stderr，退出 1 |

**契约**：每个阶段只能通过上表的数据结构通信；不允许阶段间共享"隐藏状态"（如发射阶段回头查 AST）。

**目标态提示（ADR-0016 Accepted，未实现）**：四层模型落地后，本表将新增 Package 解析阶段（清单/锁/版本/依赖图）并把「模块」阶段扩为多源文件 + DAG + 三层可见性，Namespace 名称解析须保证 I-03「语义只解析一次」。当前表与下节所有契约仍是现状（ADR-0005 模型）；未落地前按 P-04/I-07 不得把目标写成现状。各阶段的具体契约改动由 T-16 切片各自的 L2 ADR 定义，本文件届时才更新。

### 1.1 内联汇编契约（ADR-0013）

`asm { ... }` 的文本在词法阶段按花括号深度原样捕获（整体一个 token）；`irgen` 把它连同 `asm` 关键字所在行写进 `IR_ASM`（`text` + `line`），发射阶段由 `src/backend/inline_asm.c` 解析成语句序列再按方言渲染。方言规则只在 backend 层，`IR_ASM` 里没有寄存器名或段名（I-02）。

允许的形态：标签 `name:`；指令（助记符**不做白名单校验**，可带 `lock`/`rep` 前缀）；`//` 行注释与块注释（不嵌套）；`;` 作语句分隔符；内存操作数 `[base ± disp]`、`[base + index*scale + disp]`、`[sym]`、`[sym ± disp]`；显式宽度 `byte|word|dword|qword`；立即数。

8086 目标额外允许（`--target=8086-rom` 专属，ADR-0013 §5）：段超越 `[es:di]`、`[es:bx + si + 4]`、`word [es:di]`、段内直接偏移 `[es:0x40]`；远立即数 `call 0C000h:0003h`。x64 目标上这两种形态分别报 `segment override 'es:' is only supported on the 8086-rom target` 与 `far pointer operands are only supported on the 8086-rom target`。

拒绝（报 `文件:行: error: inline asm: <原因>`，不退回原文透传）：`#` 元语句、数据与段伪指令、`ptr` 关键字、`%reg`、手写 `[rip + ...]`、未闭合的块注释或方括号、既无寄存器也无符号的绝对地址、无法推断宽度的内存操作数、**符号与寄存器混用**（`[sym + rcx*4]`、`[rax + sym]`：Windows x64 下会生成 ADDR32 重定位并在链接期 `LNK2017`，必须先 `lea` 出地址）。

迁移对照表（旧写法 → tatum 写法）：

| 旧写法（MASM 原文透传） | 新写法（tatum 子集） | 说明 |
| --- | --- | --- |
| `mov dword ptr [sym], eax` | `mov dword [sym], eax` | `ptr` 由渲染器补 |
| `mov eax, [sym]` | `mov eax, [sym]` | 有寄存器操作数时不需宽度前缀 |
| `mov dword ptr [rbp-8], 1` | `mov dword [rbp - 8], 1` | 符号两侧可留空格 |
| `mov eax, 1 ; 初始化` | `mov eax, 1 // 初始化` | `;` 现在是语句分隔符 |
| `mov eax, [rip + sym]`（GAS 写法） | `mov eax, [sym]` | 是否加 `rip` 由目标方言决定 |
| `mov eax, [sym + rcx*4]` | `lea rdx, sym` + `mov eax, [rdx + rcx*4]` | 符号不能与寄存器混用（LNK2017） |

按目标渲染：Windows MASM 使用 `<size> ptr [...]`；Linux 后端输出 Tatum 原生语法，宽度限定不写 `ptr`，符号内存操作数由 Tatum 按 x64 RIP-relative 规则处理。`backend_gas.c` 是历史文件名，不表示输出 GNU GAS 方言。

### 1.2 自举前端的资源上限（TC-0016）

自举前端（根目录 `matumc.mtm`，产物 `bootstrap/stage1.exe`）用定长数组当符号表，**这是它和 C 版编译器的最大差别**：C 版用动态扩容，没有固定上限；前端有，且上限写在数组声明旁边（`cap_*`），改数组大小时必须同步。

| 数组 | 容量 | 写入点 | 超限报错文案 |
| --- | --- | --- | --- |
| `src_buf` | 131 072 字节 | `main` 读输入（文件 / stdin） | `error: input file exceeds 131071 bytes` |
| `tok_types` / `tok_str_start` / `tok_line` / `tok_based` | 各 65 536 | `add_token` | `error: too many tokens (limit 65536)` |
| `str_pool` | 524 288 字节 | `str_alloc` | `error: too many interned strings (limit 524287)` |
| `lex_buf` | 4 096 字节 | `lex_string` | `error: too many bytes in a string literal (limit 4095)` |
| `loc_*`（6 个） | 各 512 | `loc_add` | `error: too many local variables (limit 512)` |
| `struct_*`（4 个） | 各 64 | `parse_struct_decl` | `error: too many struct types (limit 64)` |
| `field_*`（4 个） | 各 512 | `parse_struct_decl` | `error: too many struct fields (limit 512)` |
| `glob_*`（6 个） | 各 256 | `glob_add` | `error: too many global variables (limit 256)` |
| `fn_*`（5 个） | 256（`fn_ptype`/`fn_parr` 2 048） | `fn_add` / `fn_add_param` | `error: too many functions (limit 256)`、`error: too many parameters per function (limit 8)` |
| `data_buf` / `bss_buf` | 各 131 072 字节 | `data_put` / `bss_put` | `error: too many data section bytes (limit 131071)` |
| `rodata_buf` | 524 288 字节 | `rodata_put` | `error: too many rodata section bytes (limit 524287)` |
| `out_buf` | 2 097 152 字节 | `out_put` | `error: too many output bytes (limit 2097151)` |
| `g_loop_start` / `g_loop_end` | 各 32 | 循环语句 | `error: too many nested loops (limit 32)` |
| `lex_ident` 缓冲 / `lex_number` 缓冲 | 256 / 64 | 词法 | `error: too many bytes in an identifier (limit 255)`、`… bytes in a number literal (limit 63)` |

**约定**：所有写入点先查容量；超限只报第一次（`g_limit_shown`），置 `g_fatal`，`main` 在写产物之前返回 1 —— **不产出半成品汇编**。诊断不带 `文件:行:`（资源上限没有单一行号），与 §6 的「有源位置的诊断」区分开。

**为什么必须逐个写入点查**：并行数组在 `.bss` 里连续排列，索引 `i > cap` 的写入落进下一个数组的 `i - cap`，而读取用同一套映射，于是轻微超限**自洽地"正常工作"**。实测（2026-11-17）：600 个局部变量、70 个结构体、1 600 个全局变量都 exit 0 且产物看似正常；真正可见的破坏来自写入时机不同步的组——66 000 个 `;` 让 `tok_types[65536+]` 覆盖 `tok_str_start[0..]`，产物里少一个函数而退出码仍是 0。这类静默截断违反 NFR-05。

### 1.3 条件编译属性 `#[cfg]` 契约（ADR-0056 / `FR-37`，已实现，`TC-0214`）

> 本节契约已由 `TC-0214` 在 C11 与 L2 双前端落地；`tests/cfg/` 套件锁定谓词真值表、跳过器边界、目标矩阵与全部诊断文案。

- **语法与位置**：`#[cfg(<predicate>)]` 只允许位于顶层声明/导入前的连续属性块中（可与 `export`/`public`/`package`/`private`/`unsafe`/`const`/`extern` 修饰及既有其它属性混排）。可挂载项：`import`/`use`、函数定义与 `extern` 声明（含 `extern "<abi>"`）、全局 `let`/`extern let`、`struct`/`class`/`enum`/`type`/`trait`。禁止挂在 `module` 语句、函数体内语句/表达式、`struct`/`class` 字段或方法、`enum` 变体、`trait` 方法签名前；同一项多个 `#[cfg]` 为逻辑与。`module` 语句本身不可条件化。
- **谓词集合**：`target_os` 字符串值限 `"windows"`、`"linux"`、`"darwin"`、`"uefi"`（`--target=uefi`，`ADR-0031` / `TC-0284`）、`"none"`；`target_arch` 字符串值限 `"x86_64"`、`"x86"`；裸谓词 `freestanding`。组合算子 `all(...)`/`any(...)`（至少 1 个参数）、`not(...)`（恰好 1 个参数），任意嵌套，禁空括号与尾逗号。谓词在解析时以非短路方式静态求值（左、右两侧谓词键名与值均须通过校验），不读环境变量/时间/文件系统。
- **目标映射**：Windows x64 hosted → `("windows", "x86_64", false)`；Linux x86_64 → `("linux", "x86_64", false)`；macOS x86_64 → `("darwin", "x86_64", false)`；`x64-freestanding` → `("none", "x86_64", true)`；`8086-rom` → `("none", "x86", true)`；`uefi` → `("uefi", "x86_64", true)`（`ADR-0031` / `TC-0284`）。
- **目标注入**：C11 由 `src/platform/` 新增 `platform_target_os_name()` 提供宿主 OS 常量字符串（无 `#ifdef`），`src/main.c` 结合 `target_8086`/`target_freestanding` 组装数值快照，在根解析前调用 `parser_set_cfg_target(...)` 写入 parser 模块静态快照（嵌套 `import` 解析共用该快照）；L2 由 `compiler/src/driver.mtm` 在顶层解析前调用 `parser` 的 `set_cfg_target(os_id, arch_id, freestanding)`。parser 模块不反向依赖驱动，不含平台预处理宏。
- **过滤机制**：顶层属性循环遇到连续 `#[...]` 块先做 token 预扫描与 `cfg` 求值。全部激活时仅剥离 `cfg` 属性并交回原逐属性解析；任一为 `false` 时跳过剩余连续属性与紧随的一个完整顶层项 token 区间——带 `{}` 声明（`function`/`struct`/`class`/`enum`/`trait`）跳至匹配 `}`（字符串内括号不计深度），以分号结束声明（`import`/`use`/`type`/`let`/无体 `extern`）跳至括号深度为 0 的 `;`；不调用 `parse_*`，不写 `struct_registry`、不产生 AST 节点、不登记 `import` 依赖或别名。未激活项不做内部语法/类型检查，但词法与括号配平必须合法；遇到 EOF 未闭合报 `unclosed cfg-excluded item`，闭合括号数多于未闭合开括号报 `unexpected closing bracket in cfg-excluded item`。
- **诊断契约**：见 §6 `cfg` 条件编译属性诊断行（`TC-0214` 落地后须双前端逐字一致并由 `tests/cfg/` 锁定）。

## 2. IR 契约

| 项 | 约定 |
| --- | --- |
| 指令形态 | 每条至多一个运算符、两个源操作数（`a`、`b`）、一个目标（`dst`） |
| 操作数种类 | `IRV_TEMP`（临时）、`IRV_LOCAL`（局部）、`IRV_GLOBAL`（全局）、立即数、字符串/浮点字面量索引、函数符号、标签 |
| 指令集 | 搬运 `MOVE/LOAD/STORE/LOAD_IND/STORE_IND`；原子与屏障 `ATOMIC_FETCH_ADD/ATOMIC_EXCHANGE/ATOMIC_CMPXCHG/FENCE`；数组与地址 `LOAD_ARR/STORE_ARR/ELEM_ADDR/LEA/ADD_IMM`；指针算术 `PTR_ADD/PTR_SUB/PTR_DIFF`；运算 `BINOP/UNOP/CAST/TOBOOL`；聚合 `STRUCT_COPY/ZERO_MEM/NEW/DELETE`；控制流 `LABEL/JMP/JZ/RET`；调用 `CALL/INTRINSIC`；帧与原文 `LOCAL_DECL/ASM/NOP` |
| 降级拆分规则 | 字段访问 = `ADD_IMM` + `LOAD_IND`；数组访问 = `ELEM_ADDR` + 间接载入；结构体按值 = 地址 + `STRUCT_COPY` |
| 平台无关性 | 指令中**不得**出现寄存器名、段名、方言符号；`mangle_*` 推迟到发射阶段（I-02） |
| 调试输出 | `--ir` 只打印 `from_input` 标记的函数/全局（预置库不混入） |
| 指令标志 | `IRF_FLOAT/F64/WIDE/UNSIGNED/SRET/RET_VAL`；`IRF_VOLATILE`（64，ADR-0024）标在 `LOAD_IND`/`STORE_IND` 上表示 volatile 访问，未来优化遍不得删除、复制、合并、拆分或重排；`IRF_ATOMIC`（128，ADR-0025）标在 `LOAD_IND`/`STORE_IND` 上表示原子访问，未来优化遍不得删除、复制、合并、拆分或重排；`IRF_INDIRECT`（256，ADR-0026）标在 `CALL` 上表示间接调用，`a` 为函数指针值，未来优化遍不得把它改写为具名直接调用 |
| volatile 内建 | `volatile_read(p): T` / `volatile_write(p, v): void`（ADR-0024）：`p` 须为 `pointer(T)`，`T` 限 1/2/4/8 字节整数标量；按 `sizeof(T)` 单次读写，不隐含原子性与内存屏障；`--ir` 显示为 `load_ind.volatile` / `store_ind.volatile`；C11 与自举前端同步识别，无需声明或导入 |
| 原子与屏障内建 | `atomic_load(p): T` / `atomic_store(p, v): void` / `atomic_fetch_add(p, delta): T` / `atomic_exchange(p, v): T` / `atomic_compare_exchange(p, expected, desired): bool` / `memory_barrier(): void`（ADR-0025）：`p` 须为 `pointer(T)`，`T` 限 1/2/4/8 字节整数标量，统一 seq_cst；`atomic_load` 复用带 `IRF_ATOMIC` 的 `LOAD_IND`，`atomic_store` 复用带 `IRF_ATOMIC` 的 `STORE_IND`，其余走 `ATOMIC_FETCH_ADD`/`ATOMIC_EXCHANGE`/`ATOMIC_CMPXCHG`/`FENCE`；`--ir` 显示为 `load_ind.atomic` / `store_ind.atomic` / `atomic_fetch_add` / `atomic_exchange` / `atomic_compare_exchange` / `fence`；x64 发射 `mov`/`lock xchg`/`lock xadd`/`lock cmpxchg` + `sete al; movzx eax, al`/`mfence`，无 helper；`--target=8086-rom` 对 `IRF_ATOMIC` 显式报错拒绝；C11 与自举前端同步识别，无需声明或导入 |
| `panic` 内建与终止类内建（ADR-0051，**已实现，TC-0172**） | `panic(msg: String): void` 是编译器内建（与 `volatile_read` / `atomic_load` 同族，无需声明或导入，不占标准库命名空间）：恰好 1 个 `String` 实参。程序有 `#[panic_handler]` 时按普通调用约定调用处理器，随后接 `IRI_TRAP`；hosted 无处理器时发射 `IRI_PANIC_DEFAULT`（向 stderr 打印 `panic: <msg>` 加换行，随后以退出码 101 终止）；freestanding 无处理器时在调用点报 `freestanding target requires a #[panic_handler] function`（文案见 §6）。`IRI_PANIC_DEFAULT` / `IRI_TRAP` 追加在内建编号表末尾（既有编号不变），均为平台无关的终止类内建，IR 不含方言（I-02），序列由后端按目标发射：hosted 以退出码 101 终止（MASM `ExitProcess`、Linux `exit` 系统调用），freestanding 发 `ud2`，Atalanta 静态用户程序走 `sys_exit(101)`；`--target=8086-rom` 对 `panic` 调用与 `#[panic_handler]` 声明显式报错拒绝（§11）；C11 与自举前端同步识别 |
| 受限函数指针（ADR-0026） | 类型 `function(T1,...): R`：C11 前端编码为 `TYPE_FN_FLAG | (sig_id << 8)`，签名注册表记录返回类型与逐参数类型；`address(fn)`（单个函数）降为 `IR_LEA` + 函数符号操作数，`fp(args)` 降为带 `IRF_INDIRECT` 的 `IR_CALL`；重载取址须 `cast` 到具体 `function` 类型消歧；调用参数/返回类型结构式精确匹配，无隐式转换；`--ir` 显示 `lea, func:<name>` 与 `call.indirect(...)`；`--target=8086-rom` 显式报错拒绝 |
| `extern "<abi>"` 调用约定标签（ADR-0053 S2，**已实现，C11；TC-0178**；S3 L2 同步，**已实现，TC-0179**） | `IrFunc` 与 `IrInstr`（仅 `IR_CALL`）新增 `call_abi` 字段，取值按 ADR-0053 决策 8 顺序：`DEFAULT`（未标注/裸 `extern`）、`C`、`WIN64`、`SYSV64`、`EFIAPI`；语义阶段把标签按目标默认解析为有效 ABI（`DEFAULT`/`C` → 目标默认，`WIN64`/`EFIAPI` → Microsoft x64，`SYSV64` → System V AMD64），同签名声明/定义有效 ABI 不同报 `conflicting ABI for function '<name>'`；间接调用（`IRF_INDIRECT`）恒按目标默认 ABI；`src/ir/` 只保存源级标签，不含寄存器/方言文本（I-02），`--ir` 文本格式不变；L2 自举前端无 IR，标签置于 `AstNode.call_abi`（独立字段，`DEFAULT`/`C`/`WIN64`/`SYSV64`/`EFIAPI` 同序），有效 ABI 解析、ABI 冲突与取址拒绝在 L2 parser/codegen 阶段完成（`tests/abi/` 双前端同样断言）。 |
| 外部数据符号全局项（ADR-0047，**已实现，TC-0162 / TC-0168**） | `IRGlobal` 增加平台无关字段 `int is_extern`（`0` 本单元定义，`1` 外部引用）、`int is_readonly`（`1` = `extern let immut`，禁止写入）与 `int is_linker_symbol`（`1` = `#[linker_symbol]`，禁止直接读写值、仅允许 `address()`）；既有 `is_external` 字段保留表示「不分配本单元存储」（`extern let` 同时置 `is_external = 1` 复用存储豁免，凭 `is_extern` 区分走原始链接名与按需发射），`irgen` 对 `extern let` 只产生普通全局引用（`IRV_GLOBAL` + 读/写/地址），不生成存储分配、不编码汇编宽度/伪指令/`__imp_`；常量折叠与优化不得假定 `is_extern == 1` 初值为 0 或跨调用不变；后端仅对**实际被引用**的外部符号发射外部声明（MASM `EXTERN <name>:BYTE/WORD/DWORD/QWORD`（聚合用 `BYTE` 配 `lea` 取址），ELF64 发射 `extern <name>` 走 RIP-relative），原名发射不改名；8086-rom 编译期报 `extern let is not supported on the 8086-rom target` |
| `__syscall6` 内建（ADR-0055 S1，**已实现，C11 与 L2，TC-0211**） | `__syscall6(nr, a1, a2, a3, a4, a5, a6): i64` 是编译器内建（7 个 `i64` 实参，需在 `unsafe` 上下文调用，无需声明或导入）：`IRI_SYSCALL6` 追加在内建编号表末尾（既有编号不变），`--ir` 显示为 `syscall6`；POSIX 目标按 System V syscall 寄存器传参（Linux 返回原始 rax，负值即 `-errno`；Darwin 把 CF 置位的 `rax=errno` 归一为 `-errno`），L2 由运行时助手 `__matum_syscall6` 承接；`--target=x64-freestanding`、`--target=8086-rom` 与 Windows 等非 POSIX hosted 目标在语义阶段报 `intrinsic '__syscall6' is only supported on POSIX hosted targets`（L2 的 8086 路径在 `target8086_check_panic` 报同一文案）；`src/ir/` 不含方言文本（I-02） |

机器可读定义见 `src/ir/ir.h`。

### 2.1 块参数 SSA IR（TC-0102 C1 数据结构 + 观察器 + TC-0103 第二切片 irgen 直出 + TC-0104 第三切片标量完备化 + TC-0105 第四切片控制流与指针标量流 + TC-0109 第五切片聚合类型 + TC-0110 第六切片 String by-value + new/delete + 原子/易变内建）

第一切片落地**数据结构 + `--ssa` 观察器 + 结构化探针**；第二切片（TC-0103）把 `--ssa` 观察器切换到**真实 `irgen` 直出**（受控子集：直行算术 + if/else + return 控制流）；第三切片（TC-0104）把标量值模型扩展到**浮点 f32/f64 + 一元运算（`- ~ !`）+ 类型转换 cast**；第四切片（TC-0105）把 `--ssa` 双发射扩展到**指针标量流（`pointer(T)`/`function(...)` + `null` + `address`/`dereference` + 指针算术/比较/转换）+ 函数调用（`IR_CALL` 承载 N 实参）+ `while` 循环（header/body/exit 三块 + `break`/`continue` 块参数 jump）+ 逻辑短路（`&&`/`||` 分支式降级，结果值经 join 块参数合并）**；第五切片（TC-0109）把 `--ssa` 双发射扩展到**聚合类型（数组/结构体）的标量访问与值拷贝**：数组下标读/写（`load_arr`/`store_arr`）、数组元素地址（`elem_addr`）、结构体标量字段读/写（`add_imm` + `load_ind`/`store_ind`）与结构体值拷贝（`struct_copy`）——数组/结构体本身仍内存驻留，仅其产生的标量/指针值与基址/元素地址指针入 SSA 值模型。第六切片（TC-0110）把 `--ssa` 双发射扩展到**String by-value（字符串字面量 `TYPE_STRING` 标量 + `__str_len`/`__str_slice` 内建 `IR_INTRINSIC`）+ `new`/`delete`（`IR_NEW`/`IR_DELETE`）+ 原子/易变内建（`volatile_read`/`volatile_write`/`atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`，`load_ind`/`store_ind` + `IRF_VOLATILE`/`IRF_ATOMIC` 标志）**——字符串/类实例本身仍内存驻留，普通函数 `String` 实参 by-value 传参与结构体 sret 仍不发射 SSA。六个切片固定点均零影响。

| 项 | 约定 |
| --- | --- |
| 形态 | 无 phi 指令的块参数 SSA：基本块通过**参数**传递跨块活跃值，跳转显式传实参 |
| 数据结构 | `src/ir/ssa.h`：`SsaProgram`（`SsaFunc[]`）、`SsaFunc`（`SsaBlock[]`、入口块参数）、`SsaBlock`（标签、`SsaInst[]` 指令表、终结符）、`SsaInst`（操作码 + 操作数；操作数为常量/临时/块参数引用） |
| 平台无关性 | 数据结构不携带寄存器名、段名、ABI 常量（I-02）；`--ssa` 只打印 IR，不发射汇编 |
| 观察器 | `--ssa` 与 `--tokens`/`--ast`/`--ir` 并存，可同时启用互不干扰；`src/main.c` 解析选项，`src/codegen.c` 的 `codegen_dump_ssa` 在开关关闭时立即返回，不执行任何 SSA 逻辑（早退零影响） |
| 双发射（切片 2） | `irgen` 单次遍历 AST 同步生成线性 IR 与 SSA：`g_build_ssa` 默认关闭，`--ssa` 未开启时 `irgen` 不执行任何 SSA 逻辑（零影响）；开启时在**受控子集**内双发射，`codegen_dump_ssa` 改经 `irgen_get_ssa()` 输出真实函数名（`@main`）与控制流形态（`block`/`br`/`jump`/`ret`），后端仍消费线性 IR 不变 |
| 受控子集边界 | 标量值模型覆盖整型/布尔/枚举 + 浮点 f32/f64 + 指针/函数指针，发射直行算术（`+ - * / % == != < > <= >=`、`- ~ !`）+ 标量 `var`/赋值 + `if`/`else` + `return` + 数值/指针↔整型转换 cast + 指针算术/比较/`null`/`address`/`dereference`（标量元素）+ 直接/间接调用（标量返回）+ `while` 循环（`break`/`continue`）+ 逻辑短路（`&&`/`||`）+ 数组下标读/写（标量元素）+ 数组元素地址（`address`/`borrow`/`borrow_mut`）+ 结构体标量字段读/写（含嵌套字段链）+ 结构体值拷贝（`IR_STRUCT_COPY`）+ 字符串字面量与 `__str_len`/`__str_slice` 内建（by-value `String` 标量）+ `new`/`delete` + 原子/易变内建（`load_ind`/`store_ind` + `IRF_VOLATILE`/`IRF_ATOMIC`）的 SSA；defer、内联 asm、结构体按值传参/返回（sret）、普通函数 `String` 实参 by-value 传参、数组/结构体的整体「聚合值」建模**不发射 SSA**（线性 IR 照旧）。不引入 phi、不改后端、不退役线性 IR、不做优化 pass |
| 测试证据 | `tests/ir_ssa/`（TC-0102 `test_ssa_probe` + TC-0103 `test_ssa_real_if` + TC-0104 `test_ssa_scalar_float` + TC-0105 `test_ssa_ptr`/`test_ssa_call`/`test_ssa_loop`/`test_ssa_shortcircuit` + TC-0109 `test_ssa_array`/`test_ssa_struct_field`/`test_ssa_struct_copy`/`test_ssa_agg_flow` + TC-0110 `test_ssa_string`/`test_ssa_new_delete`/`test_ssa_atomic_volatile`，共 14 条）断言 `--ssa` 输出块参数、显式跳转实参、真实函数名、控制流 token、浮点/一元/转换标量 token 与 `lea`/`load_ind`/`ptr_add`/`call`/循环回边 `jump` token、聚合访问 token（`store_arr`/`load_arr`/`elem_addr`/`add_imm`/`store_ind`/`struct_copy`）、String/new/delete/原子/易变 token（`str_len`/`str_slice`/`new`/`delete`/`load_ind.volatile`/`store_ind.volatile`/`load_ind.atomic`/`store_ind.atomic`/`atomic_compare_exchange`） |


## 3. 调用约定契约（x86-64）

| 项 | MASM（Windows x64） | Linux x86-64（SysV AMD64） |
| --- | --- | --- |
| 整数/指针参数寄存器 | `RCX, RDX, R8, R9` | `RDI, RSI, RDX, RCX, R8, R9`（6 个 GP 槽） |
| 浮点参数寄存器 | `XMM0..XMM3`（由既有 `Backend` 数据表描述） | `XMM0..XMM7`，与 GP 寄存器池分别计数 |
| 栈参数 | 调用者预留 32 字节影子空间；溢出参数从 `[RSP+32]` 起 | 无影子空间；溢出标量与 MEMORY 类聚合值按栈参数区传递，被调者首个栈参数从 `[RBP+16]` 读 |
| `String` 实参 | 占 2 个整数槽（ptr、len），逆序落位避免 `RDX` 被覆盖 | `{ptr,len}` 按两个 INTEGER 八字节分类；寄存器不足时整体放栈 |
| `i128`/`u128` 参数与返回（TC-0164） | 参数占 2 个连续整数槽（low 在前、high 在后，两槽按各自槽位独立落寄存器或溢出栈）；返回 `RAX`=low、`RDX`=high | 参数按两个 INTEGER 八字节分类：两个 GP 寄存器都可用时占用连续两个，否则整体放栈（栈上 16 字节对齐）；返回 `RAX`=low、`RDX`=high |
| 聚合值按值参数 | 占 1 槽，传源地址并由被调者入口复制到自己的栈槽 | 按最多两个八字节分类为 INTEGER/SSE，分别占用 GP/XMM 池；聚合值所需寄存器任一池不足时整体放栈；大于 16 字节或不可分类时按内存参数放栈 |
| 聚合值按值返回 | 隐藏 sret 指针作为第 0 个整数参数，返回时 `RAX` = 该地址 | 至多 16 字节且可分类时用 `RAX`/`RDX` 与 `XMM0`/`XMM1` 返回；内存类返回使用隐藏 sret 指针（`RDI`） |
| 方法调用 | `self` 为第 1 个参数；sret 在 `self` 之前 | `self` 指针占 GP 槽；隐藏 sret（若需要）先占 `RDI` |
| 函数指针间接调用（ADR-0026） | 参数/返回值/sret/影子空间与直接调用一致；被调方函数地址载入易失寄存器后 `call` | 参数/返回值按同一 SysV 规则分配，目标地址经寄存器间接调用 |
| `panic` 处理器调用（ADR-0051） | 处理器形如 `#[panic_handler] unsafe function <name>(msg: String): void`，全程序至多一个；`msg` 按上表 `String` 实参规则落位，与普通函数调用一致。编译器在 `panic` 调用点之后与处理器每个返回点（显式 `return` 与函数体落空）追加终止序列，处理器提前返回也不会让程序继续执行 | 同左；终止序列为 `exit(101)` 系统调用 |

Linux 分类器遵循当前语言类型布局：每个八字节按字段递归合并为 INTEGER 或 SSE；整数与 SSE 混合时整数类优先。无未对齐字段时，至多两个八字节可直接通过寄存器传递。C11 `irgen` 仍拒绝 `extern` 函数按值返回 struct（诊断 `struct by value is not supported for extern functions`）；`extern` struct 按值参数可用，且由 `tests/freestanding/test_linux.py` 的 C 调用方/被调方互操作覆盖。Windows MASM 路径保持既有行为。

**显式调用约定 `extern "<abi>"`（ADR-0053 S2/S3，已实现，C11 TC-0178 与 L2 TC-0179）**：顶层函数声明/定义可在 `extern` 后带一个字符串标签，合法值仅大小写敏感的 `"C"` / `"win64"` / `"sysv64"` / `"efiapi"`，其他值报 `unknown ABI '<值>'`；裸 `extern` 维持只能声明，带标签可只声明（`;`）或带函数体定义。带标签的定义总是公开导出（`PUBLIC`/`global`），写 `private`/`package` 报 `extern ABI function cannot be private or package`；链接名优先级为 `#[export_name]` → 带标签定义源函数名 → 默认 mangle。有效 ABI 解析与上表一致（`"C"` 与未标注取目标默认，`win64`/`efiapi` 归 Microsoft x64，`sysv64` 归 System V AMD64），每个函数与每个直接调用点按有效 ABI 发射序言/参数读取/实参落位/影子空间/返回；跨 ABI 直接调用时 Win64 调用方在调用点保存/恢复 `RDI`/`RSI`/`XMM6`–`XMM15`（Win64 保留而 SysV 易失），SysV 调用方调 Win64 被调方由 Win64 调用路径分配 32 字节影子空间与 spill 区；函数指针间接调用一律按目标默认 ABI，非默认 ABI 函数不得取址/当函数指针值（`address(f)` 与 `cast(function(...), f)` 报 `cannot use function '<name>' with non-default ABI '<label>' as a function pointer`）。C11 后端把 `Backend` 的方言维度与调用约定维度拆分为 `BackendAbi` 表（`backend_abi_win64` / `backend_abi_sysv`，与方言正交），`x64_ir.c` 单入口按函数/调用点标签选表发射；目标级宿主序列（`panic` 默认、`new`/`delete` 调分配器、I/O 内建、`emit_trap`）仍按目标默认 ABI。L2 自举前端由 S3（TC-0179）同步：语法（标签解析、可见性/属性组合、带标签声明/定义）、语义（`unknown ABI '<值>'`、`extern ABI function cannot be private or package`、同签名冲突、两处取址拒绝）与诊断文案与 C11 逐字一致；codegen 以模块级单一显式配置 `g_default_abi`（入口 `set_default_abi`/`get_default_abi`，有效 ABI 解析：`DEFAULT`/`C` → `g_default_abi`、`WIN64`/`EFIAPI` → Win64、`SYSV64` → SysV）分派：被调侧 SysV 参数读取（GP `rdi/rsi/rdx/rcx/r8/r9`、FP `xmm0..xmm7` 独立计数、`i128` 两 GP 或 16 字节对齐入栈、`String`/聚合沿用 L2「源地址 + 本地槽 `__matum_mem_copy`」约定、隐藏 sret 占 `rdi`、方法 `self` 占下一 GP、栈参 `[rbp+16+…]`、`#[naked]` 不生成参数读取）；调用点 SysV 分支（实参先落到函数帧临时槽再按 GP/FP/stack 落位、`i128` 两 GP、溢出入栈无影子空间且 16 字节对齐，Win64 调用方直接调 SysV 被调方先 `push rdi`/`push rsi`/`sub rsp,160`/`movdqu [rsp+16k], xmm6..xmm15`、返回后逆序恢复）。**已登记偏差（模型 C，ADR-0053 决策 11，2026-12-27 用户裁定）**：L2 沿用既有 Win64 代码生成模型（`--target=linux-x64` 经 `convert_masm_to_linux` + shim），故 `g_default_abi` 本轮显式取 Win64——`DEFAULT`/`"C"` 在 L2 各目标下均解析为 Win64，与上表「目标默认」（Linux 目标 `"C"` = SysV）不同；该偏差作为显式配置登记于 ADR-0053 决策 11 与 `status.md` 未验证面，L2 对 Linux/GCC 互操作不宣称，L2 Linux 原生 SysV 默认另立切片。`--target=8086-rom` 编译期拒绝（§11）。

## 4. 类型与布局契约

| 类型 | 大小 | 对齐 | 说明 |
| --- | --- | --- | --- |
| `i8`/`u8`/`bool`/`byte`/`char` | 1 | 1 | 窄类型在运算中提升到 `i32` |
| `i16`/`u16` | 2 | 2 | 同上 |
| `i32`/`u32` | 4 | 4 | `int` 是 `i32` 的别名 |
| `i64`/`u64`/`usize`/`isize`/指针 | 8 | 8 | `usize` 宽度随目标平台（x86-64 为 64 位） |
| `i128`/`u128`（TC-0164 / ADR-0050） | 16 | 16 | 双 64 位字补码（low@0、high@8，IR 以平台无关双字与宽标志表达）；x64 栈槽 16 字节、按 16 对齐；支持 `+ - * / % & \| ^ << >>`、比较、一元 `- ~ !`、`i64`/`u64`/窄整型互转、全局/数组/指针间接访问与 Win64/SysV 传参返回；128 位与浮点互转显式诊断拒绝；8086-rom 目标编译期拒绝 |
| `f32`/`f64` | 4 / 8 | 4 / 8 | IEEE 754 binary32/binary64 |
| `String` | 16 | 8 | `{ptr, len}` 胖指针，非 NUL 结尾（ADR-0008）；扩容经 `call realloc`（ADR-0027）；`s.as_str(): str` 零拷贝借用视图（ADR-0065 S2） |
| `str`（ADR-0065 / TC-0278、TC-0279） | 16 | 8 | 零堆、不可变 UTF-8 借用视图（`TYPE_STR = 22` / `TY_STR() = 20`）；`x64-freestanding` 下字面量直接落 `.rdata`、零 `malloc`/`realloc`/`free` 引用；`hosted` 下仅显式期望 `str` 时产出零堆 `.rdata` `str`（否则保持 `String`）。禁与 `String` 隐式互转、禁修改、禁直接下标 `s[i]`；逃逸检查复用 M3c B1 文案（`reference type cannot be stored in struct field '<field>'` / `reference type cannot be used in global variable '<name>'`）。C11 `str.len` 读偏移 `+8`；L2 因 `AST_STRING()` 返回 NUL 结尾 `.rdata` 指针，`str.len` 内联发射零堆 NUL 扫描循环；`8086-rom` 显式拒绝 |
| `rune`（ADR-0065 / TC-0278、TC-0279） | 4 | 4 | 独立无符号 Unicode 标量值（`TYPE_RUNE = 23` / `TY_RUNE() = 21`）；与 `i8`/`u8`/`i32`/`u32`/`char` 禁隐式互转与算术混用，允许比较与显式 `cast`。S2 支持单引号字面量（如 `'a'`、`'\n'`、`'\u{4E2D}'`、`'中'`），词法期严格校验 RFC 3629 与标量域 `U+0000..=U+D7FF` / `U+E000..=U+10FFFF`，非法统一报错 `invalid unicode scalar value in rune literal`；`8086-rom` 显式拒绝 |
| 数组 `T[N]` | `N × size(T)` | 按元素对齐 | 下标从 0 起，无运行期边界检查 |
| `struct` | 字段顺序累加 | 按最大字段对齐 | 值类型，无方法、无继承 |
| `union`（ADR-0068 / TC-0286） | `align_up(max(字段大小), total_align)` | `max(字段对齐)`（或 `#[packed]` 下 1，叠加 `#[align(N)]`） | 原生非标签联合体，所有字段偏移恒为 `0`，支持泛型 `type Name(T) = union { ... };`。禁止空 `union`、继承、`never`/`String`/`linear`/非逃逸引用视图（`ref`/`mut ref`/`Slice`/`Str`）字段；Q1=A：写字段与整体拷贝安全（写任意字段即置 `DI_INIT`），仅读取字段须在 `unsafe` 块或 `unsafe function` 内 |
| `class` | 同 struct + 单继承前缀布局 | 同上 | 值类型语义；`new` 返回 `pointer(Class)` |
| `enum`（tagless，FR-12） | 4 | 4 | 有符号整数，`to_number` 转 `int` |
| `enum`（带负载，ADR-0037 / TC-0126） | `align_up(4, P_align) + union_size`，按总对齐向上取整 | `max(4, P_align)` | 判别位 `i32` 置于偏移 0；负载区从 `align_up(4, P_align)` 起，为各变体负载类型的 union（`P_align = max(各负载对齐)`，`union_size = max(各变体按自身对齐顺序累加的大小)`）；无负载变体负载区为 0，退化为 tagless；`to_number` 只读判别位 `i32`；构造 `Enum::Variant(args)` 发射「判别位 `IR_STORE` + 按布局偏移逐个 `IR_STORE_IND`」（L2 为直接寄存器/栈槽写入），先零化整个槽位；编译期确定，无堆、无 RTTI |
| `function(T1,...): R`（ADR-0026） | 8 | 8 | 指针宽度的受限函数值；只为类型位置，不捕获环境；`R` 允许基础标量、`struct` 名与 `pointer(T)` 复合类型（双前端同口径，TC-0111）；v1 禁止嵌套函数类型/可变参数/`type` 别名/重载自动消歧；可与 `pointer(byte)`/`pointer(u8)` 显式 `cast` 往返，8086-rom 显式拒绝 |
| `match` 模式匹配（ADR-0038 / TC-0127） | 无运行期布局（纯降级） | 无运行期布局 | 语法 `match <枚举变量> { <Variant>(<bind>...) => <expr>, ... , _ => <expr> }`，可作表达式或带 `;` 语句；仅支持枚举变量 scrutinee（局部/全局/形参），臂支持变体模式、可选标量负载绑定（`_` 忽略）、通配 `_`（必须最后且无绑定），尾随逗号允许；纯降级为判别位 `i32`（偏移 0）比较链 + 按负载布局读取标量负载到隐藏局部，臂结果写入隐藏结果槽，无新 IR 指令、无闭包/高阶/动态分派；S2 限定绑定与臂结果为标量（整数类臂按最宽字节统一，其余类型须一致），聚合负载绑定/聚合结果报错。诊断（双前端逐字一致）：`match requires an enum variable`、`match requires at least one arm`、`wildcard arm must be last in match`、`wildcard arm cannot have bindings`、`enum '<E>' has no variant '<V>'`、`duplicate match arm for variant '<E>::<V>'`、`enum variant '<E>::<V>' expects <N> binding(s), got <M>`、`duplicate binding '<B>' in match arm`、`match binding of aggregate payload is not supported`、`non-exhaustive match: missing variant '<E>::<V>'`、`match arm result type must be scalar`、`match arm type mismatch: expected '<T>', got '<T2>'`；8086 直出后端报 `match is not supported on target 8086-rom` |
| `?` 错误传播（ADR-0039 / TC-0128） | 无运行期布局（纯降级） | 无运行期布局 | 后缀运算符 `expr?`，绑定到完整后缀表达式链，优先级高于一元 `-`/`~` 与所有二元运算符。要求 `expr` 为变体集恰为 `{Ok, Err}`（各 1 个负载）的带负载枚举，当前函数返回同形状 `Result(_, E_fn)`，`T`/`E` 均为标量且 `E == E_fn`。纯降级为「求值到隐藏临时槽 → 判别位 `i32` 与 `Err` 实际判别值比较 → `Err` 写 sret 返回槽、按 LIFO 执行 `defer` 后早退返回 / `Ok` 读负载继续」，无新 IR 指令、无 unwinding/helper。诊断（双前端逐字一致）：`'?' operator requires a Result type`、`'?' can only be used in a function returning a Result`、`'?' cannot propagate error '<E>' into function returning '<E_fn>'`、`'?' on aggregate payload is not supported`、`'?' is not allowed inside a defer block`；L2 8086 直出后端报 `'?' is not supported on target 8086-rom` |
| `errdefer` 错误早退清理（ADR-0058 / TC-0260） | 无运行期布局（纯降级，零 Drop Flag） | 无运行期布局 | 语法 `errdefer <stmt>` 或 `errdefer { <stmt>* }`，仅允许出现在返回类型为 `Result` 形状（`{Ok, Err}` 各 1 负载）的函数体内；与 `defer` 共享同一条 LIFO 注册栈（项标记 `DEFER_ALWAYS` / `DEFER_ON_ERR`）。路径 A（块正常退出、`break`/`continue`、显式 `return Ok(...)`）零指令跳过 `DEFER_ON_ERR`；路径 B（后缀 `?` 命中 `Err` 早退、显式 `return Err(...)`）按 LIFO 执行全部 `DEFER_ALWAYS` + `DEFER_ON_ERR`；路径 C（动态 `Result` 变量返回）读取 `sret` 偏移 0 的 `i32` 判别位与 `Err` 实际判别值比较分派。注册时同步静态扫描块体，禁止 `return`、`?` 与跳出该 `errdefer` 块的 `break`/`continue`；L2 8086 直出后端显式拒绝 |
| `linear` 线性资源（ADR-0059 / TC-0261） | 无运行期布局（纯前端静态约束，零 Drop Flag） | 无运行期布局 | 关键字 `TOK_LINEAR` / `TK_LINEAR`，支持 `linear struct` / `linear enum` / `linear type Name[T] = struct`；C11 在 `StructDef.is_linear` / `EnumDef.is_linear` 承载元数据，L2 复用 `AstNode.flags` 位 `EF_LINEAR = 262144`。顶层 `check_linear_decls` 校验聚合传染性与禁存线性全局变量；固定数组自动继承线性性。在 `check_definite_init` 骨架上扩展为三态（`0=Uninit`、`1=Init`、`2=Consumed`）并联动 `defer_c`/`errdefer_c` 消费终点与 `loop_limit`。跨 `unsafe` 边界原语 `linear_into_raw` / `linear_from_raw` 生成 0 条额外机器指令 |
| 借用独占检查、R1 与内置借用视图（ADR-0060 M3b/M3c / TC-0265、TC-0266、TC-0267） | 无运行期布局（纯前端静态检查，零运行时开销；`Slice`/`Str`/`RawSlice`/`RawStr` 同为 16 字节 `{ptr/data, length}` 胖指针） | 无运行期布局 | C11 `src/ir/irgen.c` 与 L2 `compiler/src/sema_mem.mtm` 同构实现 `check_borrow_xor`：函数内最小 CFG（`if/else`、`while`、`match`、`return`、`break`、`continue`）、4×30-bit（120 origins）bitset 后向活跃度 `in_live`/`out_live` 与逐 loan 预掩码单调前向可达性 `in_hold`/`out_hold`；`BxPlace` 按 `root(.field)*`（深度上限 4）判定非重叠字段拆分（`s.a` vs `s.b` disjoint，`s` vs `s.a` 与 `a[i]` overlapping）；`borrow`/`borrow_mut` 支持 `AST_FIELD_ACCESS`；自动解引用字段访问发出 `BX_EV_USE_ORIGIN(root)`；跟踪 `orig_is_linear` 与 `BX_EV_CONSUME_LINEAR` 实现借用期线性消费冻结；同次调用实参两两检查重叠别名；R1 校验返回 `ref(T)`/`mut ref(T)` 须有引用形参并在调用点经 `BX_RES_CALL_DEPS` / `BX_EV_ADD_LOAN` / `BX_EV_ADD_SUBSET` 传递全部输入借用。M3c（TC-0267）：将 `Slice` / `Slice(T)`（修饰名 `Slice__T<hex>`）/ `Str` 纳入 B1 非逃逸（禁入结构体字段与全局变量）与安全函数 R1（`!is_unsafe` 时须至少含一个引用或视图形参，`unsafe` 裸指针→视图构造豁免），并精确排除 `RawSlice` / `RawSlice(T)` / `RawStr` POD 类型 |
| `MaybeUninit(T)` 与确定性初始化收紧（ADR-0061 M4a / TC-0268） | 与 `T` 同尺寸同对齐（`type MaybeUninit(T) = struct { value: T; };`，零额外判别位或 Drop Flag） | 与 `T` 同尺寸同对齐 | `src/lib/core.mtm` 提供零开销 `MaybeUninit(T)` 布局定义（注：因现有泛型解析器要求类型实参为具体类型，按 ADR-0061 决策 1 实现注记暂不附加泛型体内的嵌套 `MaybeUninit(T)` 辅助函数）；C11 `src/ir/irgen.c` 与 L2 `compiler/src/sema_mem.mtm` 的 `check_definite_init` 维护 `in_unsafe` 深度（函数 `is_unsafe` 初始 1，`unsafe` 块增减），按策略 A 禁止安全区 `address(uninit)`、`unsafe` 内放行并保守置 `Init`；普通 `struct`（≤64 字段）按位掩码逐字段追踪（`if`/`match` 汇合取交集），嵌套字段路径按顶层字段置位/校验，未完整赋值前禁止整体读取/返回/按值传参/整体 `borrow` 与读取未赋值字段；`MaybeUninit` 局部变量按合法未初始化容器以 `DI_INIT` 入表 |
| `trait` 声明与参数化 `Result(T,E)`（ADR-0034 / ADR-0035） | 无运行期布局 | 无运行期布局 | 语法 `trait Name { function m(...): R; }`：第一个参数隐含为「实现类型」（不写 `Self`），方法签名以分号结尾无函数体；实现方以普通函数提供签名匹配的实现；泛型函数类型参数表用 `A: TraitName` 标注约束，`irgen` 建 trait 签名族注册表并在单态化时校验具体类型提供「声明签名前补实现类型参数」后完全匹配的函数；v1 仅静态单态化分派，实例符号沿用 `__T<hash>`，调用点解析为具体实现的直接 `call`，无虚表/RTTI/`call.indirect`；`Result(T,E)` 用 ADR-0028 参数化 struct 别名表达（错误码暂用 `i32`）；动态擦除不在 v1（须先复审 ADR-0028）。第一刀已实现 trait 声明/约束/校验/静态分派；第二刀（TC-0122）补全 `Allocator` 完整签名族（`alloc_raw` + `free_raw`/Sized Free）校验、重复 trait 名诊断与纯用户态 `Arena` 参考实现样例（单文件测试夹具）；第三刀（TC-0125）落地 `alloc` 层标准库模块 `src/lib/alloc.mtm`（`module alloc;`，导出 `Result(T,E)` 参数化别名、`Allocator` trait、`Arena`/`ArenaState` 参考实现与显式分配器容器 `VecCore`，`vec_init`/`vec_push`/`vec_deinit` 显式携带分配器参数；容器名 `VecCore` 规避 prelude `class Vec` 的全局结构体注册表字段覆盖，见 BUG-036），未显式传入分配器却调用需分配的 `alloc` 层泛型 API 报 `compile_error`（`cannot infer type arguments for generic function`）；S1 带负载枚举已由 TC-0126 双前端落地（ADR-0037），`Result(T,E)` 迁 `core` 推广留待 S4（跨模块 trait 实现缺口 BUG-031 已修复，导出泛型跨模块实例化缺口 BUG-032 第一例已由 TC-0124 修复） |

**契约**：`size(T)` 与字段偏移在降级阶段一次算定并写入 IR，发射阶段不得重算（I-03）。

**struct/class 布局模式与属性契约（ADR-0049，TC-0161 已落地）**：

| 项 | 契约 |
| --- | --- |
| 布局模式 | `#[layout(C)]`（字段自然对齐，min 1、max 字段对齐，嵌套非 packed struct 字段的字段对齐取子 struct `total_align`）；`#[layout(packed)]`（字段对齐全 1，偏移连续，`total_align = 1`）；`#[layout(auto)]`（仅对自有字段按对齐降序稳定排序，其余同自然对齐）；裸默认 `LAYOUT_DEFAULT`：字段对齐规则与 `#[layout(C)]` 一致（C11 原「字段最小 4、总对齐 8」取消，BUG-061 修复），C11 与 L2 mode 0 均保留 `size_of` 最小 8（`align_of` 取实际最大字段对齐，如仅 `u8` 字段时 `align_of=1, size_of=8`）。L2 `#[layout(C)]` 既有 min size 8 分支保持现状 |
| `#[packed]` | 无括号属性，完全等价 `#[layout(packed)]`，共用布局模式槽；多个布局模式属性同声明时按源码顺序后写覆盖先写。只能修饰 `struct`/`class`（含 `public`/`package`/`private` 前缀） |
| `#[align(N)]` | N 必须为单个整数字面量且 N ∈ `{1, 2, 4, 8, 16}`；只能修饰 `struct`/`class`（含可见性前缀），可与 `#[layout(...)]`/`#[packed]` 叠加，可多次写时后写覆盖先写。字段偏移按基础布局规则不变（非 packed 下子 struct 的 `total_align` 若被 `#[align(16)]` 抬高，外层该字段字段对齐同步取 `total_align` ≤ 16）；`total_align = max(base_total_align, N)`，`size_of` 向上补齐到 `total_align` 整数倍（随后应用该模式的最小 `size_of` 下限），数组元素步长即该 `size_of` |
| 变量真实地址对齐（BUG-062，x86-64） | 对 `align_of(T) = A`（A ∈ {1,2,4,8,16}）的 struct/class：C11 局部栈槽（`slot_add`/`slot_add_reusable`，A=16 不复用 8 对齐 pool）与 L2 `add_local_ex` 在分配前按 A 对齐栈偏移（依赖序言后 `rbp ≡ 0 mod 16`）；全局 struct/struct 数组在 `.data` 与 BSS 符号标签前发射数据段对齐伪指令（MASM/Tatum `ALIGN A`，仅 A ≥ 2 时输出，GAS 后端对应数据对齐指令）；由 `size_of` 为 `total_align` 整数倍保证数组元素与（非 packed）嵌套字段地址满足 `% A == 0`；`new` 堆对象依赖 `malloc` 16 字节对齐。8086-rom 只保证布局元数据一致，不承诺 16 位存储地址对齐；N > 16 不在 v1 |
| L2 内部编码 | `AST_STRUCT_DECL` 的 `sp.flags`：bits 0..1 `layout_mode`、bit 2 `must_use`、bits 3..4 `vis`、bits 5..6 函数 `naked`/`interrupt`、bit 7 `is_cls` 不变；bits 8..10 存 `align_code`（0=无，1..5 对应 1/2/4/8/16）。所有 struct `flags` 读取点按掩码取位，`mono_inst_struct` 经 `flags` 克隆继承 `align_code` |

**外部数据符号声明契约（ADR-0047，Accepted，TC-0162 已交付 S1+S4、TC-0168 已交付 S2 双前端实现）**：

- 语法：`[export | public] [#[linker_symbol]] extern let [immut] name: type;`。只允许顶层，函数内报 `extern let is only allowed at top level`；禁止 `= expr`（报 `extern let cannot have an initializer`）；必须写 `: type`，且类型大小/对齐在本单元可计算。`#[linker_symbol]` 挂非 `extern let` 报 `linker_symbol attribute must precede an extern let declaration`。
- 名称与冲突：保留原始链接名（不追加模块前缀、不受 `mangle_global` 改名），可见性沿用模块规则；同一单元/跨模块同名同类型且只读性/纯地址性一致的声明幂等去重，否则报 `conflicting types for extern variable '<name>'`；与定义性 `let` 同名报 `duplicate global variable '<name>'`。
- `unsafe` 边界（ADR-0032）：声明本身可在安全顶层书写；读取、写入、传给 `volatile_*`/`atomic_*`、以及 `address(name)` 取址均必须在 `unsafe` 块或 `unsafe function` 内，否则报 `accessing extern variable '<name>' requires an unsafe block or function`。
- S2 只读与纯地址语义（TC-0168，对齐 ADR-0033 的 `immut` 与 ADR-0047 D7 S2）：`extern let immut name: type;` 静态禁止写入（直接赋值、经 `address()` 别名写透、`volatile_write`/`atomic_*` 写均报 `cannot write to immutable extern variable '<name>'`），允许读与 `address()`；`#[linker_symbol] extern let name: type;`（可叠加 `immut`）静态禁止直接读写符号值（报 `linker symbol '<name>' is address-only and cannot be read or written`），只允许 `address(name)` 取址，取址后经 `pointer(T)` 访问所指向内存仍合法；后端发射与 S1 完全一致。
- 调用约定：只占用全局数据符号命名空间，不经过 `extern function` 的函数签名/按值 struct 返回限制；x86-64 访问按符号地址做普通 load/store/`lea`，Windows COFF64 直接 `EXTERN` 符号，Linux/Atalanta ELF64 RIP-relative。

**裸机调用与参数约束补充**：`extern let` 不生成函数调用约定，直接生成内存引用；后端为外部数据符号选择宽度时仅依据声明类型的字节大小（1/2/4/8 → `BYTE/WORD/DWORD/QWORD`，其他聚合/数组 → `BYTE` 且访问用 `lea` 地址）。

## 5. 命名与符号契约

| 场景 | 规则 | 示例 |
| --- | --- | --- |
| 模块顶层符号 | `<规范化模块名>__<原名>`；模块名中 `.`/`-` 等替换为 `_` | `math.mtm` 的 `add` → `math__add` |
| 根模块 | 不改名（保证 `main`、`print` 稳定） | `main` |
| 用户函数与重载 | `mangle_func(name, is_user, overloaded, index, is_plain_extern)` 决定；重载按参数模式区分 | 由 `Backend.mangle_func` 实现 |
| 全局变量 | `mangle_global` | 由 `Backend.mangle_global` 实现 |
| 泛型实例符号（ADR-0028） | 沿用 `<模块>__<原名>`，泛型实例追加 `__T<hash>`；`hash` 为类型实参规范串（各实参规范名以 `,` 连接）的 FNV-1a 32 位、8 位小写十六进制，确定、无路径、无时间戳 | `core.mtm` 的 `id[i32]` → `core__id__T<8hex>` |
| 字符串/浮点字面量 | 独立标签 `matum_strN` / `matum_fltN` | 不与数组扩容耦合（避免指针失效） |
| 标签 | `matum_L<N>`，函数内全局递增 | `matum_L42` |
| 带 `extern "<abi>"` / `#[export_name]` 的定义（ADR-0053） | 链接名优先级：`#[export_name]` 显式名 → 带标签定义源函数名（如 `extern "C" function foo()` 导出 `foo`）→ 默认 `mangle_func`；绕过模块前缀与方言 mangle 并始终 `PUBLIC`/`global`；跨模块调用按同一链接名发射（ADR-0053 决策 3） | `extern "sysv64" function sysv_sum6(...)` 的汇编标签与 `call` 目标均为 `sysv_sum6` |
| 分配器保留符号（ADR-0027） | `malloc`/`realloc`/`free` 不参与名字改编，未 mangled、可 PUBLIC | `malloc`/`realloc`/`free` |
| 静态单态化分派实例（ADR-0034 / ADR-0035） | 泛型函数实例符号沿用 ADR-0028 规则 `<模块>__<原名>__T<hash>`（类型实参规范串 FNV-1a 32 位）；trait 方法调用在 `irgen` 单态化后解析到具体实现函数，发射阶段只见直接 `call`；不引入 vtable/RTTI/运行期分派符号 | `consume__Tf22a6288` 内 `call alloc_raw(a, n, 8)` |

**静态分配契约（ADR-0034 / ADR-0035）**：ADR-0034 已 `Accepted`，v1 冻结 `Allocator` trait + 静态单态化分派；`malloc`/`realloc`/`free` 保留符号在 win64 宿主继续作兼容实现（见 ADR-0027，已 `Superseded` 其静态契约部分）。ADR-0035 第一刀（TC-0116）已落地 `trait` 声明、`A: TraitName` 约束、`irgen` 签名族注册与静态一致性校验、静态单态化分派为直接 `call`（C11 与 L2 双前端一致，固定点 12 模块 SHA256 一致）；分派在 `irgen` 一次消解为具体实例，发射阶段只见具体调用，IR 与平台代码不得出现虚表/寄存器/汇编方言。动态擦除（`ptr + vtable`）不在 v1，须先复审 ADR-0028。第二刀（TC-0122）已落地 `Allocator` 完整签名族（`alloc_raw` + `free_raw`/Sized Free）校验与重复 trait 名诊断，并交付纯用户态 `Arena` 单文件参考实现样例；第三刀（TC-0125）已落地 `alloc` 层标准库模块 `src/lib/alloc.mtm`（`module alloc;`，导出 `Result(T,E)` 别名、`Allocator` trait、`Arena`/`ArenaState` 参考实现与 `VecCore` 容器），容器操作显式携带分配器参数，未显式传入分配器却调用需分配的 `alloc` 层泛型 API 报 `compile_error`；`Result(T,E)` 推广（跨模块）尚未实现，由后续切片交付。

**堆钩子契约（ADR-0027）**：`malloc`/`realloc`/`free` 为语言运行期分配器保留符号，不参与 `<模块>__<原名>` 名字改编、未 mangled、可 PUBLIC。`new T` 接线为 `call malloc(size(T))`（随后构造），`delete p` 接线为 `call free(p)`，`String` 扩容接线为 `call realloc(p, new_cap)`；`realloc(null, n) ≡ malloc(n)`、`free(null)` 为 no-op。`x64-freestanding` 下后端不发射宿主桩，改发射对未 mangled 符号的引用，由用户顶层同名函数或 `extern` 声明 + 外部对象提供；当前编译单元未定义也未 `extern` 声明对应分配器即报 `compile_error`（文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`）。win64 宿主目标仍发射 `GetProcessHeap`/`HeapAlloc`/`HeapReAlloc`/`HeapFree` 桩；8086-rom 维持 FR-28 显式拒绝，不新增 16 位堆钩子。

**跨单元泛型模板可见性（TC-0124 / BUG-032）**：L2 分单元编译时，泛型模板只存在于定义单元；调用方单元要实例化就必须能看见模板。契约固定为：主驱动在收集阶段登记每个输入单元的设备（`src` / token / AST，仅含泛型节点者入表），编译某单元时把它**直接导入**的、含泛型节点的依赖单元 AST 合并进当前 `pool`（追加 token、source 与节点，且按字段语义重定位索引），随后沿用既有 `mono_expand` 在调用点完成实例克隆与符号改写，实例仍在**调用方单元**发射，符号规则不变。合并后须用依赖函数在池中的 `FUNC_DEF` 节点刷新外部函数表的返回签名（返回 struct 下标/指针深度/类型标签/元素尺寸），否则返回参数化类型的跨单元调用会丢失 sret 约定。范围限制：只做直接依赖一层的模板合并（模板体内再调用其它单元的泛型另计）；清单模式按模块级依赖边（`mono_imp_add_dep`）登记，无清单模式按输入单元下标登记；不读 `.mtmi`、不引入链接期元数据交换。

## 6. 诊断契约

| 项 | 约定 |
| --- | --- |
| 通道 | 错误写 stderr，正常输出写 stdout（自举前端的诊断仍走 stdout，差异见 `05-high-level-design.md` §3） |
| 格式 | `<文件>:<行>[:<列>]: error: <原因>`。一级一级降级：无列号时 `<文件>:<行>: error: …`；无源位置时 `error: …` |
| 最小字段 | 文件路径、行号、原因描述（中文为主，可含英文标识符）；只有确实没有源位置的工具链/命令行错误才允许省略前两项 |
| 出口 | 统一经 `src/utils.c` 的 `diag_error(file, line, col, fmt, ...)`；一处拼前缀，避免各阶段各写一套 |
| 退出码 | 成功 0；任何编译失败 1；`--help` 0 |
| 变体 | 词法/语法/语义（符号、类型、重载、模块可见性）/内联汇编五类，文案片段被 `compile_error` 用例断言；行号可用时断言里带上 `文件名:行:` |
| 分配器契约诊断（ADR-0034 / ADR-0035） | 已实现（第一/第二/第三刀，文案被 `tests/allocator/` 断言）：缺实现或签名不匹配 `type '<T>' does not implement trait '<Trait>': missing '<method>' with matching signature`；trait 方法带函数体 `trait method cannot have a body`；trait 名当类型 `trait '<Name>' cannot be used as a type`；重复 trait 声明 `duplicate trait '<Name>'`；非法的 trait 约束标注 `expected trait name after ':'`；未显式传入分配器却调用需分配的 `alloc` 层泛型 API `cannot infer type arguments for generic function`。`match` 模式匹配诊断（ADR-0038 / TC-0127）已实现（文案见 §5 类型布局表 `match` 行，被 `tests/generics/err_match_*` 断言）；未实现：`Result(T,E)` 迁移相关诊断与 `?` 传播诊断；freestanding 下未定义/未 `extern` 声明分配器沿用 ADR-0027 文案（含 `malloc`/`free` 关键词）至迁移 ADR 改变语义 |
| 布局属性诊断（ADR-0049 / TC-0161） | 已实现，双前端同一文案片段：`align attribute requires N to be a power of two between 1 and 16`（N=0、非 2 的幂、N>16、负数、浮点或标识符等非 N 整数字面量）；`align attribute must precede a struct or class`（`#[align(N)]` 修饰 function/extern/let/enum/type/module 等非 struct/class 目标）；`layout attribute must precede a struct or class`（`#[packed]` 或 `#[layout(...)]` 挂错目标，沿用既有文案）；未知属性仍为 `unknown attribute '<name>'` |
| `cfg` 条件编译属性诊断（ADR-0056 / `FR-37`，已实现，`TC-0214`） | 已实现，双前端同一文案片段，被 `tests/cfg/` 断言：以下英文文案模板（`<name>`/`<value>`/`<key>` 原文插值并带英文单引号）：裸 `#[cfg]` 报 `cfg attribute requires a predicate in parentheses`；未知谓词名报 `unknown cfg predicate '<name>'`；已知键值不在合法集合报 `invalid value '<value>' for cfg predicate '<key>'`；键值语法错报 `cfg key predicate expects a string value`；算子参数/括号/尾逗号结构错报 `invalid cfg predicate operator arguments`；顶层逗号并列谓词报 `top-level cfg predicate cannot be a comma list; use all(...) or any(...)`；非 v1 白名单挂载位置（含未激活项起始 token 非法）报 `cfg attribute must precede a top-level declaration or import`；未激活项扫描至 EOF 未闭合报 `unclosed cfg-excluded item`，多余闭合括号报 `unexpected closing bracket in cfg-excluded item`。行号取 `cfg` 属性名 token 行 |
| `extern let` 诊断（ADR-0047，已实现，TC-0162 / TC-0168） | 函数内局部声明：`extern let is only allowed at top level`；带初始化式：`extern let cannot have an initializer`；`unsafe` 外读写/取址：`accessing extern variable '<name>' requires an unsafe block or function`；8086-rom 目标：`extern let is not supported on the 8086-rom target`；同名类型冲突：`conflicting types for extern variable '<name>'`；与定义 `let` 同名：`duplicate global variable '<name>'`；S2 只读写入（含别名写透）：`cannot write to immutable extern variable '<name>'`；纯地址符号直接读写：`linker symbol '<name>' is address-only and cannot be read or written`；属性误挂：`linker_symbol attribute must precede an extern let declaration`（测试断言逐字锁定） |
| `panic` 与 `#[panic_handler]` 诊断（ADR-0051，已实现，TC-0172） | 双前端同一文案片段，被 `tests/panic/` 断言：属性误挂 `panic_handler attribute must precede a function`；非 `unsafe` 处理器 `'#[panic_handler]' function must be declared 'unsafe function'`；签名不符 `'#[panic_handler]' function must take exactly one String parameter and return void`；重复 `duplicate #[panic_handler] function`（挂第二个处理器声明处）；freestanding 缺处理器 `freestanding target requires a #[panic_handler] function`（挂 `panic` 调用点）；内建实参错误 `panic() requires 1 argument` / `panic() requires a String argument`；8086-rom 拒绝 `panic is not supported on the 8086-rom target`（挂调用点，先于 `String` 实参的通用诊断）与 `'#[panic_handler]' is not supported on the 8086-rom target`。hosted 默认行为为运行期向 stderr 写 `panic: <msg>` 加换行并以退出码 101 终止。已知位置边界：第二个处理器来自**另一个模块**时，L2 诊断只带当前文件行号故退化为无位置输出，C11 输出被编译文件路径加该处理器在源模块中的行号（两端诊断模块均为单文件路径模型）；manifest 多单元包的跨单元处理器可见性缺口见 BUG-070 |
| `#[export_name]` 与 `#[section]` 契约与诊断（ADR-0053 S1，已实现，TC-0177） | 仅可修饰顶层函数定义或顶层 `let` 全局定义；`#[export_name("SYM")]`（`^[A-Za-z_][A-Za-z0-9_]*$`，1–127 字节）绕过模块前缀与方言 mangle 并始终公开导出（`PUBLIC`/`global`），`--entry` 仍按逻辑函数名匹配；`#[section("NAME")]`（`^\.?[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z0-9_]+)*$`，1–127 字节，禁默认节名、连续点号 `..` 与尾随点号 `.`，TC-0180 对齐 Tatum TC-454）按用途发射 `section NAME(exec, alloc, align=16)` / `(write, alloc)` / `(nobits, write, alloc)`，切回默认节用方言默认指令。双前端同一诊断文案片段，被 `tests/abi/` 断言：非法名（含 `..` 与尾随 `.`）`invalid section name` / `invalid export_name`；默认节 `cannot use default section`；重复属性 `duplicate section attribute` / `duplicate export_name attribute`；错挂目标 `section attribute must precede a function definition or a global variable definition` / `export_name attribute must precede a function definition or a global variable definition`；可见性冲突 `export_name cannot be private or package`；节用途混用 `section '<name>' cannot mix code, initialized data, and uninitialized data`；重复导出符号 `duplicate exported symbol '<sym>'`；8086-rom 拒绝 `'#[section]' is not supported on the 8086-rom target` / `'#[export_name]' is not supported on the 8086-rom target` |
| `extern "<abi>"` 诊断（ADR-0053 S2/S3，已实现，C11 TC-0178 与 L2 TC-0179） | 合法标签外 `unknown ABI '<值>'`；带标签定义写 `private`/`package`：`extern ABI function cannot be private or package`；同签名声明/定义有效 ABI 冲突：`conflicting ABI for function '<name>'`；非默认 ABI 取址：`cannot use function '<name>' with non-default ABI '<label>' as a function pointer`（`<label>` 为 `C`/`win64`/`sysv64`/`efiapi` 源标签文本）；8086-rom 拒绝：`'extern "<abi>"' is not supported on the 8086-rom target`。文案片段被 `tests/abi/`（S2 8 条负例）逐字断言；S3（TC-0179）在同一套用例下 L2 自举前端逐字一致（含 8086-rom 先于属性检查拒绝）。 |
| 局部逃逸分析诊断（ADR-0032 / ADR-0033，已实现，TC-0181） | 语义检查阶段（C11 `src/ir/irgen.c` 的 `check_local_escape`、L2 `compiler/src/codegen_x64.mtm` 的同名 pass）对函数体做纯 AST 保守 may-escape 传播：收集本函数局部栈变量（含局部数组），`borrow`/`borrow_mut` 作用于局部变量/数组元素/结构体字段即标为局部来源，经 `let` 绑定、赋值与结构体字段赋值传播，任何 `return` 表达式命中即报 `cannot return a reference to a local variable`（挂 `return` 节点行号，双前端逐字一致）。参数与全局借用、局部借用仅在函数内使用、裸指针 `address(local)` 逃逸均不受影响；不引入 borrow checker、生命周期标注或独占性检查，不跨函数分析（函数调用返回值视为非本函数局部）。 |
| 确定性初始化与 `errdefer` 诊断（ADR-0058 / ADR-0061 M4a，已实现，TC-0260 / TC-0268） | C11 `src/ir/irgen.c` 与 L2 `compiler/src/sema_mem.mtm` 的 `check_definite_init` 在函数入口执行前向 CFG 检查（标量 `Uninit`/`Init`，普通 `struct` 字段级位掩码 ≤64 字段，仅拷贝快照防栈溢出）：标量严格遵守 `if/else`/`match` 交集、循环保守不提升与 `borrow`/`borrow_mut` 拦截；M4a 策略 A 收紧为安全区禁 `address(uninit)`（`unsafe` 内放行并置 `Init`）、`MaybeUninit` 容器豁免为 `DI_INIT`，并禁止未完整初始化 `struct` 整体读取或读取未赋值字段。双前端逐字一致诊断：`use of uninitialized local variable '<name>'`；`cannot take address of uninitialized local variable '<name>' outside unsafe block`；`'errdefer' can only be used in a function returning a Result`；`'return' is not allowed inside an errdefer block`；`'?' is not allowed inside an errdefer block`；`'break' cannot exit an errdefer block` / `'continue' cannot exit an errdefer block`；L2 8086 直出后端报 `'errdefer' is not supported on target 8086-rom`。 |
| `linear` 线性资源诊断（ADR-0059，已实现，TC-0261） | 双前端逐字一致诊断：`struct '<name>' contains linear field '<field>' and must be declared linear`；`enum '<name>' contains linear payload in variant '<variant>' and must be declared linear`；`use of consumed linear variable '<name>'`；`cannot overwrite unconsumed linear variable '<name>'`；`linear variable '<name>' is not consumed before scope exit`；`linear variable '<name>' has inconsistent consumption state across branches`；`cannot consume outer linear variable '<name>' inside loop`；`linear variable '<name>' is already consumed by defer` / `linear variable '<name>' is already consumed by errdefer`。`linear_into_raw`/`linear_from_raw` 在 `unsafe` 外调用沿用 ADR-0032 诊断拒绝。 |
| 借用 B1/G2/XOR/R1/视图诊断（ADR-0060 M3a/M3b/M3c，已实现，TC-0264/TC-0265/TC-0266/TC-0267） | 双前端逐字一致诊断：M3a（`reference type cannot be stored in struct field '<field>'`；`reference type cannot be used in global variable '<name>'`；`access to mutable global '<name>' requires unsafe block`）；M3b（`cannot mutably borrow '<place>' while it is already borrowed`；`cannot immutably borrow '<place>' while it is mutably borrowed`；`cannot access '<place>' while it is mutably borrowed`；`cannot assign to '<place>' while it is borrowed`；`cannot consume linear variable '<name>' while it is borrowed`；`cannot return reference without an input reference parameter`）；M3c 复用 B1 与 R1 诊断拦截 `Slice`/`Slice(T)`/`Str`（`RawSlice`/`RawSlice(T)`/`RawStr` 放行，安全函数返回视图须有引用或视图形参，`unsafe` 构造豁免）。 |
| 禁止 | 裸数字错误码；"error" 之后无定位信息；把警告当错误静默降级 |

样例行：

```
tests/basics/test_invalid_literal.mtm:3:11: error: invalid binary literal '0b102'
tests/class/test_class_err_new_unknown.mtm:2: error: new on unknown class
tests/asm/inline_asm_ptr.mtm:7: error: inline asm: 'ptr' is not part of the inline asm syntax
tests/modules/cycle_b.mtm:3: error: circular import
tests/depspec/registry_single.toml:6: error: invalid dependency spec 'registry:v1' for alias 'a': registry id must be of the form owner.name
tests/fetch/missing_dir.toml:6: error: dependency 'm': path '../checksum/nope' is not a directory
tests/fetch/checksum_mismatch.toml:6: error: checksum mismatch for 'local:../checksum/tree': expected 'sha256:000…', got 'sha256:c171…'
error: cannot read config file 'matum.json'
```

语义层的定位来源：`ASTNode` 带 `line` 字段（0 表示未知），parser 在构造节点时就地填行号——字面量、标识符、调用/`new`/字段访问/二元与一元运算这些「会报错」的节点在解析位置直接取值，不从后续 token 反推，避免行号错位。`irgen.c` 的诊断经 `irgen_error_at(node, msg)` 输出，节点行号为 0 时退化为 `<文件>: error: <原因>`（不猜行号）；源文件路径由 `codegen_set_source_path()` 从 `main.c` 传入。`ast.c` 的结构体注册（`unknown base struct`）用声明节点的行号，路径由调用方传入。

模块层的定位来源（TC-0017）：`AST_PROGRAM` 带 `module_line`（`module` 关键字所在行，0 = 未声明），供「重复模块名」定位；`AST_IMPORT` 节点带行号（`import` 关键字所在行），供「无法解析导入 / 循环导入 / 别名冲突」定位；引用解析类诊断（未知类型、未知符号、私有可见性、歧义重载）用引用处的 `stmt->line` / `node->line` / `method->line`，经 `src/module.c` 内各解析函数的 `line` 形参透传。**循环导入在发起导入的一侧报告**（报 `cycle_b.mtm:3`，不报被重新进入的 `cycle_a.mtm`），因为只有发起侧的文件/行号指向真正越界的那条 `import` 语句。

仍然没有位置的只剩程序级错误：配置/命令行/库搜索路径失败只有 `error: <原因>`（这类错误没有源文件），以及 `ASTNode` 未填充的节点（如 `AST_BLOCK`、程序根）行号为 0 时退化为 `<文件>: error: <原因>`。另有两类**故意不带行号**：`parse failed` 这类汇总行——它下面已经有一条带 `文件:行:列` 的详细诊断，汇总行再报一次位置只会重复；`canonicalize` 失败与内存不足——错误本身就发生在拿到位置之前。

未声明标识符（TC-0022 / BUG-013）：语义阶段就判定，报 `undefined symbol '<名字>'`，**不发出任何符号引用**。合法性判定看五种解析结果——全局变量 / 顶层数组 / 全局字符串 / 函数名 / 枚举常量——任一命中即放行；模块限定名在 `module.c` 改名之后才会进入 `irgen`，所以判定只见到改名后的名字，不会误杀合法导入。旧行为是把 `matum_g_<名字>` 交给 `ml64`/`link`（或自举前端静默发 `mov eax, 0`），错误的位置与原因都指向下游工具，违反 NFR-05。同一类缺陷的另外两条入口本来就已覆盖：未声明**函数调用**报 `call to undeclared function '<名字>'`，对未声明对象的**字段访问**报 `unknown field in field access`。

## 7. 命令行与库搜索契约

### macOS x86_64 hosted 平台契约（ADR-0054）

宿主为 macOS x86_64（Darwin）时，`src/platform/macos/` 提供平台层：汇编经 `tatum --syntax=tatum -f macho64` 产出 Mach-O 对象，由 `tatum-link` 链接为无扩展名可执行产物；入口按 Darwin 栈布局解析 `argc/argv/envp`，退出与 I/O 走 Darwin 系统调用（`0x2000000 + 类号`，出错进位标志 + errno），`src/lib/stdio_darwin.mtm` 由 `platform_stdio_file()` 返回；`compiler/` 包依赖的 Win32 surface 垫片在 Darwin 上以系统调用实现。C11 前端 CLI 不新增 `--target` 值（hosted 目标由宿主决定，ADR-0054 决策 5）；L2 自举前端新增 `--target=darwin-x64` 并在 Darwin 宿主默认选取（TC-0194，详见 `09-operations.md` §4 已知坑），既有 Windows/Linux 目标拼写与行为不变。`src/ir/` 不感知任何平台差异（I-02 / I-12）；测试按宿主能力断言且保持等价强度、禁止新增 skip；CI 在 `macos-15-intel` 上运行既有全量验证入口（TC-0198）。

### Atalanta 静态用户程序（ADR-0044）

`--target=x64-freestanding --object-format=win64` 选择 Tatum Win64 COFF 与 Win64 参数布局。
`--user-program` 生成 _start、sys_putstr、sys_exit 和只读字面量段。
入口按 argc、argv、envp 调用 main，保留栈上的 auxv。用户程序禁止外部符号及内联汇编。
`--format=kex` 通过 Tatum 链接器请求静态、无加载重定位的 KEX。使用 Tatum `--target=kex --image-base=0x8000000000 -e _start`；链接失败时返回错误。


```
matumc [options] <input.mtm>
  -o <file>            产物名（默认由输入名推导）
  -S                   只产汇编
  -c <file>            汇编输出路径
  -L, --lib-path <dir> 追加库搜索目录（可重复；值内可用 ; / : 分隔）
  --config <file>      从 JSON 读 lib_paths / lib_path
  --manifest <file>    校验受限 TOML 清单（ADR-0018）；只给此项时打印 name/id/version/deps 并退出 0
  --check-specs        逐条校验 dependencies 的 spec 语法（ADR-0019 D1，只解析不获取）；须配合 --manifest，每条依赖打印一行归一化 spec
  --lock <file>        校验 matum.lock v1 格式（ADR-0019 + ADR-0046 叶子取值域，只读不获取）；只给此项时打印包列表并退出 0
  --checksum <dir>     计算 Package 源树规范化摘要（ADR-0019 D3，纯本地，排除 . 段与 matum.lock，符号链接报错）；只给此项时打印 sha256:<hex> 并退出 0
  --verify-lock <file> 按 ADR-0043 D7 校验闭包与锁的条目集合、版本约束和 source；须配合 --manifest，只读已有清单，不获取、不写锁
  --resolve            按 ADR-0043 声明序 BFS 求解传递依赖闭包（无清单包视为叶子），求解依赖版本并只读打印（ADR-0042 三层：锁优先 → 约束求交 → 就高不就低），逐行输出 resolved=<alias> id=<id> version=<v> source=<key> checksum=sha256:<hex>，末尾汇总 resolved=<n>；须配合 --manifest，不写 matum.lock
  --fetch              按 ADR-0043 声明序 BFS 获取依赖闭包：实现 path:（ADR-0020 D1，原地引用不复制）、registry:（本地镜像 + 缓存，D2/D4）与 git:（仅 https://，外部 git.exe 克隆 + 缓存，D5），复算源树摘要并与 --lock 比对（D3）；须配合 --manifest
  --update-lock [<file>] 按 ADR-0045 D1–D4 与 ADR-0046 全量重写依赖闭包快照（缺省 <manifest 目录>/matum.lock；锁优先求解 → 逐包复算 checksum → 按 (name, version) 升序 → <file>.tmp-<pid> 校验读回后原子替换）；须配合 --manifest，不 fetch、不隐式联网，成功打印 updated=<n>
  --locked             按 ADR-0045 D5 做只读守卫：锁必须存在且与闭包一致，缺锁报 `no lock file present, run --update-lock first`，过期报 `lock file is out of date, run --update-lock`；不写锁、不获取；须配合 --manifest
  --frozen             按 ADR-0045 D6 做只读守卫：锁为唯一真相，不求解、不获取、不写锁；隐含锁必须存在（缺锁同 --locked），缺条目报 `no lock entry for '<id>'`；不可与 --update-lock / --resolve / --fetch 同用；须配合 --manifest
  --registry <dir>     指定 registry 本地镜像根（ADR-0020 D1；优先级 --registry > MATUM_REGISTRY > 配置 registry_root > 默认 <manifest 目录>/registry，不存在即报错不联网）
  --tokens|--ast|--ir|--ssa  打印中间表示（只针对输入文件）
  --target=8086-rom    发射 16 位实模式 ROM（ADR-0014，见 §11）
  --target=x64-freestanding  发射无宿主运行时的 x64 裸机代码（隐含 --no-runtime，ADR-0022）
  --no-runtime         跳过预置宿主库 stdio.mtm 的读取与合并（ADR-0022）
  --entry <symbol>     指定裸机入口符号（默认 kernel_main，ADR-0022）
  --verbose            详细输出
  --help               帮助
```

产物与中间文件（ADR-0052）：`-S`（含不带 `-c` 的默认派生，写出 `<输入>.asm`）、`-S -c <asm>`、与目标输出并给的 `-c <asm>`、`--manifest` 的模块 `.asm` / `.mtmi` 是调用方要的产物，按既有路径写出并保留。其余模式下驱动自己生成的汇编是中间文件：不写在源文件旁，也不留在输出目录；由平台层写入本次构建的临时工作目录（Windows 为输出目录下的 `.matum_masm_<pid>_<tick>`，8086-rom 为输出镜像旁的临时文件）并在任何退出路径（含汇编/链接失败）清理。含 pid 的临时路径不得进入任何产物，只允许出现在 `--verbose` 日志里。

搜索顺序（先匹配先赢）：`-L` > `MATUM_LIB_PATH` > `--config` > 内置默认（`src/lib`、`../src/lib`、`../../src/lib`、可执行文件旁 `src/lib`/`../src/lib`/`lib`）。显式 `MATUM_RUNTIME` 优先于搜索路径。

## 8. 预置库契约

| 项 | 约定 |
| --- | --- |
| 注入方式 | 根模块前拼接 `stdio.mtm`（及平台实现 `stdio_win.mtm` / `stdio_linux.mtm`）、`memory.mtm`、`buffer.mtm` 等预置源 |
| 符号归属 | 预置库进根模块，不改名，因此 `print`/`println` 等入口稳定 |
| 扩展方式 | 新库放 `src/lib/*.mtm`，按库名导入；不得修改根模块的命名规则 |
| 内存约定 | 拥有型容器必须 `init`/`deinit` 配对，禁止按值拷贝（`design/memory.md` §7.2） |
| 三层裁剪（ADR-0030） | 标准库分 `core`（无堆无 OS，8086-rom/x64-freestanding 可复用）/ `alloc`（显式分配器容器，`Allocator` 显式参数）/ `std`（OS 层宿主）三层；一律显式 `import`，无隐式注入；`src/lib/alloc.mtm` 为 `alloc` 层落地（`module alloc;`，导出 `Result(T,E)` 别名、`Allocator` trait、`Arena`/`ArenaState` 参考实现与 `VecCore` 容器），按库名 `import "alloc"` 导入 |
| 不可恢复错误入口（ADR-0051） | `panic(msg: String)` 是编译器内建而非库函数：不属三层标准库、不经 `import`、不隐式注入符号；hosted 默认行为由编译器内联发射，freestanding 的终止行为由用户 `#[panic_handler]` 提供（§2、§3、§6） |

### OS 原语层 `std.sys` 契约（ADR-0055，S1（上）/（下）已落地，TC-0211 / TC-0212）

| 项 | 约定 |
| --- | --- |
| 归口 | 平台无关 OS 原语面定义于 `src/lib/sys.mtm`（`module std.sys`）；`compiler/src/` 与用户程序只依赖该面，不新增 Win32 `extern`、不按宿主写平台分支 |
| 平台实现选择 | 平台层提供 `platform_sys_file()`（同 `platform_stdio_file()` 机制）返回 `sys_win.mtm` / `sys_linux.mtm` / `sys_darwin.mtm`；实现文件置于 `src/lib/`，沿用 `stdio_{win,linux,darwin}.mtm` 先例；平台实现内部可出现系统调用号、结构体布局、libSystem 符号与平台错误码，不得泄漏到公共 API 与 `src/ir/` |
| 原语域 | 进程参数、环境变量、文件打开/读/写/关闭、文件元数据/删除/移动/复制、目录创建/删除/枚举、管道、进程创建/等待/退出码/终止、标准句柄、时间与睡眠、进程退出、统一错误枚举（至少 `NotFound`/`AlreadyExists`/`PermissionDenied`/`NotEmpty`/`InvalidArgument`/`InvalidEncoding`/`Other`） |
| 文本编码 | 上层唯一表示 UTF-8（`ADR-0008`）；Linux/macOS 字节透传（macOS 不做 NFC/NFD 归一）；Windows 仅在 `sys_win` 内做严格 `UTF-8 ↔ UTF-16LE`（`MultiByteToWideChar`/`WideCharToMultiByte` + `MB_ERR_INVALID_CHARS`/`WC_ERR_INVALID_CHARS`，拒绝非法序列与孤立代理项，不静默替换）；进程创建按 `argv` 数组定义，不再经 `/bin/sh -c` 隐式解释 |
| 错误模型 | 平台错误码/errno 映射为统一错误枚举；不向调用方暴露 Win32 错误码数值与 errno 数值 |
| 进程参数与退出（S1（下），TC-0212） | `arg_count()`（含 argv[0]；平台不可用返回 0）、`arg_get(index, out_buf, cap)`（不写 NUL；`index<0`/`cap<0`/`out_buf==null`/缓冲不足/越界 `InvalidArgument`，取回字节非严格 RFC 3629 UTF-8 `InvalidEncoding`）、`process_exit(code)`（立即终止，不返回）、`enum StdStream { IN = 0, OUT = 1, ERR = 2 }` + `std_handle(stream)`（POSIX 返回 fd 0/1/2，Windows 走 `GetStdHandle`；枚举非法或取句柄失败返回 `-1`）。平台实现：Darwin libSystem `__NSGetArgc`/`__NSGetArgv`（`char***` 经 `pointer(i64)` 双级解引用）、`_exit`；Linux `/proc/self/cmdline`（文件内 `char[8192]` 缓存）与 `SYS_EXIT`；Windows `GetCommandLineW` 按 MSVCRT 引号/反斜杠规则解析、`WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS)` 严格转码、`ExitProcess` |
| 管道与进程创建（S1（下），TC-0212） | `pipe_create(fds: pointer(i64))` 写 `fds[0]`=读端、`fds[1]`=写端（`fds==null` → `InvalidArgument`）；Darwin 走 libSystem `_pipe`（裸 `pipe` 系统调用双寄存器返回不写用户缓冲，见 BUG-101），Linux `pipe2(fds, 0)`，Windows `CreatePipe` + `SetHandleInformation(HANDLE_FLAG_INHERIT)`，`open_file` 的 `CreateFileW` 用可继承 `SECURITY_ATTRIBUTES` 使句柄可被继承。`spawn_argv(prog, args, argc, cwd, std_in, std_out, std_err, out_proc)` 为 **argv 数组语义**（`args` 是 `argc-1` 个 NUL 结尾 UTF-8 参数顺序拼接的 blob，`argc>1` 时不可为 null；不隐式经 `/bin/sh -c`）；`spawn_shell(command, cwd, ...)` 为**显式 shell 语义**（POSIX `/bin/sh -c`，Windows `cmd.exe /d /s /c`；`command` 与 `cwd` 为 UTF-8 `String`，`cwd` 空串表示继承）。标准流目标：`IO_INHERIT = -1` 继承、`IO_NULL = -2` 重定向至空设备、`>= 0` 为具体句柄（POSIX fd / Windows HANDLE）；进程标识公共面统一 `i64`（POSIX pid / Windows 进程 HANDLE）。**Windows 命令行拼装**：`spawn_argv` 按 MSVCRT 规则——含空白/引号参数加外层 `"`，引号段内字面 `"` 转义为 `\"`、反斜杠按引号邻接加倍（BUG-104）；`spawn_shell` 的 `command` 尾巴按 `cmd.exe /d /s /c "<command>"` 原样包裹外层引号传递，**不经** MSVCRT 参数转义（`/s` 剥最外层引号后由 cmd 自行解析） |
| 进程同步与收口（S1（下），TC-0212） | `wait_process(proc, out_code)` 阻塞等待并写退出码（POSIX `waitpid`/`wait4`，EINTR 重试；正常退出 `(status>>8)&0xff`，被信号终止 `128+signo`；Windows `WaitForSingleObject(INFINITE)` + `GetExitCodeProcess` 原值）；`terminate_process(proc)`（POSIX `SIGKILL`，Windows `TerminateProcess`）；`close_process(proc)`（POSIX 空操作，Windows `CloseHandle`）；`proc<=0`/`out_code==null` → `InvalidArgument` |
| S1（下）入口校验与平台差异（TC-0212） | `sys.mtm` 统一校验并在平台调用前返回：`out_proc`/`prog` 非 null、`argc` 1..64、`argc>1` 时 `args` 非 null、标准流目标为 `IO_INHERIT`/`IO_NULL`/`>=0`、`prog`/`cwd` 及各参数条目不超过 4095 字节且严格 UTF-8（越界 `InvalidArgument`、非法 UTF-8 `InvalidEncoding`）；`spawn_shell` 的 `command`/`cwd` 按 `< 4096` 字节 `String` 校验。**POSIX 与 Windows 差异**：POSIX 的 exec 失败发生在子进程，`spawn_*` 返回成功、子进程以 127 退出（父进程需经 `wait_process` 观察）；Windows `CreateProcessW` 失败在父进程直接返回映射后的 `SysError`（`NotFound`/`PermissionDenied`/`InvalidArgument` 等）。**Darwin 偏离（ADR-0055 决策 2）**：本机 macOS 11.7 libSystem 不提供 `posix_spawn_file_actions_addchdir_np`/`posix_spawnattr_setchdir_np`，无法在 `posix_spawn` 下表达 `cwd`，Darwin 统一改用 libSystem `_fork` + `_execvp`（`cwd` 走 `_chdir`，环境经 `_execvp` 继承），与 Linux `fork` + `execve`（`envp` 为 `/proc/self/environ` 与进程内 `__lx_env_*` 覆写表合并；`prog` 不含 `/` 时按 `PATH`（优先覆写表）逐目录 `access(X_OK)` 试探并回退 `/bin`、`/usr/bin`）保持同一语义 |
| 过渡态（P-04） | S1（上）已落地（TC-0211）：`__syscall6` 内建（§2）、`src/lib/sys.mtm` 的 `SysError`/`SysOpenMode` 与文件/目录/环境/时间域原语（`env_get`/`env_set`/`open_file`/`read_file`/`write_file`/`close_file`/`path_exists`/`path_remove`/`dir_create`/`dir_remove`/`path_rename`/`time_ms`/`sleep_ms`）、三平台实现 `sys_win.mtm`/`sys_linux.mtm`/`sys_darwin.mtm` 与 `platform_sys_file()` 的 C11 预置库 / L2 导入解析接入，以及 `tests/std_sys` 探针；S1（下）已落地（TC-0212）：进程参数/退出/标准句柄/管道/`spawn_argv`/`spawn_shell`/`wait_process`/`terminate_process`/`close_process` 与 `IO_INHERIT`/`IO_NULL` 哨兵，`tests/std_sys` 12 用例（含固定 argv 运行与子进程夹具）。**其余归属**：S1 余下文件系统域（目录枚举、元数据/复制）另开卡；旧 Win32 面已退化为垫片段（见下条）；`compiler/src/` 迁移属 S2，POSIX trailer 垫片移除与 L2 固定点一次性重算属 S3，Windows `*A→*W` 全量切换与实机验证属 S4；进度以 `plan/status.md` 与任务卡为准。C11 预置库仅在 hosted 目标（非 `--target=8086-rom`）加载 `platform_sys_file()`（`--target=x64-freestanding` 本就不合并预置库） |
| 旧 Win32 兼容面（S2 过渡期垫片，TC-0215） | `src/lib/sys.mtm` 原有的 Win32 直调面（`sys_argc`/`sys_argv`/`sys_exec_ptr`/`sys_exec`/`sys_file_open_read`/`sys_file_read`/`sys_file_open_write`/`sys_file_write`/`sys_file_close`）自 TC-0215 起退化为**垫片段**：签名与「`-1` 错误」约定不变，内部只调 `__sys_*` 原语（`__sys_arg_count`/`__sys_arg_get`/`__sys_spawn_shell`/`__sys_wait`/`__sys_close_process`/`__sys_file_open`/`__sys_file_read`/`__sys_file_write`/`__sys_file_close`），不再 `extern` Win32 接口。三处语义收紧：①`sys_argv` 缓冲不足由静默截断改为返回 `-1` 且 `out_buf[0]=0`（成功时写 NUL 并返回字节数，`max_len<=1` 无空间）；②`sys_argc`/`sys_argv` 改走 `GetCommandLineW` + MSVCRT 分词（与 `arg_count`/`arg_get` 同一解析，含引号与反斜杠规则）；③`sys_exec_ptr` 改经 `spawn_shell`（Windows 因此多一层 `cmd.exe /d /s /c`），`sys_file_close` 成功返回 `0`、失败 `-1`（既有调用点均忽略返回值，`compiler/src/backend_8086.mtm`、`compiler/src/pkg_fetch.mtm`、`compiler/src/pkg_meta.mtm`、`compiler/src/driver.mtm` 行为不变）。旧面在 `compiler/src/` 调用点全部迁移后删除（S2 收口卡）。`compiler/src/driver.mtm` 的标准流输出与睡眠已改用公共面（`write_file`+`std_handle` / `sleep_ms`）；环境变量读取暂留 `GetEnvironmentVariableA`（L2 跨模块 `Result` 匹配缺口阻塞，BUG-109），目录枚举、文件属性、`SetEnvironmentVariableA` 仍待后续卡 |

## 9. 测试契约

| 项 | 约定 |
| --- | --- |
| 用例声明 | 每个套件 `tests/<suite>/test.py` 内的用例清单；`name`/`file`/`type` 必填 |
| 用例类型 | `run`、`run_input`、`compile_error`（见 `02-glossary.md` §4）；`tests/rom8086` 另有 `rom` 形态——编译成镜像后在 Bochs 里跑，断言端口 `0xE9` 输出（§11） |
| 期望值来源 | 手工推导的 `ExpectOutput` / `ExpectErrors`；不得用被测实现输出反向生成 |
| 隔离 | 每个套件一个 `tests/_test_tmp/<suite>-<pid>/` 工作目录 |
| 报告 | `tests/test_reports/results.json` + `report.html`（含 Token/AST/IR/SSA 快照） |
| 固定点 | `python tools/bootstrap.py --mode l2`（L2 12 模块 `stage2 == stage3` SHA256 一致）与 `--mode all`（含 L1）；Linux 默认 `tatum --syntax=tatum`，可显式选 `--asm-dialect=nasm` |

## 10. 变更触发

改动以下任一项都属于 L2（需 ADR）：IR 指令集、调用约定、类型布局、命名规则、诊断最小字段、命令行语义、库搜索顺序、预置库注入方式、测试用例契约。四层模型的每个落地切片（Package 解析、`::` 分隔符与可见性、Namespace 名称解析）均属 L2 或更高，由 T-16 各切片单独开 ADR，不因 ADR-0016 已 Accepted 而免审。

## 11. 16 位 8086 ROM 目标契约（ADR-0014 / ADR-0015，S1~S3b 子集）

`--target=8086-rom` 是一条**独立于 x86-64 的发射路径**：同一份平台无关 IR（§2），换一个指令选择器，产出 NASM 16 位文本，再由**外部 NASM** `-f bin` 做成 flat 镜像。它不改 IR、不改 x86-64 后端、不复用 Win64 调用约定。

| 契约项 | 约定 |
| --- | --- |
| 镜像 | 恰好 64KB；`bits 16` + `org 0`；偏移 `0xFFF0` 处是复位向量 `EA <off16> <seg16>`（远跳 `0F000h:_start`） |
| 校验和 | 最后一个字节取补，使**整块 64KB 的字节和 mod 256 = 0**（8086 复位规范）。汇编器读不到自己刚产出的字节，所以由 `src/platform/rom8086/` 在 `nasm` 之后定稿——只补一个字节，不生成指令，不是链接步骤（I-04 不变） |
| 段模型 | **两个段**：`CS = 0xF000`（ROM，代码 + 数据初值镜像，只读）；`DS = SS = 0x1000`（RAM，64KB 数据段），栈自 `SP = 0xFFFE` 向下 |
| 数据驻留 | 全局对象的初值（含 bss 的零）连布局一起留在 ROM 的 `mtm_data_start` … `mtm_data_end` 块里；`_start` 用 `rep movsb` 拷到 `DS:` **相同偏移**。数据段布局与镜像布局一致，因此符号偏移在两边通用，**不需要任何重定位**；代价是数据段低端 `0..mtm_data_start` 不用 |
| 入口 | `_start` 建立 `DS`/`ES`/`SS`/`SP` 并完成数据拷贝后 `call mtm_f_main`，返回后 `cli; hlt` 死循环。**中断全程关闭**：复位时 IVT 是空的（我们自己就是 BIOS），任何未处理硬件中断都会跳到 `0000:0000` 执行垃圾。中断服务（我们自己的 handler）尚未实现 |
| 整数宽度 | 8086 无 32 位寄存器，**所有整型一律按 16 位表示**：`bool/char/i8/u8/byte` 占 1 字节；`i16/u16/i32/u32/int/usize/isize/enum` 占 2 字节。这是 16 位 C 的 `int` 语义，`int` 在语言层仍是 `i32` 的别名（§4），只有该目标把它落成 16 位 |
| 整数上界 | `i64/u64` 编译期拒绝（本目标最宽 16 位）；整数字面量必须在 `-32768..65535` 内，越界报错而不是让汇编器截断 |
| 无符号语义 | `/`、`%`、`>>` 与比较的无符号判定沿用 IR 的 `IRF_UNSIGNED`。注意语言提升规则：`u8/u16` 会提升为有符号 `int`，而本目标的 `int` 只有 16 位，**要无符号语义必须写 `u32`/`usize`**（二者在此目标是 16 位无符号） |
| 全局数据 | 全局变量与顶层数组住在**数据段（RAM）**，可读可写：写全局标量、写数组元素、`dereference(p) = x` 都发射为普通存储（ADR-0015）。S2 时期这三类写法是编译期拒绝的（当时全局在 ROM，写入静默失效） |
| 数组与指针 | 只有顶层数组（数据段内）；元素步长按实际宽度 1/2 字节；`address()` 只能取全局对象——局部数组、取局部变量地址仍编译期拒绝（局部槽是 `[bp±n]` 相对栈帧的偏移，没有稳定的段内绝对地址） |
| 数据段预算 | 数据镜像与栈共用 `0x1000` 段的 64KB：`mtm_data_end` 不得越过 **`0xE000`**（`0xE000..0xFFFF` 的 8KB 留给栈），恰好等于阈值放行，多一字节即拒绝。超限报 `error: data segment budget exceeded: image ends at 0xXXXX, limit 0xE000 (stack reserve 8 KB); data image occupies N bytes from 0xYYYY`，写产物前返回失败，不产出 `.asm`/`.bin`、不调 nasm（TC-0023，ADR-0015 的已知缺口已关闭） |
| 调用约定 | 实参从右到左压栈，返回值在 `AX`，调用者清栈；形参读 `[bp+4+2i]`，局部/临时在 `[bp-2-2i]` |
| 符号命名 | 函数 `mtm_f_<name>`（重载加 `_<index>`），全局 `mtm_g_<name>`（`asm {}` 里要引用全局时用这个名字）；标签带函数符号前缀，避免跨函数撞名 |
| 寄存器契约 | 窄类型的扩展要经过 `AL/AH`，因此 `load_operand()` **会破坏 `AX`**；需要两个操作数时先装 `BX` 再装 `AX`。IR_BINOP 曾反过来写，`a + b`（`b` 是 1 字节变量）被算成 `2 * b`（BUG-014） |
| 比较 | 8086 无 `SETcc`：`cmp` + 条件跳转 + `mov ax,0/1` 展开 |
| 内联汇编 | 按 `CODEGEN_NASM16` 方言渲染：内存操作数没有 `ptr`、不做 rip 相对寻址。**段超越**写作 `[es:di]`、`[es:bx + si + 4]`、`word [es:di]`、`[es:0x40]`（段内直接偏移），段名限 `es/cs/ss/ds`、必须是地址表达式第一项且只能出现一次；**远立即数**写作 `call 0C000h:0003h`（只接受 `立即数:立即数`）。两者均只在 8086 目标成立，x64 按目标拒绝（ADR-0013 §5） |
| 能力门禁 | 浮点、`String`、结构体/类、堆、外部/运行时函数、局部数组、取局部变量地址一律编译期报错，**不产出 `.bin`**；`panic` 内建、`#[panic_handler]`、`#[section]`、`#[export_name]` 与带标签的 `extern "<abi>"` 同样显式拒绝（ADR-0051 / ADR-0053，文案见 §6） |
| 汇编器 | 只用外部 `nasm -f bin`（I-04）；路径由 `MATUM_NASM` 指定，缺省找 `PATH` 里的 `nasm` |
| 判定手段 | Bochs（`bochs.exe`，`port_e9_hack` 打开）：`asm { out 0xE9, al }` 写出的字节进标准输出，作为"代码真的执行了"的机器可判定证据 |

**数据段预算守卫的计算口径（TC-0023）**：`src/backend/backend_8086.c` 在数据镜像发射完成后，对已生成的 NASM 文本做一次轻量体积计算（覆盖本后端与 `asm {}` 子集实际发射的指令、标签、跳转松弛与 `times db/dw`），得到 `mtm_data_start` / `mtm_data_end` 的绝对偏移；这是 C 侧对 NASM 布局的镜像，平台层不重复判定，也没有临时汇编步骤。实现时把 6 个可编译用例（`emit_loop`、`s2_tables`、`s2_arith`、`s3_ram`、`s3b_seg`、`data_budget_boundary`）的计算值与 `nasm -l` 列表中的标签地址逐例比对一致后才启用守卫；遇到未识别的助记符按 8 字节上界估算，宁可早报不足也不静默放过。

**调用 ROM 例程的约定（S3b 实测，必须遵守）**：本目标没有系统 BIOS，但显卡 ROM（`C0000`）仍由机器固件提供。
真实 BIOS 在 POST 阶段扫描 `C0000–E0000` 找 `55 AA` 签名，然后调用各 ROM 的 **POST 入口（偏移 `0003`）**，
由 ROM 自己把 IVT 装好——**`C000:0003` 不是 `INT 10h` 的 handler 地址**，把它硬填进 IVT 会每次调用都重跑一遍 POST。

- 调用前必须自己压栈保护 `bp/bx/ds/es/si/di`：ROM 例程**没有 ABI 保证**，实测 VGA POST 会破坏 `BP`，
  导致调用者的帧指针失效、`ret` 飞到复位向量、整块 ROM 无限重启（表象是端口 `0xE9` 上的输出反复出现）。
- 显存要等 POST 跑过才可用；未调用 POST 时 `0xB800` 段不可写。
- POST 之后 `IVT[0x10]` 才非零，`INT 10h` 的各功能（`AH=02` 定位、`AH=0A`/`0E` 写字符、`AH=08` 读字符）
  才可用。我们自己的 handler 要替代它，必须在 POST 之后覆盖对应表项。

**关于 `romimage` 的一个坑（写在这里避免再踩）**：Bochs 3.1 的 `romimage:` **不要**写 `address=`。`load_BIOS` 把镜像写到 `romaddress & BIOS_MASK` 处，而读路径用 `BIOS_MAP_LAST128K()` 把 `0xE0000-0xFFFFF` 映到 4MB 缓冲的最后 128KB；一旦显式给出 `address=0xE0000/0xF0000`，两边错位，ROM 在客户机里读回来全是 `0xFF`。表象是"复位后 CPU 执行 `0x0000` 段的零字节，跑到 `EIP=0x10000` 越界，报 `prefetch: EIP [00010000] > CS.limit [0000ffff]`"，而且与镜像内容无关（`jmp $` 的复位向量也一样）。省略 `address=` 时 `romaddress = ~(size-1)`，两边才对得上。`tests/rom8086/test.py` 里生成 `bochsrc` 的那段代码带着这条注释。

## 12. L2 自举前端内部契约（BUG-043 / TC-0135）

以下约束用于防止 L2（`compiler/src/*.mtm`）跨模块泛型、诊断与 AST 遍历出现同类回归：

| 契约项 | 约定 |
| --- | --- |
| 诊断与全局缓冲所有权 | 写入全局状态（如 `diag.mtm`）的字节切片必须在入口处值拷贝到自有静态缓冲（如 `g_lit_buf`、`g_raw_buf`），禁止保存 `cg.src` 等可被 `defer mono_free_ext` 释放的调用方指针 |
| 跨模块模板可见性 | 任何合并多单元 AST 的模板表（`g_ga_*`、`g_ge_*`）禁止仅按名字返回首个命中；`ge_add` 按节点索引去重，查找必须遍历全部同名条目并经 `mono_node_can_see_tmpl` 校验导入闭包可达性 |
| 共享符号表 `sym_kind` | `StructReg.sym_*` 中 `sym_kind = 3` 专用于 freestanding `extern` 声明汇总，不参与定义符号查找、歧义判定、跨模块同名改名、裸标识符判定与私有访问校验；新增 `sym_kind` 取值时须全仓审计所有读取点 |
| AST 复用槽位遍历 | `AstNode.a/b/c` 按 `kind` 与 `flags` 复用节点索引与 token 索引；通用递归遍历器（如 `dump_ast_rec`、`mono_import_clone_pool`）必须先判定槽位类型，禁止把 token 索引 `0` 当成 `AST_PROGRAM` 根节点递归 |
| 结构体字段池按需扩容 | L2 `register_struct` 先扫描 AST 子链精确计数字段数并动态分配字段索引/对齐临时数组（无 `nfields < 128` 截断），`StructReg` 的 `sr.fld_*`（`fld_cap`）与 `sr.names`（`names_cap`）按需倍增 `realloc`；分配失败走 `diag::diag_error` 并回滚 `fld_count`、释放临时数组、不递增 `st_count`，严禁静默截断（BUG-065 已修复，FR-27 / TC-0163） |
| `extern let` L2 状态外置约定 | L2 `extern let` 用独立 AST 节点 `AST_EXTERN_LET_DECL`（kind 45）承载类型/数组长度解析（`flags` 高位 `EF_IMMUT=65536`、`EF_LINKER_SYM=131072` 记录 S2 修饰符），复用 `cg.glob_*` 类型槽位并配模块级 `el_glob_is_extern`/`el_glob_is_immut`/`el_glob_is_linker` 标志数组与 `el_alias_*` 只读指针别名表（该外置方式最初为规避 BUG-065 而采用，BUG-065 修复后仍作为本特性既有实现保留），不入 `sr.sym_*`、不进 `pub_glob`、不分配 `.data` 存储，被引用时记录 `el_ext_*` 并在文件头输出 `EXTERN`（Linux 经 `convert_masm_to_linux` 转为 `extern`） |
| `extern "<abi>"` L2 状态与默认 ABI 配置 | L2 标签状态为 `AstNode.call_abi`（独立字段，不用 `flags` 位：`0=DEFAULT`、`1=C`、`2=WIN64`、`3=SYSV64`、`4=EFIAPI`）；函数定义侧标签表 `fn_call_abi`，外部声明标签由单元顶层 `AST_EXTERN_DECL` 收集（`ext_decl_*`），直接调用点按「解析到的函数索引 → 同名 `extern` 声明 → 调用表达式标签」取有效 ABI；模块级默认 ABI 单一配置点 `g_default_abi`（`set_default_abi`/`get_default_abi`，本轮显式取 Win64，即 ADR-0053 决策 11 的已登记偏差），发射路径不得散落目标字面量判断；`#[naked]` 跳过参数读取但调用点仍按标签发射 |
