---
title: ADR-0047 外部数据符号声明（extern let）与未来链接模型演进
adr_id: ADR-0047
version: 0.4
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-26
source_of_truth: false
---

# ADR-0047 外部数据符号声明（`extern let`）与未来链接模型演进

## 状态

`Accepted`（2026-12-25 起草并同日经用户评审批准，L2）。

变更级别：**L2**（新增语言声明形态、扩展 IR 全局符号契约、触及 `unsafe` 边界与双平台汇编发射；不改变既有不变量 I-01～I-12）。

实施安排（用户 2026-12-25 拍板）：原 **S1（C11 最小闭环）与 S4（L2 自举前端对齐）合并为同一张任务卡一次在 C11 与 L2 双前端落地**，不走 C11 先行分期；实施任务卡编号为 **TC-0162**（独立开卡，不在 TC-0161 内实现），S1+S4 已于 2026-12-25 由 TC-0162 双前端落地。

## 背景

当前 Matum 的 `extern` 关键字（`src/parser.c`、`docs/design/keywords.md`）仅允许修饰 `function`：

```mtm
extern function name(param: Type): RetType;
```

语言层**不存在外部数据符号声明（`extern let`）**。这一设计在早期应用与自举阶段降低了表面积，但随着项目进入 `x64-freestanding` OS 内核、Atalanta 静态程序（ADR-0044）与 C/汇编互操作（ADR-0040）阶段，缺口变得明显：

1. **链接脚本边界符号无法直接表达**：`__bss_start`、`__bss_end`、`__kernel_start`、`__kernel_end`、`__rodata_end`、`__init_array_start` 等符号只有地址、没有定义在 Matum 单元内。当前只能靠 `asm { lea rax, [__bss_start] }` 写汇编桩函数，或伪装成 `extern function` 再取址，欺骗类型系统且增加无谓样板。
2. **与汇编 / C 共享全局状态繁琐**：引导器写入的 `boot_info`、中断汇编维护的 `g_ticks`、页表根符号等，必须为每个变量包一层 getter/setter 函数。
3. **能力不对称**：Matum 已具备 `--target=x64-freestanding`（ADR-0022）、`#[naked]`/`#[interrupt]`（ADR-0023）、`volatile_read/write`（ADR-0024）、`atomic_*`（ADR-0025）与 `unsafe` 边界（ADR-0032），却缺少最基础的外部数据符号引用原语。

同时，若现在草率加一个“无约束裸全局变量”，会在后续引入 `const`/只读指针（ADR-0033）、`#[link_name]`、弱符号、PIC/GOT、Windows DLL 导入（`__imp_`）与 UEFI 目标（ADR-0031）时产生语法与 ABI 债。因此本 ADR 同时冻结**最小可用 v1（S1）**与**可演进的后续切片（S2～S4）**。

## 约束

- **C1（I-02 平台无关 IR）**：`src/ir/` 不得出现寄存器名、汇编助记符、`EXTERN sym:QWORD`、`extern` 方言语法或 `__imp_` 等平台细节。
- **C2（ADR-0032 `unsafe` 边界）**：外部数据符号绕过本单元类型/初始化/别名/线程安全检查，其读写与外部共享状态访问必须纳入 `unsafe` 边界。
- **C3（ADR-0006 外部汇编与链接器）**：不自研链接器，所有重定位与符号解析交给外部汇编器/链接器（Tatum / `tatum-link` / `ml64` / `link` / `ld`）。
- **C4（P-01 确定性）**：外部符号不进行依赖模块加载顺序的名称改编；发射顺序按 AST/IR 出现顺序确定。
- **C5（I-05 双前端一致）**：C11 与 L2 自举前端在 TC-0162 同一任务卡内同步落地 S1 语义；8086-rom 等不支持目标必须显式报错，不得静默忽略。
- **C6（向后兼容）**：不得破坏既有 `extern function`、普通 `let` 全局变量与模块改名规则（ADR-0005 / ADR-0016）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A：`extern let name: Type;` 分层演进（本 ADR） | 复用既有 `extern` + `let` 关键字，不新增关键字；区分最小 v1 与未来属性扩展；无缝对接链接脚本符号与 C/汇编共享变量 | 需扩展 AST/IR 全局表、模块改名豁免、`unsafe` 检查与双后端发射 | **采纳** |
| B：维持现状，用 `asm {}` 桩函数封装 | 零语言改动 | 每个链接脚本符号都要写汇编桩；无法表达类型与宽度；易踩 `rip`-relative / 宽度推断坑 | 否决 |
| C：伪装为 `extern function sym(): void;` 再取址 | 不改 parser | 语义错误（数据符号当函数）；在部分平台/链接器/分析工具下破坏调用与重定位假设 | 否决 |
| D：引入新关键字 `extern static` 或 `linksym` | 与 Rust `extern static` 形似 | Matum 既有全局声明统一用 `let`（无 `static` 关键字），引入新关键字会分裂心智模型并触及保留字兼容性 | 否决 |
| E：一步到位实现完整 C/Rust 外部符号特性集（`dllimport`/`weak`/`thread_local`/自定义段） | 一次性覆盖全部场景 | 范围过大、测试面爆炸，严重阻塞 OS 内核当下急需的最小能力 | 否决（改为 S2～S4 预留） |

## 决策

**一句话**：在顶层作用域新增不带初值、不占存储、不改名、受 `unsafe` 约束的 `extern let name: Type;`，以平台无关的 `IRGlobal.is_extern` 下传给后端；并在语法、属性槽与语义上为后续只读符号、纯链接器地址符号、符号别名、弱符号、TLS 与动态导入预留升级路径。

### D1 核心语法（S1 最小集）

```ebnf
extern_var_decl := [ "export" | "public" ] [ attr ]* "extern" "let" IDENT ":" type ";"
```

示例：

```mtm
// 外部共享标量 / 聚合
extern let g_ticks: u64;
extern let g_boot_info: BootInfo;
extern let g_cmdline: byte[256];

// 链接脚本边界符号（只用于 address(...) 取址，见 D4）
extern let __bss_start: byte;
extern let __bss_end: byte;
```

硬性语法限制（S1）：
- **只允许顶层作用域**：函数内局部 `extern let` 编译期报错（`extern let is only allowed at top level`）。
- **禁止初始化表达式**：`extern let x: i32 = 1;` 编译期报错（`extern let cannot have an initializer`）。
- **必须显式类型标注**：禁止省略 `: type`。
- **禁止空大小/未实现类型**：除 S2 规划的纯地址符号外，S1 要求 `Type` 在本单元大小与对齐可计算（避免无法确定 COFF64 符号宽度）。
- **属性预留**：允许在 `extern` 前挂载与 `extern function` 相同的属性解析入口，S1 不启用新属性，未知属性继续按既有规则报错。

### D2 语义与名称解析

- **无存储定义**：不生成 `.data` / `.bss` / `.const` 分配，只发射外部引用声明。
- **不参与名称改编**：与 `extern function` 一致，`extern let` 保留原始链接名（不受 `module` 前缀规则影响），但仍受所属模块的作用域与可见性规则（`export`/`public`/私有）约束。
- **允许重复声明（同类型）**：同一翻译单元或跨模块出现同名 `extern let` 时，若类型一致则幂等去重；若**类型不一致**或**与普通定义类型冲突**则编译期报错。
- **允许与 `let` 同名？** 不允许：同一模块内禁止同时存在 `extern let x` 与定义性 `let x`（诊断为重复定义）。

### D3 `unsafe` 边界（对接 ADR-0032）

- **声明本身**（`extern let ...;`）可在安全顶层书写（与 `extern function` 一致）。
- **读取、写入、经 `extern let` 传给 `volatile_read/write` 或 `atomic_*`** 必须处于 `unsafe` 块或 `unsafe function` 内；否则报：
  - `accessing extern variable '<name>' requires an unsafe block or function`
- **`address(name)` 取址**：S1 阶段允许在 `unsafe` 内取址（若后续需要放宽只读/纯地址符号取址规则，在 S2 通过独立评审决定）。

### D4 链接脚本符号（纯地址符号）的定位与升级

链接脚本符号（如 `__bss_start`、`__bss_end`）本质上**只有地址、没有实体对象**：

- **S1 约定写法**：声明为 `extern let __bss_start: byte;`，只通过 `address(__bss_start)` 获取 `pointer(byte)`；代码评审与文档明确警示不得直接读取其值。
- **S2 升级方向（2026-12-26 定案，TC-0168）**：只读外部符号采用 `extern let immut name: Type;`（对接 ADR-0033 的 `immut`「只读、不可写透」，与 `const`「绑定不可重赋值」正交）；纯地址符号采用 `#[linker_symbol] extern let name: Type;` 属性（类型仍须大小可计算，沿用 `byte` 习惯写法）。前者在类型检查期静态禁止写入，后者静态禁止读写值、只允许 `address()`，彻底消除误解引用。否决 `extern let name: void;`（放宽 S1 大小约束引发全局引用/宽度连锁影响）。

### D5 IR 契约（I-02 平台无关）

在 `src/ir/ir.h` 的 `IRGlobal`（或等价全局表项）中新增最小字段：

- `int is_extern;`（`0` = 本单元定义，`1` = 外部引用）
- `int is_readonly;`（预留给 S2，S1 固定 `0`）

要求：
- `irgen` 只产生普通全局引用操作数（读写 / `address()`），不在 IR 中编码任何汇编宽度关键字或寻址模式。
- 优化/常量折叠阶段遇到 `is_extern == 1` 的符号**不得**假定其初值为 `0` 或跨调用值不变。

### D6 目标后端发射契约

| 目标 | 发射规则 | 备注 |
| --- | --- | --- |
| Windows x64（MASM / COFF64） | 按类型字节宽发射 `EXTERN <name>:BYTE` / `WORD` / `DWORD` / `QWORD`；聚合体/数组发射 `EXTERN <name>:BYTE` 并用 `lea` 取址 | **仅发射实际被引用的符号**（避免未引用声明导致 `LNK2001`/`LK005`） |
| Linux x86-64（Tatum 原生 `#` / ELF64） | 发射 `extern <name>`（与 `extern function` 声明形式一致），访问走 RIP-relative 地址 | S1 默认静态/直接模型；PIE/GOT（`GOTPCREL`）留待 S3 |
| Atalanta 静态 KEX（ADR-0044） | 同 ELF64 静态模型 | 兼容静态链接脚本符号 |
| 8086 ROM（`--target=8086-rom`） | **编译期拒绝**（`extern let is not supported on the 8086-rom target`） | 沿用 ADR-0014 无外部符号/无链接器能力门禁 |
| UEFI（`--target=uefi`，ADR-0031） | 预留：随 UEFI 目标落地对接 COFF64 | S4 |

**按需发射原则（重要）**：所有后端只在某个 `extern let` 在当前单元被实际引用（读、写、取址）时才输出 `EXTERN`/`extern` 行，避免导入含大量声明的头文件/模块时污染符号表或导致未定义引用失败。

### D7 分阶段演进路线（未来升级蓝图）

| 切片 | 内容 | 级别 | 触发条件 |
| --- | --- | --- | --- |
| **S1（最小闭环，与 S4 同卡 TC-0162）** | 顶层 `extern let name: Type;`、类型/无初值/重复冲突检查、`unsafe` 读写检查、`IRGlobal.is_extern`、Windows COFF64 + Linux ELF64 发射、8086-rom 显式拒绝；覆盖正常读写、取址、`extern let` 链接脚本边界、`unsafe` 负例与类型冲突负例 | L2 | ADR 已批准（2026-12-25），已由 TC-0162 与 S4 同步交付 |
| **S2（安全强化与链接脚本，TC-0168）** | `extern let immut name: Type;`（对接 ADR-0033 只读语义，静态禁止写入）与 `#[linker_symbol] extern let name: Type;`（静态禁读写值、仅允许 `address()`）；`#[link_name("real_sym")]` 仍留待后续 | L2 | 2026-12-26 用户裁定语法并由 TC-0168 实施 |
| **S3（高级链接与 ABI）** | `#[weak]` 弱符号、`#[section("...")]` 自定义段（同时适用于定义性 `let`）、`#[thread_local]`（TLS）、ELF64 PIC/GOT 与 Windows `dllimport`（`__imp_` 间接寻址） | L2/L3 | 引入动态库加载、SMP 每核变量或 PIE 目标 |
| **S4（L2 对齐并入 TC-0162；UEFI 目标另行开卡）** | L2 自举前端（`compiler/src/*.mtm`）在 TC-0162 与 S1 同卡完整对齐 S1（遵循 `docs/06-low-level-design.md` §12 契约）；UEFI 目标接入留后续独立任务卡 | L2 | L2 S1 部分随 TC-0162 触发；UEFI 部分随 ADR-0031 目标落地触发 |

## 理由

1. **为什么选 `extern let` 而不是 `extern static`**：Matum 的顶层变量统一使用 `let`，引入 `static` 只为了 `extern` 场景会造成关键字冗余和两套全局心智模型；复用 `extern` + `let` 学习成本最低，且与 `extern function` 形成完全对称的语法。
2. **为什么不直接把链接脚本符号放宽为 `unsafe` 外可取址**：S1 保持简单一致——凡涉及外部符号均需 `unsafe`，避免在未区分「有存储」和「纯地址」前提前承诺过宽的安全保证；S2 再按语义细化。
3. **为什么强调按需发射 `EXTERN`**：模块/标准库一旦包含多个可选外部符号声明，全量发射会导致未使用的符号也被链接器要求存在；按需发射是系统编译器（C/Rust/Zig）的通用稳健做法。
4. **为什么提前规划 `#[link_name]` / `is_readonly` / `weak` / `TLS` 而不一次实现**：OS 内核和工具链演进很快会遇到这些问题（尤其 Atalanta 静态程序与 SMP），在 IR 和 AST 节点设计时留好布尔/属性扩展点几乎零成本，但现在就全部实现会严重拖慢主线。

## 后果

- **正面**：
  - 消除内核开发与 C/汇编互操作中的大量 `asm {}` 桩函数；
  - 补齐 `x64-freestanding` 与 `extern function` 之间的能力对称；
  - 为后续只读外部数据、`#[link_name]`、弱符号、TLS、PIC/GOT 提供清晰无破坏的升级路线。
- **负面**：
  - 增加 AST/IR/后端一类新的全局符号状态（`is_extern`），所有遍历全局变量的 pass（如死代码消除、初始化发射、L2 `sr.sym_*` 审计）都必须显式区分 `is_extern`；
  - S1 与 S4 已由 TC-0162 同卡双前端同步落地，未产生 C11 先行、L2 后补的阶段性差异。
- **中性 / 后续义务**：
  - 契约链同步（随 ADR-0047 批准批次完成）：`docs/03-requirements.md`（新增 FR-35）、`docs/05-high-level-design.md`（双前端能力对照）、`docs/06-low-level-design.md`（语法、IR、后端与诊断契约）、`docs/07-traceability.md`（FR-35 行）、`docs/design/keywords.md`（`extern` 用法表）。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 单向管线不变 |
| I-02 | 是（合规） | 仅在 `src/ir/` 新增平台无关的 `is_extern` / `is_readonly` 语义字段，不含任何平台方言 |
| I-03 | 否 | 语义解析仍在 AST/IR 降级前完成一次 |
| I-04 | 否 | 继续由外部汇编器/链接器完成目标文件生成与链接 |
| I-05 | 是（合规） | 用户裁定 S1+S4 在 TC-0162 同卡双前端落地，不设 L2 滞后分期 |
| I-06 | 否 | 正常/边界/错误路径均有独立可判定用例（TC-0162 验收） |
| I-07 | 是（合规） | 契约先行经 `Accepted` 冻结后由 TC-0162 同步实现落地，文档状态与代码一致 |
| I-08 | 否 | 确定性：原名发射、按需输出、顺序固定 |
| I-09 | 否 | 不影响 `String` 胖指针布局 |
| I-10 | 是 | 本 ADR 即为该 L2 语言/IR 变更的拟授权记录 |
| I-11 | 否 | 无第三方依赖 |
| I-12 | 否 | 不改变自举流程 |

## 复审触发条件

1. TC-0162（S1+S4 同卡）启动实施；若其范围超出 S1 触及只读/纯地址符号，另立子任务并触发 S2 `#[linker_symbol]` 评审。
2. 出现跨平台符号名冲突（例如 Windows 下划线修饰、MASM 保留字冲突），触发 `#[link_name]` 提前至 S2。
3. `tests/freestanding/` 或 `tests/x64_os/` 引入多核（SMP）或动态链接需求，触发 S3（TLS / PIC / GOT / `dllimport`）评审。
4. L2 自举前端需要直接编译引用 `extern let` 的源码时，确认 TC-0162 已覆盖 S1 对齐（S4 的 L2 部分不再单独延期）。

## 关联

- 需求：FR-35（外部数据符号 `extern let`）、FR-13、FR-30
- 关联 ADR：ADR-0006（外部工具链）、ADR-0014（8086 能力门禁）、ADR-0022（`x64-freestanding`）、ADR-0024（`volatile`）、ADR-0025（`atomic`）、ADR-0031（UEFI）、ADR-0032（`unsafe` 边界）、ADR-0033（引用与 `const`/`immut`）、ADR-0040（Linux `x64-freestanding`）、ADR-0044（Atalanta 静态程序）
- 文档：`docs/06-low-level-design.md` §2/§5/§6/§12、`docs/design/keywords.md`、`docs/07-traceability.md`
