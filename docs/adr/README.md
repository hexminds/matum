---
title: 架构决策记录（ADR）索引与规则
doc_id: ADR-INDEX
version: 0.85
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: false
---

# 架构决策记录（ADR）

ADR 记录**为什么这样设计**，而不是"设计了什么"。设计内容在 `../high-level-design.md` / `../low-level-design.md`；需求在 `../requirements.md`。三者通过 `../traceability.md` 关联。

## 1. 何时必须新开 ADR

按 `../process/change-control.md` 的分级，**L2 / L3 变更一律需要 ADR**。具体触发条件：

- 新增、替换或删除依赖，或升级大版本（`../technology-selection.md` §5）。
- 语言行为变化：类型规则、隐式/显式转换、字面量、运算符语义、字符串表示。
- 跨模块契约变化：IR 指令集、`Backend` 接口、调用约定、类型布局、命名规则。
- 模块系统与库搜索策略变化。
- 目标平台或架构变化（新增后端、切到 ARM64、切 SysV 完整调用约定）。
- 预置库注入方式、`src/lib` 边界变化。
- 测试编排、门禁判定、纯文档豁免口径变化。
- 受控文档范围、版本步长、提交锁方式变化。
- 生成物策略变化（HTML 文档、测试报告）。

**不需要 ADR**：修 bug（行为符合既有定义）、内部重构不改契约、补测试、文案调整、L0/L1 变更。

> 判断不清时开 ADR。写一份被否决的 ADR 几乎没有成本；漏记一个决策造成的漂移很难回收。

## 2. 状态机

```
Proposed ──▶ Accepted ──▶ Superseded（由新 ADR 明确指向）
    │              └────▶ Deprecated（不再适用，但无替代）
    └──────▶ Rejected（记录否决理由，编号不回收）
```

- 只有 `Accepted` 的 ADR 具有约束力。
- `Superseded` / `Deprecated` 的 ADR **不删除**，正文顶部写明替代者。
- 编号四位递增、全局唯一、**永不复用**；被否决的提案也保留编号。
- 修改 `Accepted` ADR 的实质内容应新开 ADR 并把旧的标 `Superseded`，而不是原地改写。

## 3. 索引

| 编号 | 标题 | 状态 | 影响范围 |
| --- | --- | --- | --- |
| ADR-0001 | 文档与治理框架移植自 lucia 项目 | Accepted | 全仓 / 文档 |
| ADR-0002 | 宿主前端采用 C11 + CMake，零第三方依赖 | Accepted | 全仓 / 构建 |
| ADR-0003 | 代码生成分三层：AST → 三地址码 → x86-64 汇编 | Accepted | ir / backend |
| ADR-0004 | 自举以 stdin/stdout 为 I/O，以固定点比对验收 | Accepted | 自举 / 测试 |
| ADR-0005 | 模块系统采用文件级模块 + 符号前缀重命名 | Superseded（由 ADR-0016 取代，仍是当前实现） | module / irgen |
| ADR-0006 | 目标代码经外部汇编器与链接器落地 | Accepted | platform |
| ADR-0007 | 后端以 `Backend` vtable 抽象方言与调用约定 | Accepted | backend |
| ADR-0008 | `String` 采用 `{ptr,len}` 胖指针切片 | Accepted | 类型系统 / 发射 |
| ADR-0009 | 测试采用 PowerShell 套件 + JSON/HTML 报告 | Accepted | tests / 流程 |
| ADR-0010 | 文档门禁用 Python 标准库脚本 + pre-commit | Accepted | tools / 流程 |
| ADR-0011 | Markdown 为唯一文档来源，HTML 改为本地生成 | Accepted | 文档 |
| ADR-0012 | 保留 `documents/` 目录与既有文档路径 | Superseded（目录已更名为 `docs/`，2026-12-20） | 文档 |
| ADR-0013 | 内联汇编改用 tatum 语法的受限子集 | Accepted | backend / 语言 |
| ADR-0014 | 新增 16 位 8086 实模式目标（NASM flat ROM），以 Bochs 判定 | Accepted | backend / platform / 宪章范围 |
| ADR-0015 | 8086 ROM 引入可写 RAM 数据段（DS = SS = 0x1000），全局对象可写 | Accepted | backend / platform / 8086 内存模型 |
| ADR-0016 | 采用四层代码组织模型（Package / Module / Namespace / Symbol） | Accepted（目标模型，实现待 T-16 切片） | 宪章 §3.2 / 模块系统 / 包管理 / 全仓 |
| ADR-0017 | 分隔符定案：`::` 限定命名空间、`.` 访问成员 | Accepted（已实现，T-16 ③ 收口 TC-0028） | lexer / 名字解析 / 双前端 / 术语 |
| ADR-0018 | Package 清单格式与零依赖解析边界（`matum.toml` / `matum.lock`） | Accepted（L3，T-16 ① 前置） | 包管理 / 编译驱动 / 零依赖 |
| ADR-0019 | 依赖 spec 语法与 `matum.lock` 固定格式（三 scheme + 四字段 + 源树摘要） | Accepted（L2，T-16 ①；实现已落地——spec/锁/摘要/一致性，TC-0030～0033） | 包管理 / 锁文件 / 确定性 |
| ADR-0020 | 依赖获取的编排边界与缓存布局（`path:` 原地 / `registry:` 本地镜像 / `git:` 外部 `git.exe`） | Accepted（L3，2026-12-11 批准；实现已落地——`path:` TC-0034 / `registry:` TC-0035 / `git:` TC-0036） | 包管理 / 安全边界 / 外部工具白名单 |
| ADR-0021 | Windows x64 剥离 CRT 静态库依赖并接入 Tatum 工具链 | Accepted（2026-12-15 批准；阶段 1 实施中） | 后端 / 自举运行时 / 平台工具链 |
| ADR-0022 | x64 裸机目标（`--target=x64-freestanding`）与无运行时契约 | Accepted（2026-12-16 批准；T-18a 实施中） | 前端参数 / 后端 / 平台工具链 |
| ADR-0023 | x64 裸机中断帧保存与 MMIO / 端口原语契约 | Accepted（2026-12-16 批准；T-18a/T-18b 实施中） | x64 后端 / 内联汇编 / 裸机驱动 |
| ADR-0024 | volatile 读写内建（`volatile_read` / `volatile_write`） | Accepted（2026-12-17 批准；已落地 TC-0092） | 语言 / IR / 双前端 / freestanding |
| ADR-0025 | 原子操作与内存屏障内建（seq_cst 最小集） | Accepted（2026-12-17 批准；T-19 实施中） | 语言 / IR / x64 后端 / 双前端 / freestanding |
| ADR-0026 | 受限函数指针（`function` 类型与间接调用） | Accepted（2026-12-18 批准；T-19c 待实现） | 语言 / IR / 双前端 / freestanding |
| ADR-0027 | x64 裸机堆钩子契约（`malloc`/`realloc`/`free` 保留符号与 `new`/`delete` 接线） | Superseded（2026-12-21；静态分配契约部分由 ADR-0034 替代，保留符号在 win64 宿主仍作兼容实现） | 语言 / 名字改编 / IR / x64 后端 / 双前端 / freestanding |
| ADR-0028 | 单态化泛型（参数化类型与函数） | Accepted（2026-12-18 批准；T-19 待实现） | 语言 / 类型系统 / 双前端 / mangling |
| ADR-0029 | Block-Argument SSA 中间表示（IR 重构） | Accepted（2026-12-19 批准；实现待开任务卡） | IR / backend / 双前端 |
| ADR-0030 | 三层标准库（`core` / `alloc` / `std`） | Accepted（2026-12-19 批准；T-16 ④ 命名空间与 Runtime 分离待实现） | 语言 / stdlib / 命名空间 |
| ADR-0031 | UEFI 目标（`--target=uefi`） | Accepted（2026-12-19 批准；实现待开任务卡） | 后端 / platform |
| ADR-0032 | `unsafe` 边界（MMIO / 原子 / 内联汇编 / 裸指针解引用） | Accepted（2026-12-19 批准；实现待开任务卡） | 语言 / 类型系统 / 双前端 |
| ADR-0033 | 引用类型 `ref(T)` / `mut ref(T)`、只读原始指针 `pointer(immut T)` 与 `const` 限定符 | Accepted（2026-12-21；三个开放项已裁定） | 语言 / 类型系统 / 双前端 |
| ADR-0034 | 显式分配器契约（`Allocator` trait 与静态单态化分派） | Accepted（2026-12-21 批准；v1 冻结契约，动态擦除延后待 ADR-0028 复审） | 语言 / 类型系统 / 标准库 / 双前端 |
| ADR-0035 | 显式分配器 v1 第一刀：trait 声明、签名注册与静态单态化分派 | Accepted（2026-12-21 批准，L3；TC-0116 第一刀已落地：C11 + L2，固定点 12 模块一致） | 语言 / 类型系统 / irgen / 双前端 |
| ADR-0036 | Result(T,E) 推广（阶段二）：带负载枚举、模式匹配与 `?` 错误传播 | Accepted（2026-12-22 批准，L3；上位契约，冻结三个拍板点与 S1→S4 切片顺序，待逐切片开任务卡） | 语言 / 类型系统 / irgen / 双前端 |
| ADR-0037 | Result 推广 S1：带负载枚举（enum 泛型参数、变体负载与构造表达式） | Accepted（2026-12-23 批准，L3；纯语言能力切片，`Result` 迁移并入 S4，待 TC-0126 落地） | 语言 / 类型系统 / irgen / 双前端 |
| ADR-0038 | Result 推广 S2：match 模式匹配（变体解构、绑定与穷尽性检查） | Accepted（2026-12-23 批准，L3；TC-0127 已落地：C11 + L2，固定点 12 模块一致） | 语言 / 类型系统 / irgen / 双前端 |
| ADR-0039 | Result 推广 S3：? 错误传播（后缀 ? 运算符、Err 早退与 defer LIFO） | Accepted（2026-12-23 批准，L3；TC-0128 已落地：C11 + L2，固定点 12 模块一致） | 语言 / 类型系统 / irgen / 双前端 |
| ADR-0040 | Linux C11 前端支持 x64-freestanding ELF64 目标 | Accepted（2026-12-23 用户批准；TC-0129 完成目标实现与 SysV ABI 定向验证，extern struct 返回限制见 ADR 正文） | C11 backend / Linux platform / 目标 ABI |
| ADR-0041 | Linux L1/L2 自举采用 Tatum 原生语法 | Accepted（2026-12-23 用户决定；TC-0130） | Linux bootstrap / L1 / L2 |
| ADR-0042 | 依赖版本求解与 SemVer 范围语义（锁优先 → 约束求交 → 就高不就低；0.4 D2.1 预发布作用域） | Accepted（2026-12-24 批准，2026-12-29 0.4 修订；实现已落地 TC-0136/0137/0235） | 包管理 / 可复现性 / 诊断 |
| ADR-0043 | 依赖树递归（传递依赖闭包与逐层贪心求解） | Accepted（2026-12-24 用户批准；实现待开卡 TC-0138/0139） | 包管理 / 可复现性 / 诊断 |
| ADR-0044 | Atalanta 静态用户程序代码生成 | Accepted（2026-12-25 用户批准） | 后端 / ABI / 工具链 |
| ADR-0045 | 锁文件写入与 `--locked` / `--frozen`（锁落盘与只读构建开关） | Accepted（2026-12-25 用户批准，L3；实现已落地 TC-0141） | 包管理 / 锁文件 / CLI / 可复现性 |
| ADR-0046 | `matum.lock` v1 无清单叶子身份与版本校验口径修订 | Accepted（2026-12-25 用户批准，L3；保持 `version = 1`，TC-0141） | 包管理 / 锁文件 / 可复现性 |
| ADR-0047 | 外部数据符号声明（`extern let`）与未来链接模型演进 | Accepted（2026-12-25 用户批准，L2；S1+S4 同卡已由 TC-0162 双前端落地） | 语言 / IR / 后端 / `unsafe` / freestanding |
| ADR-0048 | Result 推广扩展：聚合负载的绑定、聚合臂结果与 `?` 传播 | Accepted（2026-12-25 用户批准，L2；TC-0153 实施；扩展 ADR-0038/0039 的标量负载限制） | 语言 / 类型系统 / irgen / 双前端 |
| ADR-0049 | 显式布局属性（`packed`、`align(N)`）、统一裸 struct 默认布局与存储地址对齐承诺 | Accepted（2026-12-25 用户批准，L2；TC-0161 实施） | 语言 / 类型布局 / 后端 / 双前端 |
| ADR-0050 | i128 / u128 整数类型支持 | Accepted（L3；实施中，见 TC-0164） | 语言 / 类型系统 / IR / 后端 / ABI |
| ADR-0051 | panic 与 `#[panic_handler]` | Accepted（L2，2026-12-26 用户批准；实施见 TC-0172） | 语言 / freestanding / 双前端 / 诊断 |
| ADR-0052 | 汇编中间文件由平台层统一管理 | Accepted（L2，2026-12-27 用户批准；实施见 TC-0174） | 驱动 / 平台层 / 测试 |
| ADR-0053 | ABI 边界与节区控制（`#[section]` / `#[export_name]` / `extern "<abi>"`） | Accepted（2026-12-27 用户批准，L2/L3；按 S1 开工，见 TC-0177；S2/S3 另卡） | 语言 / 后端 / 双前端 / 符号与节区 / ABI |
| ADR-0054 | macOS hosted 目标（x86_64 已交付 + arm64 / Apple Silicon 纳入范围） | Accepted（2026-12-27 批准 x86_64；2027-01-01 v0.3 修订纳入 arm64 / Apple Silicon，待分切片实施） | 平台层 / 后端 / 双前端 / 测试夹具 / 宪章平台范围 |
| ADR-0055 | OS 原语抽象层与 UTF-8 单一文本契约 | Accepted（2026-12-29 用户批准；L2，按决策 6 切片 S1–S4 逐卡实施，S1 自 `TC-0211` 起） | 标准库 / 编译器源码 / 双前端 / 平台层 / 后端运行时 / 文本编码 |
| ADR-0056 | 条件编译属性 `#[cfg]`（顶层声明与导入的编译期静态剔除） | Accepted（2026-12-29 用户批准，L3；实施卡 `TC-0214` 已完成，`FR-37`/`T-23`） | 语言语法 / 双前端 parser / 目标上下文 / 确定性固定点 / NP-14 |
| ADR-0057 | interned `TypeId` 与 `TypeTable` 类型池重构（T3a / NP-09） | Accepted（2026-12-29 用户批准，L3；S1+S2 实施见 `TC-0236`） | 类型系统 / AST / IR / 后端 / 泛型与函数指针 |
| ADR-0058 | 内存模型前置基建 M1：局部变量确定性初始化检查与 `errdefer` 错误早退清理 | Accepted（2026-12-30 用户批准，L3；实施见 `TC-0260`） | 词法 / 语法 / 语义检查 / 双前端 / `defer` 与 `?` 降级 |
| ADR-0059 | 内存模型 M2：`linear` 线性资源标记、三态消费检查与跨边界原语 | Accepted（2026-12-30 用户批准，L3；实施见 `TC-0261`） | 词法 / 语法 / `TypeTable` / 三态数据流 / 双前端 / `unsafe` |
| ADR-0060 | 内存模型 M3：借用独占性、非逃逸引用/视图、返回借用绑定与全局可变隔离 | Accepted（2026-12-30 用户批准，L3；M3b 采纳函数内精简版 Polonius CFG/loan 数据流；按 M3a → M3b → M3c 逐卡实施） | 语义检查 / 双前端 / `sema_mem.mtm` / `unsafe` / 预置库视图 |
| ADR-0061 | 内存模型 M4a：`MaybeUninit(T)` 与确定性初始化规则收紧（策略 A） | Accepted（2026-12-30 用户批准，L3；`TC-0268` 已落地） | `core` / 确定性初始化 / 双前端 / `sema_mem.mtm` / `unsafe` |
| ADR-0062 | 内存模型 M4b：`NonBlockingAllocator`、`Arena-1/2` 与 `new`/`delete` 淘汰策略 | Accepted（2026-12-30 用户批准，L3；N-B + D-A，按 M4b-1/2/3 实施） | `alloc` / `trait` / 双前端 / 显式分配器 |
| ADR-0063 | 内存模型 M4c：五档原子内存序与切片边界检查 / `get_unchecked` | Accepted（2026-12-30 用户批准，L3；`Ordering::*` + 常量越界报错，按 M4c-1/2 实施） | 原子/屏障 / IR / x64 后端 / 双前端 / 切片与数组边界检查 |
| ADR-0064 | 内存模型 M4d：SSA `noalias` 标记与边界检查消除优化 | Accepted（2026-12-30 用户批准，L3；`NA-A` + `BC-A` + 4 项统计，按 M4d-1/2 实施） | SSA IR / 优化遍 / 屏障保护 / 边界检查消除 |
| ADR-0065 | 零堆不可变 `str` 切片与独立 Unicode 标量 `rune`（NP-10 / T3b） | Accepted（2026-12-30 用户批准，L3；按 S1 → S2 实施） | 类型系统 / 词法 / 双前端 / freestanding / UTF-8 |
| ADR-0066 | 单元类型 `()` 与元组 `(A, B)`（NP-14） | Accepted（2026-12-30 用户批准，L3；Q1=A, Q2=A, Q3=B，按 S1 → S2 实施） | 类型系统 / 词法 / 双前端 / 泛型 / 解构 / match |
| ADR-0067 | 永不返回类型 `never`（NP-14） | Accepted（2026-12-31 用户批准，L3；定名 `never`，Q1=B, Q2=A, Q3=A；实施见 `TC-0285`） | 类型系统 / 词法 / 双前端 / `panic` / 发散检查 |
| ADR-0068 | 原生非标签 `union` 类型（NP-14） | Accepted（2026-12-31 用户批准，L3；Q1=A, Q2=B, Q3=B；实施见 `TC-0286`） | 类型系统 / 词法 / 布局 / 泛型 / `unsafe` / 双前端 |
| ADR-0069 | 范围类型 `Range(T)` 与范围字面量（NP-14） | Accepted（2026-12-31 用户批准，L3；Q1=A, Q2=A, Q3=B；实施见 `TC-0287`） | 类型系统 / 词法 / `core` / 双前端 |
| ADR-0070 | 全源码可信自举策略（先路线 A `stage0-posix`/TinyCC，远期演进至路线 B） | Accepted（2026-12-31 用户批准方向，L2；不改 I-04 与默认工具链，切片待开卡） | 自举 / 工具链 / 跨仓 `tatum` |
| ADR-0071 | Minimal DWARF `.debug_line` Contract via Tatum Source Markers（CM-10） | Accepted（2026-12-31 用户批准，L2；复用 `tatum` `%line` 与 `-g`，S1 见 `TC-0336`） | IR / backend / platform / 跨仓 `tatum` |
| ADR-0072 | L2 Driver Boundary (`NP-15`) and Elimination of `convert_masm_to_linux` Shim（CM-12） | Accepted（2026-12-31 用户批准，L2；S1→S3 待开卡） | L2 compiler / driver / ABI / bootstrap |
| ADR-0073 | L2 Compiler IR and SSA Strategy（CM-20） | Accepted（2026-12-31 用户批准，L2；Option A 现行，Option B 触发式延后） | L2 compiler / IR / optimization / bootstrap |
| ADR-0074 | Synchronize Charter Scope and Non-Goals with Implemented Capabilities（CM-04） | Accepted（2026-12-31 用户批准，L3；不变量 `I-01`～`I-12` 不变） | Charter / scope / non-goals |
| ADR-0075 | Restricted `comptime` Evaluation and Enhanced `static_assert`（CM-13） | Accepted（2027-01-01 用户批准；S1 见 `TC-0341`） | Language / frontend / diagnostics / dual-frontend |
| ADR-0076 | Hardware Packed Struct Bitfields（CM-14） | Accepted（2027-01-01 用户批准；S1 见 `TC-0345`，S2 见 `TC-0346`） | Language / layout / IR-gen / dual-frontend |
| ADR-0077 | Zero-Heap Dynamic Trait Objects（`dynamic(Trait)`, CM-15） | Accepted（2027-01-01 用户批准；v1 采纳显式 `as_dynamic(Trait, ptr_or_ref)`，S1 待开卡） | Language / type system / IR / dual-frontend / freestanding |
| ADR-0078 | Migrate License from MIT to Apache-2.0 and Enforce English SPDX Headers | Accepted（2027-01-01 owner 批准 D-02；`TC-0348`） | License / governance / tools / docs |
| ADR-0079 | Contextual Integer Literal Typing and Nominal `CStr` with `c"..."` Literals（CM-21） | Accepted（2027-01-01 用户批准：无后缀推导+歧义报错、名义 `CStr`+`c"..."`） | Language / frontend / ABI / dual-frontend |
| ADR-0080 | Retire Legacy L1 Single-File Bootstrap and Rename Multi-Module Bootstrap to `stage{1,2,3}` | Accepted（2027-01-01 已批准并实施；实施卡 `TC-0353`） | Bootstrap / tools / CI / tests |
| ADR-0081 | Unified Compiler Stage Naming (`matumc-stage{0,1,2,3}` and `matumc`) | Accepted（2027-01-01 已批准并实施；实施卡 `TC-0354`） | Build / bootstrap / tools / tests / docs |
| ADR-0082 | Build-Input Constant Injection and Product Version Identity | Accepted（2027-01-02 用户批准：决策 1 选 A、决策 2 选 3、决策 3 选 B；实施卡 `TC-0366`） | Language / CLI / build / tools / docs |
| ADR-0083 | Hardened `#[naked]` / `#[interrupt]` Contracts and SMP Constraints（CM-22） | Accepted（2027-01-02 用户批准：1A + 2A） | Language / x64 backend / dual-frontend / freestanding / SMP |
| ADR-0084 | CPU Feature Gating (`--target-feature`), Scalar Ops, and SSA Auto-Vectorization（CM-16） | Accepted（2027-01-02 用户批准：1B + 2A 零运行时开销 + 3C + 4A） | CLI / frontend / IR / SSA / x64 backend / dual-frontend |

## 4. 编写规则

1. **必须写备选方案与否决理由**。没有备选的 ADR 只是通知，不是决策记录。
2. **必须写负面后果**。只列好处的 ADR 会让后来者无法判断何时该推翻它。
3. **必须写复审触发条件**（可观测、可判定的信号），不能写"必要时"。
4. **必须做不变量合规检查**：逐条确认不违反 `../charter.md` §5 的 I-01～I-12。
5. **必须关联 FR / NFR 与追踪矩阵**，并同步 `../traceability.md`。
6. 结论要可证伪：写"因为 X 所以选 A"，而不是"A 是业界最佳实践"。
7. frontmatter 字段齐全（ADR 用 `adr_id`），`status` 属于 §2 的合法值。
8. **必须含完整的正/反代码示例**（对齐 `../technology-selection.md` 顶部编写原则）：服务于架构设计师、开发人员、测试人员、普通使用者、学生与教育从业者等不同角色，不仅讲清怎么写，还要讲清为什么这么设计而非那样设计；禁止用表格里的一行伪代码或一句摘要代替代码块。

## 5. 与其他文档的关系

```
需求(03) ──产生──▶ ADR(本目录) ──约束──▶ 设计(05/06) ──落地──▶ 代码
   ▲                    │                                      │
   └──────── traceability.md 双向校验 ─────────────────────┘
```

`python tools/check_docs.py` 会验证：编号连续、frontmatter 完整、状态合法、所有 `ADR-NNNN` 引用都能在索引中找到对应文件、索引与实际文件一致。
