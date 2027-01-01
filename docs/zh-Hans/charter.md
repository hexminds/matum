---
title: Matum 项目宪章
doc_id: CHARTER
version: 0.15
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum 项目宪章

> 本文件为 [`docs/charter.md`](../charter.md) 的中文译文镜像；英文文档为唯一事实源，只改本镜像无需升级版本号。

本文件是项目的**最高约束**。任何设计文档、代码、任务卡或 AI 输出与本文件冲突时，以本文件为准；确需改变时，先按 `process/change-control.md` 走 L3 变更并新开 ADR。

## 1. 愿景与定位

Matum 是**自举的系统编程语言及其编译器**。它用 C11 写一个宿主前端（`src/`），用 Matum 自己写单文件 L1 自举前端（`matumc.mtm`）与多模块 L2 自举编译器（`compiler/src/`，28 个模块），两者把同一份源码降级为 x86-64 汇编，再由平台工具链汇编链接成可执行文件。

一句话定位：*一门语义显式、输出确定、能编译自己的小型系统语言*。

它不是「又一个 C 替代品」：Matum 不追求与 C/C++ 语法兼容。它追求的是**把语义写清楚、把行为钉死、让编译器自己证明自己**——固定点自举（相邻阶段产物逐字节一致）是本项目最重要的正确性信号；在此基础上，C11 与 L2 前端均已支持 `-O1` 受控优化（见 §3.2），但暂不追求 LLVM 级重型循环优化与自动向量化。

## 2. 用户与价值主张

| 角色 | 核心诉求 | Matum 的承诺 |
| --- | --- | --- |
| 语言使用者 | 类型宽度、整数溢出、指针语义都写得明明白白 | 语义显式：无隐式整数转换、固定位宽、可预测布局 |
| 编译器开发者 | 改一处不牵连全局，加后端不动前端 | 四层单向管线，平台差异只出现在 backend/platform 层 |
| 自举维护者 | 两个前端行为一致，不一致能立刻发现 | 固定点比对 + `bootstrap` 套件 |
| 教学/研究读者 | 能在一两天读懂整条编译链路 | 单文件编译、无第三方依赖、文档与实现一一对应 |

## 3. 范围边界

### 3.1 当前范围内

词法、语法、包/模块/命名空间（`T-16` 四层模型已落地，`module` 关键字已退役）、类型系统（定宽整数含 `i128`/`u128` / 浮点 / `str` / `rune` / `()` / 元组 / `never` / `union` / `Range` / 指针 / 引用 / 数组 / struct / class / 带负载 enum / 单态化泛型 / 受限函数指针）、三地址码与 Block-Argument SSA 降级（C11 默认 `-O1`）、x86-64 汇编发射（Windows MASM/COFF64；Linux C11 前端 Tatum 原生语法与 ELF64/SysV AMD64；**macOS x86_64 hosted 目标已落地，`ADR-0054` / `MAC-01`～`14`**；**UEFI 目标 `--target=uefi` 已落地，`ADR-0031` / `TC-0284`**）、**16 位 8086 实模式 ROM 目标**（ADR-0014，2026-11-18 接受，探针中：经外部 NASM `-f bin` 产 flat 镜像，无链接步骤）、平台汇编链接封装、三层预置标准库（`core` / `alloc` / `std`）、自举与固定点验证、Python 3 测试套件与报告。

### 3.2 明确不做（Non-goals）

| 不做项 | 原因 |
| --- | --- |
| 垃圾回收 / 自动内存管理 | 语言定位是显式所有权与确定性资源管理；`new`/`delete` 已按 ADR-0062 / TC-0272 淘汰，改由显式 `Allocator` / `Arena` / `linear` / `errdefer` 承担 |
| JIT / 解释执行 | 只做 AOT 编译到汇编；解释器与运行时是另一套工程 |
| 自研汇编器与链接器 | 复用 `tatum`/`tatum-link`、`ml64`/`link`、`nasm`；自研会让"编译器是否正确"无法与工具链解耦（ADR-0006） |
| 重型优化编译（LLVM 级多面体循环优化、自动向量化） | C11 已默认启用 `-O1`（Block-Argument SSA 常量折叠/DCE/叶子内联/`noalias`/边界检查消除/线性扫描寄存器分配 + 后端窥孔，`ADR-0029`/`0064`），L2 已支持 `-O1` 局部窥孔/强度削减/宽拷贝/叶子寄存器缓存（`ADR-0073`）；更重的循环优化与自动向量化暂不在当前范围 |
| 与 C/C++ 源码级兼容 | 仅保留 `extern` 调用与类型别名层面的互操作；语法兼容会绑架设计 |
| ~~包管理与依赖解析~~（ADR-0016 已解禁并落地 `T-16`） | 四层模型含 `matum.toml`/`matum.lock`、SemVer 求解、`--resolve`/`--fetch`/`--verify-lock` 与 `core`/`alloc`/`std` 已落地 |
| 稳定的二进制模块 ABI | 模块经 `.obj`/`.mtmi` 编译后由宿主链接器连接，不承诺跨编译器版本的稳定二进制模块 ABI，I-04 不变 |
| `dyn Trait` 动态擦除、闭包、宏系统 | 静态 `trait`（含 `Allocator`/`NonBlockingAllocator` 完整签名族、`VecCore` 与 `Arena` 参考实现，ADR-0034/0035/0062）已落地；`dyn Trait`（`CM-15`）、闭包与宏系统未实现，引入须先过 ADR |
| ~~泛型~~（ADR-0028 已解禁并落地） | 单态化参数化类型与函数已双前端落地（`TC-0101` 等） |
| ~~函数指针~~（ADR-0026 已解禁并落地） | `function` 类型与间接调用已双前端落地（`TC-0097` 等） |
| 32 位 x86、ARM / RISC-V 后端 | Windows x64 是主目标，Linux x86-64 C11 后端与 **macOS x86_64 hosted 目标（ADR-0054，`MAC-01`～`14`）** 及 **`--target=uefi`（ADR-0031，`TC-0284`）** 已落地；**16 位 8086 实模式 ROM 是第二种目标架构**（ADR-0014，探针中）。ARM/RISC-V 与 32 位 x86 暂不在当前范围 |
| IDE、LSP、调试器、包搜索 | 属工具生态，不是编译器内核职责 |

**新增能力前先查这张表。** 把 Non-goal 顺手做掉是本项目最主要的范围漂移形式（例如"顺手加一个 `to_f64`"看似小，实则牵动隐式转换与 ABI）。

### 3.3 四层代码组织模型（已落地）

ADR-0016（2026-12-10 Accepted，L3）确立的四层代码组织模型：**Package（分发）/ Module（编译）/ Namespace（名称）/ Symbol（实体）** 已通过 `T-16` 系列切片落地，旧 `module` 关键字已退役（`TC-0254` / `TC-0338`），静态限定名统一使用 `::`。跨编译器版本的稳定二进制 ABI、自研链接器仍**未**解禁，I-04 保持不变。

## 4. 工程原则

| ID | 原则 | 含义与判据 |
| --- | --- | --- |
| P-01 | 确定性优先于便利 | 同一源码 + 同一编译器版本 + 同一目标平台必须产出逐字节相同的汇编；不同目标平台的方言与目标格式允许不同。任何引入目标内不确定性的改动（哈希序、时间戳、路径绝对化）不得合入 |
| P-02 | 语义显式 | 位宽、符号性、溢出、截断全部写进文档与测试；禁止"跟宿主 C 编译器一致"这种定义 |
| P-03 | 自举诚实 | C 前端与自举前端的能力差异必须逐项写明（`high-level-design.md` §3），不得用"已支持"一词掩盖差异 |
| P-04 | 文档即事实 | 文档只描述已实现能力；未实现项必须显式标注为未实现，不得以目标设计口吻混写 |
| P-05 | 诊断可定位 | 每条编译错误至少给出文件、行号与可执行的原因描述，不接受裸错误码 |
| P-06 | 不引入不必要依赖 | 编译器本体只用 C11 + 平台 API；测试与门禁只用 Python 3 标准库 |

## 5. 架构不变量（Invariants）

不变量是**任何阶段、任何任务、任何 AI 会话都不得违反**的硬约束。可静态检查的部分由 `tools/check_docs.py` 与代码审查共同覆盖。

| ID | 不变量 | 验证方式 |
| --- | --- | --- |
| I-01 | 编译管线单向：`lexer → parser → module → irgen → backend → platform`，禁止反向依赖与循环引用 | 头文件包含审查 + `check_docs.py` 的依赖规则 |
| I-02 | `src/ir/` 与平台无关：不得出现 MASM/GAS 文本、寄存器名、段名或 ABI 常量 | 静态扫描 `src/ir/` 中的方言关键字 |
| I-03 | 语义解析只发生一次：类型推断、重载选择、字段偏移只在 `irgen` 完成；发射阶段不得二次推断 | 代码审查 + `--ir` 输出比对 |
| I-04 | 目标代码必须经外部汇编器与链接器生成；编译器不自行写目标文件 | 代码审查（`platform/platform.h` 是唯一出口） |
| I-05 | 输出确定性：自举 stage1 与 stage2 的汇编 SHA256 一致 | `python tools/bootstrap.py`（比对相邻阶段汇编 SHA256） |
| I-06 | 每个语言特性必须有测试用例；`compile_error` 用例必须断言诊断文案片段，不接受"只看退出码" | 各套件 `tests/<suite>/test.py` + 追踪矩阵 |
| I-07 | 文档与实现一致：文档不得把未实现能力写成既有能力 | `check_docs.py` + 变更控制 |
| I-08 | 受控文档每次实质修改 `version` 恰好 +0.1，且升版与提交绑定 | `tools/doc_version.py` / pre-commit |
| I-09 | 生成物（`tests/test_reports/*`、`docs/site/*`、`docs/**/*.html` 历史副本）不是事实源 | 索引登记 + 评审 |
| I-10 | 语言行为、跨模块契约、后端接口的变更必须先有 `Accepted` ADR | `check_docs.py` 引用校验 + 评审 |
| I-11 | 每条 FR 可追到设计章节、ADR、模块与测试套件/用例 | `traceability.md` + `check_docs.py` 覆盖率 |
| I-12 | 平台相关代码只出现在 `src/platform/**` 与 `src/backend/**`；新增平台不改 `ir/` | 目录审查 + ADR-0007 |

## 6. 单一事实源

漂移的根源是"同一件事在两处写了、且两处不一致"。下表规定每类事实**只允许有一个权威出处**。

| 事实类别 | 唯一出处 | 允许存在的派生 | 冲突时 |
| --- | --- | --- | --- |
| 范围、原则、不变量 | 本文件 | `AGENTS.md` 摘要 | 以本文件为准 |
| 术语含义 | `glossary.md` | 无（其他文档只引用） | 以术语表为准 |
| 需求与验收标准 | `requirements.md` | 追踪矩阵、任务卡引用 | 以需求文档为准 |
| 架构决策与理由 | `adr/` 中 `Accepted` 的 ADR | 设计文档中的引用链接 | 以 ADR 为准 |
| 技术选型结论 | `technology-selection.md` | `CMakeLists.txt`、脚本注释 | 以选型文档为准 |
| 分层与数据流 | `high-level-design.md` | README 一段话概述 | 以 HLD 为准 |
| 语言行为（语法/语义/关键字） | `design/keywords.md`、`design/design.md` | `architecture.md` §6 摘要 | 以关键字与类型文档为准 |
| 模块系统现状态与库搜索路径 | `design/architecture.md` §2.3–2.4 | ADR-0005（`Superseded`，仍描述当前实现） | 以 architecture 为准 |
| 四层代码组织模型（目标态） | `adr/0016-four-layer-package-architecture.md` | 本文件 §3.3、术语表新增条目 | 以 ADR-0016 为准；未实现部分不得写成现状 |
| 内部结构与算法 | `design/architecture.md`、`implementation/*.md` | 代码注释 | 代码与文档冲突时先定设计再改一方 |
| 追踪关系 | `traceability.md` | 无 | 以矩阵为准 |
| 阶段、任务与门禁 | `plan/roadmap.md` | 任务卡引用 | 以路线图为准 |
| 当前状态与运行数字 | `development-status.md` | 无 | 以状态页（实测数字）为准 |
| 协作流程与权限 | `process/*` | `AGENTS.md` 摘要 | 以流程文档为准 |
| 某次任务的授权范围 | `tracking/task-cards/*` | 无 | 以任务卡为准 |
| 缺陷记录 | `tracking/bug-log.md` | 交接记录只写 ID | 以台账为准 |

## 7. 成功指标

| 指标 | 目标 | 测量 |
| --- | --- | --- |
| 自举固定点 | stage1 与 stage2 汇编 SHA256 一致，每次改动后复验 | `python tools/bootstrap.py` |
| 测试全绿 | 全部套件 0 失败；失败即为不可交付 | `python tools/test.py` |
| 语言行为一致性 | C 前端与自举前端的差异项全部登记，无"隐形差异" | `high-level-design.md` §3 对照表 |
| 文档门禁 | `python tools/check_docs.py` 0 error；无未登记文档 | pre-commit |
| 版本锁 | 无"改动未升版"或"一次升两级" | `tools/doc_version.py` |
| 可移植性 | 新增后端只新增 `backend/` 文件，`ir/` 零改动 | ADR-0007 复审 |

## 8. 约束与合规

- **许可**：采用 Apache-2.0 开源协议，权利人为 `Hexminds Technology Co., Ltd.`（海客汇智科技有限公司）；详见根 [LICENSE](../../LICENSE) 与 [NOTICE](../../NOTICE)（[ADR-0078](../adr/0078-apache2-license-and-spdx.md)）。
- **依赖**：编译器本体零第三方依赖；测试期工具（CMake、Python、Node）不得成为运行时依赖。
- **无网络**：编译器、测试与门禁均不发起网络请求；无遥测、无账号。
- **生成代码的可信边界**：编译器不执行用户程序；`asm { ... }` 原文透传意味着用户可写入任意汇编，这是设计上的已知边界（`security-privacy.md` §3）。
- **平台**：Windows x64 为主目标平台；Linux x86-64 C11 前端支持普通用户态目标与 `x64-freestanding` ELF64（ADR-0040）；**macOS x86_64 hosted 目标已落地（ADR-0054，`MAC-01`～`14`）**；**UEFI 目标 `--target=uefi` 已落地（ADR-0031，`TC-0284`）**；另有 **16 位 8086 实模式 ROM 目标**（ADR-0014，2026-11-18 接受，仍处探针阶段，未达可交付状态）。Linux L1/L2 自举支持范围由 ADR-0041 / ADR-0072 约束。

## 9. 文档规则

- 所有 `docs/**/*.md` 与 `AGENTS.md` 必须带 frontmatter（`title/doc_id/version/status/owner/last_reviewed/source_of_truth`），格式见 `index.md` §4。
- `Accepted` 文档的实质修改必须走 `process/change-control.md` 并 `+0.1` 升版、更新 `last_reviewed`（I-08）。
- 新增受控文档从 `version: 0.1` 起；`.ai/sessions/*`、`tracking/task-cards/*` 与 README 不属于受控文档。
- **派生文档**（根 `README.md`、`docs/index.html`）不承载契约，且必须区分「当前已实现」与「目标设计」两段。
- 已废弃文档不删除：标 `status: Deprecated` 并指向替代者，保留决策历史。
- 每个阶段结束执行一次文档审计（`process/ai-workflow.md` §9），结果写入会话交接记录。
