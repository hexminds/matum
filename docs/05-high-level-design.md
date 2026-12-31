---
title: Matum 高层设计
doc_id: HLD
version: 0.21
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: true
---

# 高层设计

本文件描述**分层、数据流、进程模型与可替换点**。单个模块内部的算法与数据结构见 `06-low-level-design.md` 与其指向的详细文档。

## 1. 系统上下文

```
┌──────────────┐    .mtm 源码    ┌────────────────┐    .asm/.s    ┌────────────────────┐
│  使用者/脚本  │ ─────────────▶ │  matumc        │ ───────────▶ │ 平台汇编器与链接器 │
│              │                │ （宿主前端）    │              │                    │
└──────────────┘                └────────────────┘              └─────────┬──────────┘
                                        ▲                             │
                                        │ 源码（stdin）                ▼
                                 ┌──────┴───────┐              ┌────────────┐
                                 │  stage1/2    │              │  可执行文件 │
                                 │（自举前端）  │              └────────────┘
                                 └──────────────┘
```

- **平台外部依赖**：Windows 使用 `ml64`/`link`；Linux x86_64 使用 `tatum`/`tatum-link`。Linux stage0 由 GCC/CMake 构建。
- **Linux C11 ABI**：Linux x86-64 后端遵守 SysV AMD64；普通目标由 Tatum 汇编并链接，`x64-freestanding` 只生成 ELF64 relocatable object，不注入 Linux syscall 或运行时胶水。聚合值与返回值分类契约见 `06-low-level-design.md` §3；该支持不代表 macOS/Mach-O 已实现。
- **无网络、无服务、无运行时守护进程**：一次调用完成一次编译。
- **两种前端**：C 前端（`src/`，功能完整）与自举前端（`matumc.mtm`，能力子集），二者共享语言规范但不共享代码。

## 2. 分层

| 层 | 目录 | 职责 | 禁止 |
| --- | --- | --- | --- |
| 入口与编排 | `src/main.c`、`src/codegen.c` | 解析命令行、读源、拼接预置库、串联各阶段 | 出现类型推断或方言文本 |
| 词法 | `src/lexer.c`、`src/tokens.c` | 源文本 → Token 序列（含 `asm` 块捕获） | 依赖 AST |
| 语法 | `src/parser.c`、`src/ast.c` | Token → AST | 做类型检查 |
| 模块 | `src/module.c` | `import` 递归加载、可见性校验、命名空间重命名、AST 合并 | 生成代码 |
| 降级 | `src/ir/irgen.c` | AST → IR：符号收集、类型推断、重载/方法解析、字段偏移 | 出现寄存器、段名或方言 |
| IR 数据 | `src/ir/ir.c`、`src/ir/ir.h` | 三地址码的构造、销毁与打印 | 依赖后端 |
| 发射 | `src/backend/x64_ir.c` | IR → x86-64 汇编文本：栈槽分配、调用落位、指令选择 | 二次类型推断 |
| 内联汇编 | `src/backend/inline_asm.c` | `asm { ... }` 文本 → 按 tatum 语法子集解析，按方言渲染（ADR-0013） | 出现方言以外的后端细节 |
| 方言与 ABI | `src/backend/backend.h`、`backend_masm.c`、`backend_gas.c`、`x64_common.c` | 方言文本钩子与调用约定数据 | 依赖 `ir` 之外的前端结构 |
| 平台 | `src/platform/**` | 汇编+链接、默认产物名、路径分隔符、预置库选择 | 依赖 AST 或 IR |
| 输出缓冲 | `src/codebuf.c` | 汇编文本缓冲 | 业务逻辑 |

依赖方向（I-01）：

```
main → module → parser → lexer → tokens
                parser → ast
codegen → irgen → ir
codegen → x64_ir → backend → codebuf
main → platform
```

任何反向箭头（例如 `ir/` 包含 `backend/`、`platform/` 包含 `parser.h`）都是违规。

**目标态（ADR-0016 Accepted，未实现）**：正式目标是四层组织模型——Package（分发）/ Module（编译）/ Namespace（名称）/ Symbol（实体），四者职责正交。Package 解析将插在 `main → module` 之前（具体插入点另开 L2 ADR），Module 由一文件一模块扩为「一模块多源文件 + DAG」，Namespace 为独立逻辑层。上述改动**均未落地**，当前分层表与依赖方向描述的是现状（ADR-0005 模型）；按 P-04/I-07，未落地前不得在本文件或输出中把四层写成既有能力。落地切片见 `plan/roadmap.md` T-16。

**OS 原语抽象层（ADR-0055，已接受，切片实施中）**：平台无关 OS 原语归口 `src/lib/sys.mtm`（`module std.sys`），按目标选择实现文件 `sys_win.mtm` / `sys_linux.mtm` / `sys_darwin.mtm`（沿用 `stdio` 的「平台无关模块 + 平台实现 + 平台层 `platform_*` 选择」模式，选择不进入 IR 与驱动公共路径）；平台实现内可用目标系统调用号、结构体布局、libSystem 符号与平台错误码，但以 Matum 枚举/结构体/统一错误枚举对外，不暴露 Win32 常量或 `HANDLE` 语义。文本统一 UTF-8，`sys_win` 是唯一出现 UTF-16LE 的模块（`*W` 接口 + 严格 `UTF-8 ↔ UTF-16LE` 边界转换）；POSIX 目标字节透传。后端 trailer 仅保留入口/内存/syscall 最小封装，旧 Win32 命名垫片在 S3 从 POSIX trailer 移除。**现状**：S1（上）已落地（TC-0211：`std.sys` 原语面 + 三平台实现 + `platform_sys_file()` 选择 + `tests/std_sys` 探针）；`src/lib/sys.mtm` 仍保留旧 `sys_*` Win32 面服务 `compiler/src/`，新原语面尚未成为唯一入口（P-04），S1 剩余域与 S2–S4 待后续切片。

## 3. 双前端能力对照（必须与实现同步）

C 前端与自举前端的差异是本项目最容易被文档掩盖的地方。下表是**唯一**的差异登记处，任一侧能力变化必须先改这张表。

| 能力 | C 前端 `src/` | L1 自举前端 `matumc.mtm` | L2 自举编译器 `compiler/` |
| --- | --- | --- | --- |
| 语言 | C11 | Matum | Matum（12 模块） |
| 输入 | 文件路径 | stdin / 单文件 | 文件路径 / `--manifest` 多模块 |
| 输出 | `.asm` / `.exe`（调用平台层） | 汇编文本 | `.asm` / `.mtmi` / `.exe`（`tatum` + `tatum-link`） |
| 命令行参数 | 完整（`-o`/`-c`/`-S`/`-L`/`--config`/`--tokens`/`--ast`/`--ir` 及包管理） | 不支持 | 完整支持 x64/8086 编译及包管理（`--manifest`/`--check-specs`/`--lock`/`--checksum`/`--verify-lock`/`--fetch`/`--registry`/`--target=8086-rom`/`--tokens`/`--ast`/`--help`） |
| 预置库注入 | 自动查找并拼接 | 用户手动包含 | 自动解析 `import` 及默认附加 `memory`/`buffer`（内置 `stdio`） |
| 模块与四层模型（ADR-0016） | 支持（`[[module]]` + `namespace`/`use` + 只读/获取包管理） | 未支持 | 支持（与 C 前端在 x64 套件全对齐） |
| 输出方言与目标 | Windows MASM、Linux x64 Tatum 原生语法、8086-rom | Windows MASM x64；Linux L1 使用 Tatum 原生语法（默认），保留 NASM 兼容模式 | Windows MASM x64；Linux x64 Tatum 原生语法（默认），保留 NASM 兼容模式；8086-rom（`nasm -f bin`） |
| 整数与浮点 | `i64` 全域 + `f32`/`f64` 完整 | 补码截断 `i32` + 部分浮点 | 完整（`basics` 11/11、`datatypes` 35/35 全绿） |
| 符号表容量 | 动态扩容 | 固定数组（`tok_*` 65536、`loc_*` 512 等） | 动态扩容（结构体字段注册临时表、`sr.fld_*` 与名字池按需倍增 `realloc`，无固定字段条目上限；FR-27 / BUG-065） |
| 中间表示 | 独立三地址码 IR + Block-Argument SSA（`ir/`，`ADR-0029`；默认 `-O1`） | AST 直接降级 | AST 直接降级 + `asm_peephole.mtm` 局部优化（`ADR-0073` Accepted：现阶段延后轻量 TAC/SSA，待复审触发条件满足后再立项） |
| 受限函数指针（ADR-0026） | 支持（`TYPE_FN` + 签名注册表 + `IRF_INDIRECT`） | **未实现** | 支持（`function(...): R`、`address(fn)`、字段回调、结构式签名诊断；8086-rom 显式拒绝） |
| 单态化泛型（ADR-0028） | **未实现**（T-19 泛型切片待做） | **未实现** | **未实现**（T-19 泛型切片待做） |
| 显式分配器契约（ADR-0034 / ADR-0035，v1 静态单态化） | **部分实现**（trait 声明、`A: Trait` 约束、签名族注册/校验与静态单态化分派；`Allocator` 完整签名族/容器迁移/Arena 待后续切片） | **未实现** | **部分实现**（与 C11 同步：trait 声明/约束/校验/静态分派；无独立 `--ir` 输出，静态分派由 `-S` 汇编与运行结果验证；动态擦除不在 v1，须先复审 ADR-0028） |
| 诊断格式 | `<文件>:<行>[:<列>]: error: <原因>`（stderr） | `<文件>:<行>: error: <原因>`（stdout） | `<文件>:<行>[:<列>]: error: <原因>`（stderr） |
| 结构体布局属性与默认布局（ADR-0049） | 已支持 `#[layout(auto/C/packed)]`、`#[packed]`、`#[align(N)]`（N ∈ {1,2,4,8,16}）、裸默认自然字段对齐（min size 8）与 x86-64 局部/全局/数组元素真实地址对齐（TC-0161） | 未支持 | 已支持 `#[layout(auto/C/packed)]`、`#[packed]`、`#[align(N)]`（N ∈ {1,2,4,8,16}）、裸默认自然字段对齐（min size 8）与 x86-64 局部/全局/数组元素真实地址对齐（TC-0161，与 C11 同契约） |
| 外部数据符号 `extern let`（ADR-0047） | 支持（S1：原名链接、按需 `EXTERN`、幂等去重与冲突诊断、`unsafe` 访问边界；S2：`extern let immut` 只读与 `#[linker_symbol]` 纯地址符号；8086-rom 显式拒绝；TC-0162 / TC-0168） | 未支持 | 支持（S4 与 C11 同卡对齐 S1，S2 与 C11 同步；TC-0162 / TC-0168） |
| 条件编译属性 `#[cfg]`（ADR-0056） | 支持（v1 顶层声明与 `import`/`use` 静态剔除、封闭谓词集合、未激活项在 `parse_*` 前 token 区间跳过；TC-0214） | 未支持 | 支持（v1 与 C11 同契约，目标快照由驱动注入；TC-0214） |

**规则**：新增语言特性时，若只在一侧实现，必须在本表登记"未实现"，并在 `plan/risks.md` 评估是否需要同步（RISK-01）。

## 4. 数据流与状态

一次编译的完整状态都在**单进程内存**中，无持久化：

1. `main` 读取输入文件 → 源文本缓冲区；
2. `lexer` 产出 Token 数组（含 `asm` 块原文）；
3. `parser` 产出根 AST；
4. `module` 递归解析 `import`，把依赖模块 AST 合并进根程序，并对非根模块的顶层符号重命名；
5. `irgen` 遍历合并后的 AST，产出 `IrProgram`（函数、全局、字符串/浮点字面量池）；受限函数地址（ADR-0026）在此阶段降为带函数符号操作数的 `IR_LEA`，间接调用降为带 `IRF_INDIRECT` 的 `IR_CALL`；泛型（ADR-0028）在此阶段单态化展开——`type` 参数化别名与泛型函数按类型实参组合生成具体实例，实例符号追加 `__T<hash>`，发射阶段只见完全实例化的具体类型；泛型函数类型参数带 `A: TraitName` 约束时（ADR-0035），先在 trait 签名注册表校验具体类型提供签名匹配的实现（缺失或不匹配报 `compile_error`），再生成实例并把 trait 方法调用解析为具体实现的直接 `call`；
6. `x64_ir` 为每个函数分配栈槽并发射汇编文本到 `CodeBuf`（`IR_ASM` 交给 `inline_asm` 渲染）；
7. `codegen` 把四个段（`.code`/`.data`/`.data?`/`.const`）拼成完整汇编文本；
8. `platform` 调用汇编器与链接器生成可执行文件（`-S` 时跳过）。

**唯一跨阶段契约**是 AST 与 `IrProgram`；其余状态（符号表、字面量池、标签计数器）都在阶段内部，不跨阶段复用。

## 5. 进程与并发模型

- **单进程、单线程、同步**：编译器没有线程、没有异步 IO、没有后台任务。
- **子进程**：平台层派生汇编器与链接器：Windows `ml64`/`link`，Linux `tatum`/`tatum-link`；Linux 自举另由脚本调用 CMake/GCC。
- **测试并发**：测试套件按"每个套件一个独立工作目录 `tests/_test_tmp/<suite>-<pid>/`"隔离，可并行运行（`tests/scripts/test_runner.py`）。
- **确定性要求**：禁止引入依赖时间、随机数、目录遍历顺序、绝对路径的状态（I-05）。

## 6. 可替换点

| 可替换点 | 当前实现 | 替换影响面 | 需要 |
| --- | --- | --- | --- |
| 目标后端 | Windows MASM + Linux Tatum 原生语法 | 新增后端只加 `backend/` 文件 + 在 `backend_select()` 登记 | ADR（L2） |
| 目标架构 | x86-64 | 需重写 `x64_ir.c` 的指令选择与 ABI 数据 | ADR（L3） |
| IR 形态 | 三地址码 | 影响 `irgen` 与 `x64_ir` 两侧；可加优化遍而不改后端接口 | ADR（L2） |
| 预置库注入方式 | 源码拼接 | 影响 `main.c` 与自举前端 | ADR（L2） |
| OS 原语平台实现 | 旧 Win32 垫片（POSIX 目标由后端 trailer 发射同名符号） | 新增目标只需实现 `std.sys` 原语面与 `platform_sys_file()` 选择（ADR-0055） | ADR-0055（已 Accepted），S1（上）已落地（TC-0211），按切片 S1–S4 实施 |
| 模块加载策略 | 合并 AST + 重命名 | 改为独立目标文件属 L3（涉及 ABI，ADR-0016 未解禁） | ADR（L3） |
| 代码组织模型（目标态） | 文件级模块 + 库搜索路径 | ADR-0016 四层模型：Package 解析插入点、Namespace 名称解析、三层可见性，均会改前端与双前端契约 | ADR-0016（已 Accepted）+ 每层切片 ADR；T-16 |
| 测试编排 | Python 3 套件（`tests/<suite>/test.py`） | 换 runner 需重写全部 `test.py` | ADR（L2） |

## 7. 部署与产物

- **产物形态**：单个 `matumc.exe`（Release 约 400KB Debug 量级），无安装器、无注册表项、无服务。
- **安装方式**：把 `matumc.exe` 与 `src/lib/` 放在同一相对布局下即可；库搜索路径可用 `MATUM_LIB_PATH` 覆盖（`06-low-level-design.md` §7）。
- **发布门禁**：`plan/roadmap.md` 的 Gate 通过；`python tools/test.py` 全绿；`python tools/bootstrap.py --mode l2` 固定点一致。
- **回滚**：旧版可执行文件保留即可，无数据迁移；仓库层面用 `git revert`（`process/change-control.md` §6）。

## 8. 与详细设计的关系

本文件只给分层与契约边界；具体类型定义、指令集、算法伪代码、诊断格式见：

- `06-low-level-design.md`（契约索引）
- `design/architecture.md`（结构与算法）
- `design/design.md`（类型系统语义）
- `design/keywords.md`（语言关键字与语法）
- `design/memory.md`、`implementation/memory-implementation.md`（内存库）
- `implementation/tac-ir-codegen.md`（IR 落地记录）
