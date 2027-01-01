---
title: ADR-0016 采用四层代码组织模型（Package / Module / Namespace / Symbol）
adr_id: ADR-0016
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0016 采用四层代码组织模型（Package / Module / Namespace / Symbol）

## 状态

**Accepted（2026-12-10，funnyddq 批准）**。分级 **L3**：解禁宪章 Non-goals、取代 ADR-0005、改语言行为与跨模块契约。

**批准的是方向，不是实现。** Accepted 只表示四层模型成为正式目标；下列事实在未落地切片前仍保持现状，不得因本 ADR 已 Accepted 就写成已实现：

- 模块系统当前实现仍以 ADR-0005「文件级模块 + `<模块>__<原名>` 重命名」为准；ADR-0005 已标 `Superseded`，但代码与用例仍是该模型，直到 T-16 逐项落地；
- 宪章 §3.2「包管理与依赖解析」已从 Non-goal **解禁为目标**，但实现状态为待办；「稳定二进制模块 ABI / 独立目标文件」**不解禁**（D3 边界）；
- 链接仍复用 host 工具链（MSVC `link.exe` / NASM），Windows 侧为 Visual Studio 2026 的 `link.exe`。

本 ADR 只记录**目标模型与解禁边界**，不涉及实现；实现拆为后续任务卡（T-16 切片），逐项落地、逐项验收。受控文档中的目标态与现状态必须分写，遵守 P-04 / I-07。

## 背景

使用者 2026-12-10 提交四层架构提案，主张把下列四者严格分离并作为 Matum 的正式组织模型：

| 层 | 职责提案 | 对应载体 |
| --- | --- | --- |
| Package | 分发单位：唯一身份、版本、依赖、构建配置、发布 | `matum.toml` / `matum.lock` |
| Module | 编译单位：接口、实现、导出、依赖、可见性 | `module` / `import` / 可见性修饰符 |
| Namespace | 名称组织：类型、函数、变量、常量的逻辑层次 | `namespace`，分隔符 `::` |
| Symbol | 语言实体：Struct / Enum / Function / Variable / Constant / Type | 语言内建 |

配套决策（使用者已明确）：

1. **链接器沿用 host 工具链**：Windows 侧使用 Visual Studio 2026 的 `link.exe`（即现状 `ml64` + `link`），
   不引入 `tatum-link`。本 ADR 不授权任何自研链接器、目标文件写入或稳定二进制模块 ABI。
2. **源码语法沿用现状**：`.mtm` 后缀、`function`/`let`（无 `var` 关键字，见约束 C6）、类型标注 `name: Type`；
   提案文稿中的 `fn` / `var` / `->` / `usize: address` / `.mat` 示例一律**不采纳**。
3. 其余按四层提案推进。

现状对照（本 ADR 要改变的处，均给出权威出处）：

| 项 | 现状 | 出处 |
| --- | --- | --- |
| 模块 | 一文件一模块，`module name;` 用 `.` 分段，合并时符号改名 `<模块>__<原名>` | ADR-0005、`design/keywords.md` §3 |
| 导入 | `import "path" [as alias];` 整文件导入；`export` 只覆盖顶层函数与全局变量 | ADR-0005、FR-17 |
| 可见性 | 两级：顶层 `export` / 默认私有；struct/class/enum 靠限定名访问 | FR-17、ADR-0005 |
| 包管理 | 宪章 Non-goal：只有库搜索路径，无版本、无仓库、无锁文件 | 宪章 §3.2、FR-18 |
| 稳定 ABI | 宪章 Non-goal：不产独立目标文件、不做稳定二进制模块 ABI | 宪章 §3.2、ADR-0006 |
| 标准库 | 预置库直接注入根模块，无 `matum::` 根命名空间 | 术语表「预置库」、`design/design.md` §1.6 |

## 约束

- **C1**：I-01 编译管线单向、I-04 目标码经外部汇编器与链接器落地、I-05 自举固定点 stage1 = stage2，均不得违反。
- **C2**：自举前端 `matumc.mtm` 目前不支持 `module`/`import`/`export`（ADR-0004、FR-20 对照表）。任何新语法若进入自举链，须先解决双前端一致性。
- **C3**：根模块的 `main`、`print` 等符号必须保持原名，否则预置库入口与运行时失效（ADR-0005 决策 4）。
- **C4**：术语表（`glossary.md`）是术语唯一出处；新增 Package / Namespace / Symbol 概念须先改术语表并给出「禁止用法」。
- **C5**：零第三方依赖（P-06、ADR-0002）；编译器本体只用 C11 + 平台 API。清单文件解析若 TOML 需自写或改用已有标准库能力，不得引入依赖。
- **C6**：源码语法沿用现状——后缀 `.mtm`、`function` / `let`（**无 `var` 关键字**）、类型标注 `name: Type`，
  权威出处为 `design/keywords.md` §3。提案中的 `fn` / `var` / `->` / `usize: address` / `.mat` 示例
  一律不采纳；若某层设计确实需要新语法，须另开 ADR 逐项申请，不能随本 ADR 一并带入。

## 决策（目标模型）

**一句话**：Matum 正式采用 Package（分发）/ Module（编译）/ Namespace（名称）/ Symbol（实体）四层分离模型；
链接层继续由 host 工具链承担，本 ADR 不授权自研链接器或稳定二进制模块 ABI。

### D1 四层职责边界

1. **Package（分发单位）**
   - 清单文件 `matum.toml`、锁文件 `matum.lock`。
   - 字段至少含：名称、稳定唯一 ID、版本、依赖、构建配置、发布信息。
   - Package 身份是名称解析的**外部边界**：不同 Package 的同名 Namespace 不得冲突。
   - `package` 可见性按**同一 Package 身份（`[package].id`）**判定，不得退化为无身份区分的布尔标记（跨包合并编译时，不同 Package 的模块互相不得访问对方的 `package` 符号）。
   - Package 不直接决定符号的 Namespace，也不与仓库一一绑定。

2. **Module（编译单位）**
   - 一个 Module 可由多个源文件组成；一个源文件只属于一个 Module。
   - 有明确的公共接口入口；接口与实现可分离，但必须同属一个 Module。
   - 依赖关系构成有向无环图，环在编译期报错。
   - **同一 `[[module]]` 内允许多个 Namespace（放宽模式，2026-12-30 定案）**：`[[module]]` 是纯物理编译/分发/依赖单元，不与单个 Namespace 绑死。同一 `[[module]]` 下的不同 `.mtm` 源文件可以各自声明不同的 `namespace`（例如 `core` 模块内同时包含 `core`、`core::memory`、`core::bytebuffer`）；符号的逻辑归属按其所在源文件的 `namespace` 记录（`ModuleSymbol.ns_name`），`.mtmi` 按完整 `<ns>::<sym>` 路径导出。未显式声明 `namespace` 的源文件归入该 Module 的默认作用域。
   - **freestanding `std` 分层门禁**：保留无 `matum.toml` 单文件与 `stdin`/`stdout` 编译能力；在 `--target=x64-freestanding` 下，清单模式校验 `[[module]].layer = "std"` 与源码 `namespace std` / `namespace std::*`，无清单模式校验 `namespace std` / `namespace std::*`。
   - 可见性三层：默认（当前 Module）/ `package`（当前 Package）/ `public`（外部 Package）。
   - 导出只暴露 Public 接口，不自动重导出依赖模块；跨模块 `use` 在清单模式下受 `[[module]].deps` 依赖图边界约束。

3. **Namespace（名称组织）**
   - 纯逻辑概念，不与目录、Module、Package 强制绑定。
   - 同名 Namespace 可由多个 Module 共同贡献声明。
   - **彻底退役源码级 `module` 关键字（一步硬切，2026-12-30 定案）**：
     - 从 C11 与 L2 双前端词法/语法彻底删除 `TOK_MODULE` / `module` 保留字，源码顶部**唯一**的逻辑层次声明为 `namespace <a::b>;`（每文件至多一次，位于其它声明之前）。
     - AST 使用 `namespace_name` / `namespace_line`（取代原 `module_name` / `module_line`），物理编译单元名仅由 `matum.toml` 的 `[[module]].name` 决定；无清单单文件/`import` 模式下，物理 mangle 前缀沿用既有规则（按文件名/下标生成）。
     - 全仓存量 `module` 声明（`src/lib/*.mtm` 与测试文件）同批迁移为 `namespace <a::b>;`。
     - **重复名校验边界**：`duplicate module name` 仅针对 `matum.toml` 中的 `[[module]].name`，**不得**应用于 `namespace <a::b>;`。在清单模式与 `import` 模式下，多个源文件声明同名 `namespace` 均合法。
     - **整体导入聚合与歧义报错**：当多个 Module 共同贡献同一 Namespace 时，`use <ns> [as <alias>];` 暴露的是所有可达参与模块中可见符号的**合并视图**，不得按模块遍历顺序以后写覆盖前写；`use <ns>::<sym>;` 或 `<alias>::<sym>` 若在多个参与模块中同时命中可见符号，必须报 **`ambiguous symbol`** 编译期错误（禁止取首个命中）。
   - 允许显式 `namespace ...;` 声明与不声明的 Module 默认作用域两种形态。
   - **分隔符与关键字的落地方式由 ADR-0017 定案（L2，Accepted）**：`::` 限定命名空间、`.` 访问成员，别名限定全改为 `::`。

4. **Symbol（语言实体）**
   - Struct / Enum / Function / Variable / Constant / Type 为语言内建实体，归属某个 Namespace。
   - 不改变现有类型语义（定宽整数、无隐式整数转换、指针/数组/struct/class/enum），
     本层只规定实体的归属与可见性，不新增类型。

### D2 依赖与版本（Package 层）

- 依赖来源：Registry / Git / Local Path 三类；清单中区分「依赖别名」与「Package 正式名称」。
- 版本遵循 Semantic Versioning；`matum.toml` 表达约束，`matum.lock` 固定解析结果与校验和，保证可复现。
- 支持 Workspace：根清单声明 members，统一版本策略与构建；每个 Package 仍可单独构建与发布。
- **解禁宪章 §3.2**：「包管理与依赖解析」从 Non-goal 移出。

### D3 编译目标与产物

- 编译目标采用 Target Triple + Target 配置（ABI、运行环境、链接方式）；Build Profile 至少 debug / release / kernel。
- 产物类型：Object / Static Library / Shared Library / Executable / Kernel Image / Interface Cache；
  Package 与产物不强制一对一。
- **边界（对应决策前提 1）**：本 ADR **只授权产物类型这一抽象**；Windows 侧的链接实现继续使用 Visual Studio 2026
  的 `link.exe`（现状 `ml64` + `link`，见 `src/platform/windows/win_masm.c`）。不引入 `tatum-link`，
  不自研汇编器/链接器，不写目标文件，不做稳定二进制模块 ABI（I-04、ADR-0006 不变）。
  「Static Library / Shared Library / Interface Cache」等产物若要真正落地，须另开 ADR 逐项解禁并说明实现路径。

### D4 标准库

- 标准库根 Namespace 采用 `matum`：`matum::core` / `matum::memory` / `matum::collections` / `matum::io` /
  `matum::filesystem` / `matum::network` / `matum::sync` / `matum::atomic` / `matum::process` /
  `matum::thread` / `matum::time` / `matum::math` / `matum::encoding` / `matum::platform`。
- Standard Library 与 Runtime 分离：内核/裸机可只导入 `matum::core` / `matum::memory` / `matum::atomic`，无需完整运行时。
- `core` 不依赖操作系统；`atomic` 对应语言内存模型；`sync` 建立在原子操作之上；系统接口不放进 `core`。

### D5 与 ADR-0005 的关系

- ADR-0005「一文件一模块 + 前缀重命名」与本 ADR 的「一模块多源文件 + Namespace 独立」不兼容。
- 本 ADR 一旦 Accepted，须在同一批把 ADR-0005 标为 `Superseded`，并指向本 ADR。
- 过渡期以 ADR-0005 为现状事实；不得在文档里宣称新模型已实现。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 采纳四层模型（本 ADR） | Namespace/Module/Package/Library 职责正交；支持多 Package 协作、可复现依赖、增量编译接口；与使用者长期目标一致 | 与现状差异大；双前端一致性、术语表、需求/追踪/路线图均需连锁更新；语法分隔符仍需另议 | **已采纳（2026-12-10）** |
| B 保持 ADR-0005 文件级模块 + 库搜索路径 | 实现已落地、测试全绿、固定点已证；零迁移成本 | 无包管理/版本/锁文件；模块不能多文件；同名 Namespace 跨包冲突无边界；封装只有两级 | 否决：不满足使用者四层目标 |
| C 只做 Package 层（清单/锁/版本），模块与 Namespace 保持现状 | 迁移小，先解决依赖分发 | 四层未分离；Namespace 仍无 Package 边界，同名冲突问题未解 | 否决：可作为实施切片，但不作为目标模型 |
| D 采用 `tatum-link` 作为链接器 | 自有链接器、可控动态链接、覆盖多平台 | 需改宪章 Non-goal、L3 变更；CRT 依赖尚未验证；使用者已明确暂不采用 | 否决（本轮）：使用者决定沿用 MSVC `link.exe` |

## 理由

- **四层正交是提案的核心主张**：Namespace 是逻辑概念、Module 是编译概念、Package 是分发概念、Library 是链接概念。
  现状把「文件 = 模块 = 命名空间边界」三者合一，跨包同名与模块多文件两个需求都无法表达。
- **行业对比取舍（为什么走 C# / C++20 路线而非 Rust / Go）**：
  - Rust/Go/Swift/Zig 将「编译单元」与「命名空间」绑死为一棵封闭树，规则更少；
  - Matum 面向 OS 内核与多架构裸机（例如 `arch_x86_64` 与 `arch_riscv64` 同时向 `kernel::arch::mmu` 贡献符号），采用 **C# / C++20 的解耦路线 + Cargo 式 `matum.toml`** 更自然，无需为多架构拼装额外套一层重导出胶水。
  - 代价是编译器需维护「物理 `[[module]]` ↔ 逻辑 `namespace`」映射、合并视图与歧义报错。
- **为什么彻底退役 `module` 关键字（一步硬切）**：
  - 同时保留 `[[module]]`（清单）与 `module`（源码）会造成两套重叠语法与心智负担；彻底退役后，物理模块只写在 `matum.toml`，源码只写 `namespace`，职责零重叠。
- **为什么选「放宽模式」（1 个 `[[module]]` 可含多个 `namespace`）**：
  - 若强制 1 `[[module]]` = 1 `namespace`，仅 `src/lib/` 就需拆出约 10 个 `[[module]]`，`compiler/src/` 需拆出 12 个 `[[module]]`；
  - 放宽模式下，`src/lib/` 恰好对应 `core` / `alloc` / `std` 3 个 `[[module]]`，`compiler/src/` 可按层合并为 1～3 个 `[[module]]`，而逻辑 `namespace` 保持细粒度不变，只需把 `ns_name` 从 `Module` 下沉到 `ModuleSymbol`。
- **为什么不强制所有编译都带 `matum.toml`**：
  - 全局强制 `matum.toml` 会破坏自举 `stdin`/`stdout` 管道（I-05）与数百个单文件测试用例；
  - 改为：**清单模式**支持 `[[module]].layer = "std"` 与源码 `namespace std` / `std::*` 双重门禁，**无清单单文件模式**继续可用并按 `namespace std` / `std::*` 拦截 freestanding 越层。
- **Package 身份作为名称解析外部边界**解决了「两个第三方 Package 都有 `namespace common`」时的冲突问题；
  现状只靠 `<模块>__<原名>` 重命名，没有 Package 身份这一层。
- **链接层维持 host 工具链**符合使用者的现实约束：Windows 侧 `ml64` + `link` 已跑通全部用例与固定点；
  改用 `tatum-link` 需额外 L3 与 CRT 验证，本轮不划算（见备选 D）。
- **语法沿用现状**避免把整份提案的示例语法一次性带入：类型标注、关键字、文件后缀牵动 lexer/parser/自举/全部测试；
  提案示例只是表达设计意图，不是语法规范。
- **可证伪**：若落地时发现四层无法通过双前端一致性验证（C2）或固定点（C1），应以实测结果修订本 ADR，而不是绕开门禁。

### 边界情况速查矩阵

| 场景 | 预期行为 |
| --- | --- |
| 源码顶部写旧 `module foo;` | **编译错误**（`module` 关键字已彻底退役） |
| 源码文件省略 `namespace` | 合法；符号归属当前 `[[module]]`（或单文件）的默认作用域 |
| 同一文件出现两次 `namespace` 或不在文件顶部 | **编译错误**（每文件至多声明一次，须位于其余声明之前） |
| 两个不同文件（清单或 `import` 模式）声明同名 `namespace` | **合法**；`duplicate module name` 仅检查 `[[module]].name` |
| 同一 `[[module]]` 内多个源文件声明**不同** `namespace` | **合法**（放宽模式）；每个符号按所在文件记录 `ns_name` |
| `matum.toml` 中两个 `[[module]]` 同名 | **编译错误**（`duplicate module name`） |
| 多模块贡献同一 `namespace`，`use ns [as alias];` | 暴露所有可达参与模块中可见符号的**合并视图**，不得后写覆盖前写 |
| 多模块贡献同一 `namespace` 且导出同名符号，经 `use ns::sym;` 或 `alias::sym` 引用 | **编译错误**（`ambiguous symbol`），禁止按遍历顺序取首个命中 |
| 清单模式下 `use` 引用未在 `[[module]].deps` 声明的同包模块 | **编译错误** / 不可见（受依赖图边界约束） |
| 无 `matum.toml` 单文件 / `import` / `stdin→stdout` 自举 | **合法**；物理 mangle 前缀沿用既有文件名/下标规则 |
| `--target=x64-freestanding` 遇到 `namespace std` / `namespace std::*` 或 `[[module]].layer = "std"` | **编译错误**（拒绝 `std` 层） |

## 后果

- **正面**：明确目标模型与实施顺序；Package 身份成为跨包冲突的外部边界；依赖可复现；后续各层可独立出 ADR 与任务卡。
- **负面**：
  - 破坏性变更：ADR-0005 被取代，现有模块语法的语义要重定义；所有 `.mtm` 源码、测试、文档需迁移。
  - 自举前端 `matumc.mtm` 不支持模块系统（C2），新语法若进入自举链，固定点验证成本显著上升。
  - 解禁包管理后需要实现 TOML 解析、锁文件、校验和，零依赖约束下工作量不小（C5）。
  - `::` 分隔符与现有 `.` 的共存已由 ADR-0017（L2，Accepted）定案：`::` 限定命名空间、`.` 访问成员，
    别名限定全改 `::`；风险 D1.3 由该 ADR 的 D1/D4 约束与 T-16 切片复验缓解，迁移完成前二义性风险仍在。
  - Standard Library 与 Runtime 分离会使预置库注入方式重写，影响 `src/lib` 边界与所有入口符号（C3）。
- **中性 / 后续义务**：
  - 本 ADR 生效时已完成（2026-12-10 全量文档同步）：术语表新增 Package / Namespace / Symbol 条目；
    需求与追踪矩阵补行；路线图新增实施任务 T-16；`design/module-design-deprecated.md` 草案收敛并被替代。
  - 每个落地切片仍按 `process/change-control.md` 单独判级、开卡、同步文档、跑门禁。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 管线单向 | 是 | 目标模型保留单向分层；Package 解析在 module 阶段之前，具体插入点须在 L2 ADR 定案 |
| I-02 `src/ir/` 平台无关 | 否 | 四层模型属前端与组织层，不涉及 IR 方言 |
| I-03 语义只解析一次 | 待评估 | Namespace 名称解析与可见性检查若分散到多阶段会违反；实施 ADR 必须保证单次解析 |
| I-04 目标码经外部汇编器与链接器 | 否 | D3 明确继续用 MSVC `link.exe`，不写目标文件 |
| I-05 自举固定点 | 是 | C2 风险；任何进入自举链的语法变更须以 stage1 = stage2 为验收门禁 |
| I-06 每个语言特性有测试 | 是 | 各层切片均需配套用例与 `compile_error` 行号断言 |
| I-07 文档与实现一致 | 是 | 本 ADR 已 Accepted 但四层模型尚未实现，受控文档已将目标态与现状态分写；现状态仍为 ADR-0005 模型 |
| I-08 受控文档 +0.1 | 是 | 本 ADR 与两份索引的登记按 `doc_version.py` 执行 |
| I-09 生成物不是事实源 | 否 | — |
| I-10 契约变更先有 Accepted ADR | 是 | 本 ADR 即为该变更授权记录（Accepted，2026-12-10）；具体切片仍按各层 ADR / 任务卡单独判级 |
| I-11 每条 FR 可追 | 是 | 需新增 FR 行并在追踪矩阵映射，实施前完成 |
| I-12 平台代码仅在 platform/backend | 否 | 链接器仍由 `src/platform/windows/` 调用 |

## 复审触发条件

1. 双前端一致性验证失败：`matumc.mtm` 无法在可接受的改动范围内支持新 Module / Namespace 语法，或固定点连续两次失败。
2. 名称解析出现无法消解的二义性：`::` 与现有 `.` 共存导致限定名、成员访问、枚举变体三者无法唯一判定
   （分工已由 ADR-0017 定案；**已由 TC-0028 收口关闭**：双前端分隔符规则落地、存量迁移完成、旧写法升 error，二义性未出现。此条保留作历史触发条件记录）。
3. Package 身份与 Repository 解耦后，出现无法稳定定位依赖身份的实际案例（迁移仓库即失效）。
4. 实施切片显示 `matum.toml` 解析必须引入第三方依赖才能完成 —— 触发 C5 复审，重新评估清单格式。
5. host 链接器（MSVC `link.exe`）无法满足 Static/Shared Library 产物需求 —— 重新评估备选 D（`tatum-link`）。

## 关联

- 需求：FR-17、FR-18（模块与库搜索路径）；需新增四层模型相关 FR 行。
- 受影响的既有 ADR：ADR-0002（零依赖）、ADR-0004（自举 I/O）、ADR-0005（模块模型，拟 Superseded）、
  ADR-0006（外部汇编器与链接器）、ADR-0013（内联汇编 tatum 子集）。
- 文档：`../charter.md` §3.2、§5；`../glossary.md`；`../requirements.md`；
  `../high-level-design.md`；`../low-level-design.md`；`../traceability.md`；
  `../design/module-design-deprecated.md`（Draft）；`../design/keywords.md` §3；`../plan/roadmap.md` T-09。
- 追踪矩阵：`../traceability.md` 需为 FR-17 / FR-18 增补映射行。
