---
title: Matum 术语表
doc_id: GLOSSARY
version: 0.12
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 术语表

> 本文件为 [`docs/glossary.md`](../glossary.md) 的中文译文镜像；英文文档为唯一事实源，只改本镜像无需升级版本号。

本文件是术语的**唯一定义**。其他文档只能引用，不得就地重新定义；需要新术语时先改本文件（L2）。

## 1. 编译链路

| 术语 | 英文 | 定义 | 禁止用法 |
| --- | --- | --- | --- |
| 前端 | frontend | 宿主前端 `src/`（C11）与自举前端 `matumc.mtm`（Matum）两个实现的统称 | 用「编译器」泛指其中一个 |
| 词法分析器 | lexer | 把源文本切成 Token 的模块（`src/lexer.c`） | 分词器、扫描器 |
| 语法分析器 | parser | 递归下降构建 AST 的模块（`src/parser.c`） | 解析器（会与"解析表达式"混淆） |
| 模块加载器 | module loader | 递归加载 `import`、验证可见性、重命名并合并 AST 的模块（`src/module.c`） | 链接器 |
| 三地址码 | three-address code / TAC / IR | 每条指令至多一个运算符、两个源操作数、一个目标的中间表示（`src/ir/`）；文中统一称 **IR** | 中间代码、中间语言 |
| 降级 | lowering | 把 AST 转换为三地址码的过程（`src/ir/irgen.c`）；含符号收集、类型推断、重载与方法解析 | 翻译、转换、生成 IR（口语可，正式文档用「降级」） |
| 发射 | emit | 把 IR 写成汇编文本的动作（`src/backend/x64_ir.c`） | 输出、打印、生成汇编 |
| 后端 | backend | 描述汇编方言、调用约定、平台内建的 vtable（`src/backend/backend.h`） | 目标、target（`CodegenTarget` 是枚举名，不是后端） |
| 方言 | dialect | 汇编文本风格：**MASM**（Windows `ml64`）与 **GAS**（Linux/MinGW，Intel 语法） | 语法、格式 |
| 平台抽象层 | platform layer | 汇编+链接、默认产物名、路径分隔符、源文件后缀的唯一出口（`src/platform/`） | 系统层、工具链层 |
| 预置库 | prelude | 编译时自动拼接进根模块的标准库源码（`src/lib/stdio.mtm` 等） | 运行时库、内建库 |
| 系统库 | system library | `src/lib/` 下按库名导入的模块（`import "jsonc";`） | 标准库（易与 C 标准库混淆，正式文档用「系统库」或「预置库」） |
| 库搜索路径 | library search path | `-L` / `MATUM_LIB_PATH` / `--config` / 内置默认值构成的目录序列 | include 路径 |
| 单态化 | monomorphization | 把参数化类型/函数按类型实参组合展开为具体实例的过程（ADR-0028），在 `irgen` 阶段发生 | 特化（口语可）；泛型擦除 |
| 类型参数 | type parameter | `type Name[T, ...]` 或 `function f[T, ...]` 中 `[...]` 声明的占位类型，种类仅限 `type` | 模板参数 |
| 泛型实例 | generic instance | 单态化后的具体类型/函数实例，符号名追加 `__T<hash>`（类型实参规范串 FNV-1a 32 位） | 实例化（口语可，正式文档用「泛型实例」） |
| 分配器契约 | Allocator trait | 声明分配器必须提供的签名族（`alloc_raw`/`free_raw`）的语言级契约（ADR-0034）；v1 只做静态单态化分派，实现类型显式传入，不用全局可变状态。trait 声明、`A: TraitName` 约束与静态分派已落地第一刀（ADR-0035 / TC-0116）；完整 `Allocator` 签名族、`alloc` 层容器迁移与 `Arena` 参考实现未实现 | 全局分配器、`#[global_allocator]`；动态擦除 vtable（不在 v1） |
| trait 声明 | trait declaration | 用 `trait Name { function m(...): R; }` 声明方法签名族（ADR-0035，第一刀已实现）；第一个参数隐含为「实现类型」，不引入 `Self` 关键字；实现方以普通函数提供签名匹配的实现，`irgen` 单态化时按 `A: TraitName` 约束静态校验并解析为直接 `call` | 接口、虚方法、trait 对象（动态擦除不在 v1） |
| 静态单态化分派 | static monomorphized dispatch | 把带分配器类型参数的调用在 `irgen` 展开为具体实例、无虚表/RTTI/运行期间接调用的分派方式（ADR-0034 v1） | 动态分发、trait 对象（ADR-0028 未复审前禁止） |
| Sized Free | sized free | 释放操作强制携带被释放块的大小与对齐（`free_raw(slice, align)`），省去元数据反查（ADR-0034 v1） | 无大小释放、`free(ptr)` 裸释放（仅指保留符号兼容实现） |

### 1.1 四层代码组织模型（ADR-0016，目标态，未实现）

以下四词按 ADR-0016 定义，**描述正式目标，不代表当前实现**；现状态仍是一文件一模块 + 库搜索路径（§1「模块加载器」），落地进度见 `plan/roadmap.md` T-16。

| 术语 | 英文 | 定义 | 禁止用法 |
| --- | --- | --- | --- |
| 包 | Package | 代码分发与依赖管理单位：稳定唯一 ID、版本、依赖、构建配置；清单 `matum.toml`、锁文件 `matum.lock`；身份是名称解析的外部边界 | 模块、库、仓库（包可与仓库多对多，仓库地址只是来源） |
| 模块（目标义） | Module | 编译单位：一模块可跨多源文件，有公共接口入口与有向无环依赖；三层可见性（默认 / `package` / `public`） | 与「文件模块」（现状态）混用而不标注；源码标识符不得含连字符 |
| 命名空间（目标义） | Namespace | 名称组织的**逻辑层**：类型/函数/变量/常量的逻辑层次，不与目录、Module、Package 强制绑定；目标分隔符 `::`（ADR-0017） | 与 §2「命名空间重命名（mangling）」混为一谈——后者是现状态的前缀改名，不是逻辑命名空间；也不得作 `import ... as` 别名的同义词 |
| 符号（目标义） | Symbol | 语言内建实体：Struct / Enum / Function / Variable / Constant / Type，归属某个 Namespace | 与 Token 混用（Token 是词法单元，见 §2） |
| 限定名 | qualified name | 以 `::` 连接的名字链（`m::add`、`matum::memory::Page`），左侧为 Package / Module / Namespace / 类型 / 别名，即静态名字 | 作用域解析运算符、域操作符（口语可，正式文档用「限定名」）；不得用 `.` 指代（见 ADR-0017） |
| 成员访问 | member access | 以 `.` 连接实例与字段/方法（`p.x`、`p.sum()`），左侧为运行时值，含指针自动解引用 | 限定名、命名空间访问（这两者属于 `::`） |

## 2. 表示与数据

| 术语 | 定义 | 禁止用法 |
| --- | --- | --- |
| Token | 词法单元，含类型、字面值、行号 | 记号、symbol |
| AST | 抽象语法树；节点类型见 `design/architecture.md` §4.1.2 | 语法树（口语可） |
| 栈槽 | Slot：发射阶段为局部变量分配的 RBP 负偏移单元（String 占 16 字节） | 变量表、frame entry |
| 影子空间 | shadow space：Windows x64 调用约定要求调用者为 4 个寄存器参数预留的 32 字节 | 保留区、spill 区（spill 是另一件事） |
| sret | 结构体按值返回的隐藏指针：调用者把结果缓冲区地址作为第 0 个整数参数传入 | 返回值指针、返回缓冲区 |
| 胖指针 | fat pointer：`String` 的 `{ptr, len}` 双字段表示，非 NUL 结尾（ADR-0008） | 字符串指针 |
| 引用 | reference：只读引用类型 `ref(T)`，经 `borrow(x)` 创建；不可写透（`dereference(r) = x` 编译期报错）；`dereference(r)` 为安全操作；运行时为 8 字节地址，复用指针降级链路（ADR-0033） | 指针、Rust `&T`（口语可） |
| 可变引用 | mutable reference：可变引用类型 `mut ref(T)`，经 `borrow_mut(x)` 创建；可写透；独占性暂不强制，留给后续借用检查器（ADR-0033） | 可变指针、Rust `&mut T`（口语可） |
| 只读原始指针 | immutable raw pointer：只读原始指针类型 `pointer(immut T)`，可空、可算术、不可写透（对应 Rust `*const T` / C `const T*`）；`immut` 只出现在 `pointer(...)` 实参内，不单独成类型（ADR-0033） | 可变原始指针 `pointer(T)`；`const T*`（`const` 表 pointee 只读，本语言用 `immut`） |
| const 限定符 | const qualifier：通用「不可重赋值/不可重绑定」限定符 `const T`，作用于任意类型（`const i32`、`const pointer(T)`、`const pointer(immut T)`、`const String`），仅禁止变量初始化后重赋值，不改变运行时表示；与 `immut`（pointee 只读）正交（ADR-0033） | 编译期常量（条目位置 `comptime X = ...`，next-gen 规划，另立关键字）；与 `immut` 混为一谈 |
| 写透 | write-through：通过引用修改被指向对象，即 `dereference(r) = x`；`ref(T)` 禁止写透、`mut ref(T)` 允许写透（ADR-0033） | 与「重绑定」混为一谈（写透改对象，重绑定改指向） |
| 重绑定 | reseat / rebind：修改引用变量指向哪个对象，即 `r = other`；默认可重赋值，`const` 限定符禁止（ADR-0033 决策 10） | 与「写透」混为一谈 |
| 命名空间重命名 | mangling：模块合并时把顶层符号改名为 `<模块名>__<原名>`；泛型实例追加 `__T<hash>`（ADR-0028） | 名字修饰（口语可，正式文档用「重命名」） |
| 模块别名 | alias：`import "x.mtm" as y;` 中的 `y`；未写时取文件名。用 `::` 限定其符号（`m::add`），见 ADR-0017（已实现）；旧写法 `m.add` 已升为 error | 前缀、命名空间前缀 |

## 3. 自举

| 术语 | 定义 | 禁止用法 |
| --- | --- | --- |
| 自举 | bootstrap：用 Matum 写的编译器编译 Matum 源码 | 自编译（易与"编译自己"混淆） |
| stage0 | 宿主前端 `matumc.exe`，由 C 编译器构建 | 第一阶段（口语可） |
| stage1 | `matumc.exe` 编译 `matumc.mtm` 得到的自举编译器 | 自举版本（不精确） |
| stage2 | stage1 再次编译 `matumc.mtm` 得到的编译器 | — |
| 固定点 | fixed point：stage1 与 stage2 产出的汇编逐字节一致（SHA256 相等） | 收敛、稳定（含义不同） |
| 自举源码 | `matumc.mtm`：以 Matum 语言写的自举前端 | 自举编译器源码（口语可，正式文档用「自举源码」） |

## 4. 测试

| 术语 | 定义 | 禁止用法 |
| --- | --- | --- |
| 套件 | suite：`tests/<category>/` 下的一个测试目录，含 `test.py`、用例源码与 `meta.json` | 测试组、测试集 |
| 用例 | case：`test.py` 中声明的一个测试条目，有 `name`/`file`/`type` | 测试项、test（口语可） |
| `run` 用例 | 编译并运行，断言 stdout 与退出码 | 正常用例 |
| `run_input` 用例 | 编译并运行，向 stdin 喂入固定输入后断言 stdout | 交互用例 |
| `compile_error` 用例 | 断言编译失败，且 stderr 含指定片段 | 负向用例（口语可，正式文档用 `compile_error` 用例） |
| 诊断 | diagnostic：编译器输出的错误信息（文件、行号、原因） | 报错、错误码 |
| 报告 | report：由 `tests/scripts/gen_html.js` 生成的 `tests/test_reports/report.html` 与 `results.json` | 结果页、dashboard |

## 5. 流程

| 术语 | 定义 | 禁止用法 |
| --- | --- | --- |
| 任务卡 | task card：一次实现任务的授权边界，`tracking/task-cards/TC-NNNN-*.md` | 工单、待办 |
| 交接记录 | session handoff：一轮协作的事实记录，`.ai/sessions/SESSION-YYYYMMDD-NN.md` | 日志、notes |
| 缺陷台账 | bug log：`tracking/bug-log.md`，append-only，六字段（现象/根因/修复/验证/教训/ID） | 问题列表 |
| 变更级别 | L0–L3：见 `process/change-control.md` §2 | 优先级 |
| 门禁 | gate：提交前必须通过的检查（文档一致性、版本锁、构建与测试） | 钩子（hook 是门禁的实现方式之一） |
| 受控文档 | controlled doc：带 frontmatter 且受版本锁约束的 `docs/**/*.md` 与 `AGENTS.md` | 正式文档（口语可） |
