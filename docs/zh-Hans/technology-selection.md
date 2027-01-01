---
title: Matum 技术选型
doc_id: TECH
version: 0.25
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: false
---

# 技术选型

本文件记录**选型结论**：用什么、为什么、明确不引入什么。理由主要在 ADR 中，本文件只给结论与边界。

> **编写原则：为什么技术选型必须讲清理念、场景与示例**
>
> 一门编程语言面向的不只是编译器开发者，还服务于**架构设计师、开发人员、测试人员、普通使用者、学生与教育从业者**等不同角色。把设计理念、关键决策、适用场景与具体代码示例讲清楚，目的在于让各类读者都能快速建立对语言特性与边界的准确认知——不仅知道**怎么写**，更明白**为什么这么写**，以及设计者当初**为何选择此方案而非彼方案**，从而从更高维度理解这门语言。
>
> 据此，本文件记录每一项关键技术选型时，统一按以下四要素展开：
>
> 1. **背景与问题**：交代当时的语言/工程约束、实际痛点与前提条件（必要时附与主流系统语言的横向对照），说明“为什么此刻必须做这个决定”。
> 2. **备选方案对比**：列出真实权衡过的候选方案，同时写清各自的优点、代价与适用边界，不把未采用的方案简单贴上“不好”的标签。
> 3. **结论与取舍理由**：明确采纳哪一项、放弃什么、付出了什么代价，以及它如何服务于 Matum 的设计哲学与优先级排序。
> 4. **完整的正/反代码示例**：至少给出可直接读懂的对比代码块——既展示推荐写法（以及它带来的语义或性能效果），也展示被否决或会报错的写法——**不以表格里的一行伪代码或一句口头摘要代替实际代码**。

## 1. 选型原则

1. **编译器本体零第三方依赖**：只允许 C11 标准库与目标平台 API（Win32 / POSIX）。
2. **工具链复用优于自研**：汇编与链接交给外部工具链（主力为兄弟仓 `tatum` / `tatum-link`，Windows 亦兼容 `ml64`/`link`，8086-rom 用 `nasm`/`bochs`），编译器只产汇编文本。
3. **构建系统只做一件事**：CMake 负责把 `src/**/*.c` 编成 `matumc[.exe]`，不承载代码生成或测试编排。
4. **测试与门禁不引入生态包袱**：全部构建、测试、自举与文档门禁统一使用纯 Python 3 标准库脚本（`tools/build.py`、`tools/test.py`、`tools/bootstrap.py`、`tools/verify.py`，已于 `TC-0182` 去除 PowerShell 依赖），不引入 Jest/Vitest/pytest 之类的框架。
5. **任何新增依赖都是 L2 变更**：先写 ADR，再进 §5 白名单。

## 2. 评估矩阵（关键项）

| 决策点 | 采纳 | 备选 | 否决理由 |
| --- | --- | --- | --- |
| 宿主实现语言 | C11 | C++17 / Rust / Go / 自举优先 | C++/Rust 引入运行时与构建复杂度，违背"最小可信内核"；Go 需 GC；自举优先会陷入"没有编译器就写不了编译器" |
| 构建系统 | CMake ≥ 3.21 | MSBuild 手写 / Makefile / 直接 cl 脚本 | Makefile 在 Windows 上依赖额外 shell；直接 cl 脚本无法表达 Debug/Release 与依赖 |
| 目标代码落地 | 外部汇编器 + 链接器 | 自研汇编器 / 自研 ELF/PE 写出 | 自研会让"编译器是否正确"与"目标格式是否正确"耦合，破坏可验证性（ADR-0006） |
| 目标架构 | x86-64（主力 hosted + freestanding）与 16 位 8086 实模式（ROM 目标） | 32 位 x86 / ARM64 | x86-64 覆盖桌面/服务器/裸机，8086-rom 由 ADR-0014/0015 批准并落地；ARM64 需重写后端且当前无验证环境 |
| 汇编方言 | 三平台主力使用 Tatum 原生语法（Windows win64 / Linux elf64 / macOS Mach-O）；Windows 另兼容 MASM | 只做 MASM / GNU GAS AT&T | 单一方言无法跨平台；AT&T 与现有发射模板差异过大；Tatum 原生语法统一覆盖 Win/Linux/macOS（ADR-0021 / ADR-0040 / ADR-0054） |
| 中间表示 | 自研三地址码 + Block-Argument SSA（ADR-0029，C11 优化/差分推进中） | LLVM IR / 无 IR（AST 直发） | LLVM 是巨型依赖且与自举目标冲突；无 IR 已被证明维护困难（ADR-0003）；Block-Argument SSA 与 `phi` 等价且更易维护（见 §8） |
| 自举 I/O | L1 走 stdin/stdout；L2 多模块编译器走 `std.sys` OS 原语 | 仅文件 I/O / 仅 stdin | L1 避免鸡生蛋问题（ADR-0004）；L2 经 `std.sys` 跨平台抽象实现无 CRT 自举（ADR-0021 / ADR-0055） |
| 测试编排 | 纯 Python 3 并发套件（`tools/test.py` + `tests/*/test.py` + `meta.json`）+ 可选 JSON/HTML 报告 | CTest / Pester / PowerShell / pytest | `TC-0182` 已全量迁移去除 PowerShell 依赖；CTest 无法表达"编译后运行并断言 stdout"；Pester/pytest 增加外部框架依赖 |
| 文档门禁 | Python 标准库脚本 | Node 脚本 / PowerShell 脚本 | Node 引入 npm 生态；PowerShell 处理 UTF-8/YAML 文本易踩编码坑；Python 标准库足够（ADR-0010） |
| 文档渲染 | Markdown 为源，本地生成 HTML | 手工维护 HTML / 引入静态站点框架 | 手工维护已出现漂移；框架引入依赖（ADR-0011） |
| 代码组织模型（已落地，ADR-0016） | 四层：Package / Module / Namespace / Symbol | 保持 ADR-0005 文件级模块 | T-16 ①–⑤ 已闭环（清单/锁/求解/多文件模块/三层 stdlib/双前端固定点），`module` 关键字已退役（TC-0254） |
| 链接器（全平台） | 兄弟仓 `tatum-link`（Windows win64 / Linux elf64 / macOS Mach-O 默认主力；Windows 亦兼容 `link.exe`） | 仅 `link.exe` / 自研链接器 | 自研违反 I-04/ADR-0006；ADR-0021（2026-12-15）与 ADR-0054 已接入 `tatum`/`tatum-link` 剥离 CRT，L2 自举默认 `toolchain=tatum` |
| 资源销毁机制（已落地，ADR-0059） | **C1 两层模型**：POD/普通值按作用域自由丢弃 + `linear` 资源显式消费（联动 `defer`/`errdefer`），无隐式 Drop | 方案 A（仿射类型 + 隐式 Drop）/ 方案 B（全员严格线性）/ 方案 C2（POD + 隐式 Drop + `linear` 三层混合） | 隐式 Drop（A/C2）与显式 `Allocator` 冲突、无法返回 `Result`、需要运行期 Drop Flag；全员线性（B）对标量/POD 不实用；详见 §7（M1 `TC-0260` / M2 `TC-0261` 已落地） |
| 内存访问与借用模型（已落地，ADR-0060） | **B1 非逃逸第二类引用 + 可变即独占（XOR Mutability，精简版 Polonius）+ V1 内置非逃逸视图 + R1 隐式绑定返回借用** | 路线 A（Zig 式无借用检查）/ 路线 B2（Rust 式 `'a` 生命周期标注与结构体持引用）/ V2（切片不参与借用检查）/ R2（禁止函数返回引用） | 路线 A 无法编译期拦截扩容 UAF 且失去 `noalias` 优化；B2 引入高复杂度生命周期求解器；V2 放任切片悬空；R2 损害容器访问人体工学；详见 §7（M3a–M3c `TC-0264`～`TC-0267` 已落地） |
| 内存分配与全局状态模型（分切片推进中） | **A1 彻底显式 `Allocator` + 四层分配金字塔（Arena-1/2）+ N1 `NonBlockingAllocator`（N-B）+ G1～G3 全局可变隔离 + `MaybeUninit(T)`** | A2（保留隐式全局堆 `new`/`delete`）/ N2（运行期 `AllocFlags`）/ 裸可变全局安全区直写 | A2 导致标准库分裂与隐藏全局锁/OOM；N2 引入运行期开销且编译期无法拦截中断分配死锁；G1～G3 已落地（ADR-0060），M4a（ADR-0061 / `TC-0268`）与 M4b-1（ADR-0062 / `TC-0269`）已落地，M4b-2/3 与 M4c/M4d 待实施 |
| 产品版本身份与构建输入（ADR-0082） | **发布时人工 bump + 每次 git 构建恒带 `+g<rev12>[.dirty]`；身份经 `--build-define` / `build_const("KEY")` 注入；matum/tatum/atalanta 三仓统一格式** | 自动 `X.Y.(Z+1)-dev.<n>` 计数 / 每提交 bump PATCH；生成 `version.mtm` 源码 / 旁路 JSON | dev 计数依赖 tag 与完整历史且同一 commit 在不同环境串不同；每提交 bump 抹平 MINOR 语义；生成源码污染工作树；旁路 JSON 在二进制被拷走后丢失身份（§10） |

## 3. 运行时与构建依赖

| 组件 | 版本要求 | 用途 | 缺失后果 |
| --- | --- | --- | --- |
| MSVC（`cl`；另兼容 `ml64`/`link`） | VS 2022+（本机实测 VS 18 Enterprise，MSVC 14.51/14.52） | Windows 宿主编译 C11 前端 `matumc.exe`；可选回退汇编/链接生成物 | Windows 上无法构建 C11 前端 |
| Windows SDK | 10.0.26100 实测 | `rc`/`mt`、链接库 | CMake 配置失败、链接缺库 |
| CMake + Ninja | CMake ≥ 3.21（本机 4.3.1-msvc1） | 构建 `matumc[.exe]`（统一扁平布局 `build/debug\|release/`） | 只能手工调用 `cl`/`cc` |
| `tatum` / `tatum-link`（兄弟仓） | 与本仓协同（`tools/env_config.py` 自动探测） | Windows / Linux / macOS 默认汇编与链接工具链、L2 自举固定点 | 无法完成默认 Tatum 工具链汇编/链接与 L2 自举 |
| Python | ≥ 3.10（本机 3.13 Win / 3.10.0 macOS） | 构建、测试、自举与文档门禁（全部 `tools/*.py` 入口，已去除 PowerShell 依赖） | 任一 Python 工具入口均不可用（`tools/*.py` 用 PEP 604 `X \| None`，<3.10 import 即崩；详见 [process/build-environment-requirements.md](./process/build-environment-requirements.md) §2） |
| Node.js（可选） | ≥ 18（本机 22） | 仅 `tests/scripts/gen_html.js` 生成旧版 HTML 测试报告 | 不影响构建与测试执行 |

## 4. 依赖清单

- **编译器本体**：无第三方库。链接的系统库仅 `advapi32`（Windows 平台层使用注册表相关 API），其余由 `link` 默认提供。
- **测试与门禁**：纯 Python 3 标准库（`pathlib`/`re`/`json`/`subprocess`/`argparse`/`concurrent.futures`）；可选 `tests/scripts/gen_html.js` 使用 Node 内置模块（`fs`/`path`）。已彻底去除 PowerShell 依赖（`TC-0182`）。
- **生成物**：`build/debug|release/matumc[.exe]`、`bootstrap/l2_stage{1,2,3}[.exe]`、`tests/test_reports/{results.json,report.html}`、`docs/site/**`（均不入库或非事实源）。
- **外部工具（不打包、只调命令行）**：`nasm`（`-f bin` 出 16 位 flat 镜像，`--target=8086-rom` 的唯一汇编器，I-04）与 `bochs`（跑 ROM，`port_e9_hack` 作执行证据）。两者都只在 8086 / `x64_os` 目标相关套件里用到；缺失时显式跳过，不影响 hosted x86-64 链路。路径分别由 `MATUM_NASM` / `MATUM_BOCHS` 覆盖。
- **跨平台外部工具链**：兄弟仓 `tatum`（`--syntax=tatum` / `--syntax=nasm`）与 `tatum-link` 负责 Windows win64、Linux elf64 与 macOS Mach-O 的汇编与链接（ADR-0021 / ADR-0040 / ADR-0054）。二者是独立外部工具链，不链接进编译器；缺失时明确失败，不静默回退。`tests/freestanding/test_linux.py` 需可用 GCC C 编译器作为互操作驱动。
- **外部工具（依赖获取，ADR-0020）**：`git`（`--fetch` 时克隆 `git:` 依赖，`https://` 专用）。**不是库依赖**——不引入 libgit2/libcurl，NFR-02 不变。只在 `--fetch` 且清单含 `git:` 依赖时调用；缺失即报错，不做内置实现（ADR-0020 D7）。调用时固定 `-c core.hooksPath= -c core.autocrlf=false -c advice.detachedHead=false`，不执行依赖包内脚本。路径由 `MATUM_GIT` 覆盖。**已实现**：`path:`（`TC-0034`）、`registry:`（`TC-0035`）与 `git:`（`TC-0036`）均已落地并由常驻套件 `tests/fetch`、`tests/registry`、`tests/git` 覆盖。

## 5. 暂不引入（白名单外一律需 ADR）

| 不引入 | 原因 |
| --- | --- |
| LLVM / libclang / any C++ IR 框架 | 巨型依赖，与自举定位冲突 |
| 任何汇编器/链接器库（Keystone、LIEF、Capstone 等） | 违反 I-04；也把目标格式正确性拉进本项目 |
| 单元测试框架（Pester、pytest、GoogleTest、Catch2） | 现有套件已覆盖"编译-运行-断言"形态；引入框架需重写全部用例 |
| 包管理器（vcpkg、Conan） | 无第三方依赖，无需解析；**注意**：ADR-0016 的「包管理」是 Matum **语言级** Package（清单/锁/版本），与此表的 C/C++ 构建期包管理器不是同一概念，解禁前者不等于引入后者 |
| 静态分析器（clang-tidy、PVS）作为门禁 | 当前以 `/W4` + 评审为准；引入需先解决误报治理（后续可评估） |
| 文档静态站点框架（MkDocs、Docusaurus） | 需要 Node/Python 生态；`tools/gen_docs_site.py` 已够用 |

### 已移出「暂不引入」白名单的既有能力（2026-12-30 校准）

| 项目 | 现状说明 |
| --- | --- |
| GitHub Actions CI | 已启用 `.github/workflows/ci.yml`（`docs-and-governance` + `build-windows` + `build-linux` + `build-macos`）；macOS x86_64 job 由 ADR-0054 决策 7 授权 |
| `clang-format` | 已接入 `tools/format.py` 与 `.clang-format`，并内置为 `tools/verify.py` 门禁（改动 `src/**/*.{c,h}` 收口必检） |

## 6. 变更规则

新增/替换依赖、升级大版本、把 §5 中的项目拉进白名单，都属于 **L2 变更**：必须先有 `Accepted` ADR，并同步本文件 §3–§5、`operations.md` 与 `plan/risks.md`。

## 7. 内存管理与访问模型选型记录（分切片落地中）

> **状态声明（P-04 / I-07）**：本节记录 2026-12-30 面向 OS / BIOS / UEFI 场景的选型结论。截至 2026-12-30，**M1（ADR-0058 / `TC-0260`）、M2（ADR-0059 / `TC-0261`）、M3a–M3c（ADR-0060 / `TC-0264`～`TC-0267`）、M4a（ADR-0061 / `TC-0268`）与 M4b-1（ADR-0062 / `TC-0269`）已落地**；**M4b-2/3（`Arena-1/2`、淘汰 `new`/`delete`）与 M4c/M4d 尚未落地**，落地前不得写成既有能力。完整演进计划、结合双前端代码实践的四维可行性评估与工程暗礁详见 [plan/memory-model-plan.md](./plan/memory-model-plan.md)。

### 7.1 核心设计哲学与既有地基

**最高设计理念（“带着镣铐跳舞”）**：Matum 强调**要求程序员主动通过有限的、显式的、可静态验证的安全方式组织代码**，而不无限追求语言的表现力与语法自由度，避免因过度灵活或隐式魔法让程序员写出难以察觉的内存安全缺陷；冲突裁决严格遵循 **性能 > 安全性 > 掌控力 > 简洁 > 人体工程学**（详见 [design/philosophy-and-evolution.md](./design/philosophy-and-evolution.md)）。在这一理念下，所有安全区规则优先保证**静态可判定、零隐藏运行时负担、对编译器优化友好，且受双前端（C11 + L2 自举）固定点一致（I-05）约束**。

选型基于已落地的五项地基能力：`unsafe` 边界（ADR-0032）、双轨引用/指针 `ref(T)`/`mut ref(T)`/`pointer(T)`/`pointer(immut T)` 与局部逃逸检查（ADR-0033、TC-0181）、显式 `Allocator` trait 静态单态化与 Sized Free（ADR-0034/0035）、`Result(T, E)` + `?` + `defer` LIFO（ADR-0036～0039）、以及 interned `TypeId`/`TypeTable`（ADR-0057）。

### 7.2 现代系统语言内存模型横向对比

| 代表语言 / 模型 | 核心机制 | 防 UAF / Double-Free | 对编译器优化的帮助 | OS/UEFI 底层编写摩擦 | 双前端自举实现成本 |
| --- | --- | --- | --- | --- | --- |
| **Zig / C3**（显式手动 + 工程护栏） | 显式 `Allocator` + `defer`/`errdefer` + 切片边界检查；无所有权/借用检查 | 弱（主要依赖 Debug 运行时检测） | 中（无独占别名保证，指针别名保守） | 极低 | 极低 |
| **Rust**（仿射类型 + 显式生命周期借用检查） | Move + RAII 隐式 Drop + `'a` 生命周期标注 + 共享不可变/可变独占（XOR） | 极强（编译期静态防线） | 极强（`&mut T` 天然 `noalias`） | 高（侵入式链表、页表树、自引用结构常与 `'a` 冲突） | 极高（NLL/区域约束求解器双前端维护成本过高） |
| **Hylo (Val) / Swift 6**（可变值语义 + 非逃逸借用） | 无显式 `'a`；引用为第二类非逃逸值 + Move/Consume + 独占法则（Law of Exclusivity） | 很强（编译期防 Double-Free、防扩容悬空） | 极强（独占可变借用同样提供 `noalias` 保证） | 低～中（侵入式结构下沉 `unsafe` 裸指针） | 中（局部控制流分析，无需全局生命周期求解器） |
| **Austral**（线性类型 + 显式消费） | 区分 Free 值与 Linear 资源；Linear 必须恰好消费一次，无隐式 Drop | 极强（且静态防资源泄漏、防忘解锁/忘关闭） | 强 | 中（配 `defer`/`errdefer` 可大幅降低样板） | 低～中（纯静态控制流状态机） |
| **Vale / Cone**（代际引用） | 运行时携带代际号比对 | 强（运行时拦截） | 弱（有运行时开销） | 不适合（违背零运行时与裸机/MMIO 定位） | — |

### 7.3 销毁机制候选方案对比与定案（选定 C1）

针对资源销毁机制，评估了四条路线：

- **方案 A（仿射类型 + 隐式 Drop）**：值最多用一次；离开作用域若未 move 走，编译器自动插入隐式 `drop(self)`。
- **方案 B（全员严格线性 + 显式消费）**：所有值必须恰好消费一次，无隐式 Drop（对标量与 POD 过重，实用语言均区分 POD 与资源）。
- **方案 C1（两层混合：POD 自由丢弃 + `linear` 资源显式消费 + `defer`/`errdefer` 联动，无隐式 Drop）**：普通纯数据离开作用域自然失效；需要显式销毁的资源标为 `linear`，编译期强制恰好消费一次，`defer`/`errdefer` 可作为合法消费终点。
- **方案 C2（三层混合：POD + `affine` 隐式 Drop + `linear` 显式消费）**：同时维护隐式 Drop 与显式线性两套销毁规则。

四项关键底层场景验证结果：

1. **与显式 `Allocator` 的契合度（ADR-0034）**：隐式 `drop(self)` 无法传参，迫使 `Vec`/`StrBuf` 等容器内嵌 8 字节 allocator 指针造成内核结构体膨胀；C1 的显式消费函数（如 `v.deinit(alloc)`）天然支持任意参数，零结构体膨胀，且避免 C2 下库生态分裂为“带指针 Drop 容器”与“无指针 Linear 容器”。
2. **可失败清理（Fallible Destruction）**：OS/UEFI 中 `flush_block_cache()`、`efi_close_protocol()`、`unmap_dma()` 等清理本身可能失败；隐式 Drop 无法返回 `Result`（只能吞错或 panic），C1 的显式消费可直接返回 `Result` 并由 `?` 传播。
3. **零隐藏控制流与零 Drop Flag**：在条件移交（`if cond { send(pkt); }`）或覆盖赋值（`y = new_res`）场景下，A/C2 的隐式 Drop 必须在栈上插入运行期 **Drop Flag** 与隐式析构分支；C1 在分支汇合点直接静态报错（要求各路径消费状态一致），实现绝对零运行时开销与所见即所得的汇编输出，双前端（C11 + L2）实现与固定点验证复杂度大幅低于 C2。
4. **`?` 早退与多步构造样板控制**：C1 通过将 `defer`（常规作用域释放，含锁守卫如 `let g = spin_lock(...); defer spin_unlock(g);`）与 `errdefer`（仅在错误早退路径执行，用于多步构造失败回滚）纳入线性消费静态检查，既消除手动在每个 `?` 前重复清理的样板，又能在漏写 `defer`/`errdefer` 时由编译器静态拦截，避免静默泄漏。

| 对比维度 | 方案 A（仿射 + 隐式 Drop） | 方案 C1（POD + `linear` + `defer`/`errdefer`，**采纳**） | 方案 C2（POD + `affine` Drop + `linear`） |
| --- | --- | --- | --- |
| 用户心智模型 | 两层（Copy / Affine） | **两层**（POD 自由值 / `linear` 资源），规则统一 | 三层（POD / Affine / Linear），分支与泛型规则割裂 |
| 显式 `Allocator` 契合度 | 差（容器被迫存 alloc 指针） | **极佳**（`deinit(alloc)` 零指针开销） | 中（容器风格易分裂） |
| 可失败清理（返回 `Result`） | 不支持 | **原生支持** | 仅 `linear` 支持 |
| 隐藏控制流与 Drop Flag | 有（运行期 Drop Flag + 隐式调用） | **完全没有**（纯静态检查，零运行时开销） | 有（Affine 路径仍需 Drop Flag） |
| 双前端（C11 + L2）实现成本 | 高 | **低～中**（纯静态数据流状态机，复用现有 `defer`） | 最高（同时维护两套析构系统） |

**选型定案（2026-12-30）**：销毁机制采纳 **方案 C1（POD 自由丢弃 + `linear` 资源显式消费 + `defer`/`errdefer` 联动，彻底不引入隐式 Drop 与 Drop Flag）**。

```matum
// 1) 显式 Allocator + 零结构体膨胀（对比隐式 Drop 被迫内嵌 8 字节 alloc 指针）
linear struct Buf { ptr: pointer(byte); len: usize; }
function deinit_buf(b: Buf, alloc: mut ref(Arena)): void { ... }

// 2) 条件单分支消费：C1 直接在编译期报错，不插运行期 Drop Flag
function maybe_send(pkt: Packet, cond: bool): void {
    if (cond) {
        send(pkt);
    }
    // ✗ compile_error: linear variable 'pkt' has inconsistent consumption state across branches
}

// 3) 联动 defer / errdefer：多步可失败构造零样板、零泄漏
function open_pair(alloc: mut ref(Arena)): Result(Pair, AllocError) {
    let a: Buf = alloc_buf(alloc)?;
    errdefer deinit_buf(a, alloc);       // 仅在下方 `?` 失败早退时执行
    let b: Buf = alloc_buf(alloc)?;
    return Ok(Pair { a: a, b: b });      // 正常路径移交 a、b，errdefer 不执行
}

// 4) 可失败清理（返回 Result）与锁守卫 defer
//    隐式 Drop::drop(&mut self) 不能返回 Result；C1 显式消费可直接用 `?` 传播错误
function flush_and_close(dev: BlockDev): Result(void, IoError) {
    flush_block_cache(dev)?;             // 若清理失败，错误直接向上传播
    return Ok(void);
}
function update_shared(lk: mut ref(SpinLock)): void {
    let g: LockGuard = spin_lock(lk);
    defer spin_unlock(g);                // 正常返回或 `?` 早退都保证恰好解锁一次
    // ... 临界区 ...
}
```

### 7.4 为何 Rust 未采用线性或混合模型（以及为何 Matum 适用 C1）

Rust 最终选择了「仿射类型 + 隐式 Drop（方案 A）」，既未采用纯线性（C1），也未在仿射之上叠加线性形成混合模型（C2），核心原因有五点——而这五点恰恰反衬出 Matum 选择 C1 的前提差异：

1. **Panic 栈展开（Unwinding）与异常安全冲突**：Rust 标准库支持 `panic = "unwind"` 与 `catch_unwind`，栈展开时程序无法执行后续的显式消费语句，严格线性不变量会被打破，迫使清理退化为隐式 `Drop`。Matum 面向 OS / BIOS / UEFI，无 C++ 异常与栈展开（ADR-0051 `#[panic_handler]` 直接终止/停机），不存在 `catch_unwind` 后继续执行的语义包袱。
2. **泛型生态与 `async` 取消语义的分裂（Bifurcation）**：Rust 在“Leakpocalypse”后将不泄漏移出内存安全边界（允许 `mem::forget` 与 `Rc`/`Arc` 循环泄漏），且全生态泛型 `fn f<T>` 默认隐含“可静默 Drop”。若引入线性类型（`?Drop`），会导致全库泛型签名分裂，且与 `async Future` 随时可被 `drop` 取消的机制根本冲突。这同样是 Rust 社区多次讨论混合模型（C2）却始终搁置的根因——同时维护仿射与线性会让容器（如 `Vec::clear`）和控制流（如条件移动）分裂成两套规则。Matum 无 `async` 运行时与引用计数生态，且采用 C1（两层）而非 C2（三层），从源头避免分裂。
3. **默认全局分配器 vs 显式分配器**：Rust 1.0 起以 `#[global_allocator]` 为默认，`Box`/`Vec`/`String` 释放无需传参，隐式 `Drop::drop(&mut self)` 零体积膨胀（反而后来引入自定义 `Allocator` API 时暴露出结构体被迫携带分配器引用的痛点）。Matum 已在 ADR-0034 确立**无隐藏全局堆 + 显式 `Allocator` + Sized Free**，C1 的带参显式消费反而更契合。
4. **通用应用人体工学 vs 底层零隐藏开销**：Rust 面向从内核到 Web/CLI/GUI 的全栈通用开发，优先降低 C++ RAII 迁移摩擦，愿意接受编译器插入隐式析构点与运行期 Drop Flag。Matum 聚焦 OS / BIOS / UEFI，**零运行期 Drop Flag、无隐藏控制流、汇编透明可控、双前端自举可维护**的权重更高。
5. **与 `defer`/`errdefer` 的工程互补**：Rust 没有语言级 `defer`/`errdefer`，纯显式线性在多步 `?` 早退时会产生严重样板；Matum 已具备 `defer` LIFO（ADR-0039），补齐 `errdefer` 并与 `linear` 静态检查联动后，既消除了早退样板，又保留了编译期防泄漏与显式控制流。

### 7.5 借用、别名与视图模型定案（XOR Mutability + B1 + V1 + R1）

围绕“克制表现力、安全与优化并重”的理念，内存访问与借用模型确立以下四项正交定案：

1. **可变即独占（Aliasing XOR Mutability）**：在安全区内，`mut ref(T)` 存活期间禁止存在指向同一对象的其他任何 `ref(T)` 或 `mut ref(T)`；同一时刻允许多个只读 `ref(T)`。
   - **安全收益**：编译期直接拦截容器扩容悬空（如借出元素/切片后调用 `push` 触发 `realloc`）与迭代失效。
   - **优化收益**：为未来 Block-Argument SSA 优化器（ADR-0029）提供严格的 `noalias` 语义，解锁寄存器提升、循环不变量外提与死存储消除。
   - **拆分与下沉**：同一结构体的非重叠字段允许拆分借用；复杂共享可变图结构（侵入式双向链表、页表树等）显式下沉至 `pointer(T)` + `unsafe` 封装。
2. **非逃逸第二类引用（B1，无 `'a` 生命周期语法）**：`ref(T)` / `mut ref(T)` 只能作为**函数参数、局部变量与局部借用块**存在，**禁止存入自定义 `struct`/`class` 字段与全局变量**。
   - 主动舍弃 Rust 式一等引用与 `'a` 生命周期标注系统，引导程序员以“状态与输入数据分离、索引/句柄、或显式所有权转移”组织数据结构；与 C1 线性类型天然互补（线性值在局部借用期间冻结，借用结束恢复可消费），双前端维护成本可控。
3. **内置非逃逸借用视图（V1）**：`Slice(T)` / `mut Slice(T)` / `Str` 作为**编译器内置的非逃逸借用视图**，与 `ref(T)` 享有同等的独占法则与非逃逸保护（防切片悬空 UAF），不可存入自定义结构体或全局。结构体若需持久持有数据，要么拥有 `linear` 容器，要么在 `unsafe` 下存原始 `pointer(T) + usize`（或存 `(offset, len)` 索引）。
4. **返回借用隐式绑定输入引用（R1）**：不引入 `'a` 语法；函数返回的 `ref(T)` / `mut ref(T)` 或内置借用视图由编译器默认绑定到该函数全部兼容的输入引用参数（返回值存活期间输入对象保持借用锁定），零新语法即可覆盖容器 `get` / `get_mut` / `as_slice` / `first` 等高频场景。

**关键场景代码示例（XOR + B1 + R1 + 精简版 Polonius）**：

```matum
// B1：非逃逸第二类引用——禁止存入自定义结构体或全局变量（免去 `'a` 语法）
struct BadHolder {
    r: ref(i32);  // ✗ compile_error：引用禁止存入自定义结构体字段
}

// XOR：编译期拦截可变与只读并存（防扩容 UAF，并为 SSA 提供 noalias）
function bad_alias(v: mut ref(Vec)): void {
    let p: ref(i32) = first(borrow(dereference(v)));
    push(v, 42);                  // ✗ 报错：p 仍存活，禁止同时可变借用 v
    print(dereference(p));
}

// 精简版 Polonius（M3b）：条件返回借用、否则修改原对象（NLL-lite 会误报，Polonius 可精准放行）
function get_or_insert(m: mut ref(Map), key: i32, val: i32): mut ref(i32) {
    let found: mut ref(i32) = get_mut(m, key); // 发出 loan
    if (found_valid(found)) {
        return found;                          // 路径 A：loan 随返回值流出函数
    }
    insert(m, key, val);                       // 路径 B：found 已不再可达，允许修改 m
    return get_mut(m, key);                    // 重新借用 m 并返回
}

// 拆分借用（Disjoint Fields）：同一结构体的不同字段允许同时可变借用
function split_fields(p: mut ref(Pair)): void {
    let ra: mut ref(i32) = borrow_mut(p.a);
    let rb: mut ref(i32) = borrow_mut(p.b);    // ✓ 字段不重叠，合法
    dereference(ra) = 1;
    dereference(rb) = 2;
}

// R1：返回借用隐式绑定输入引用——无 `'a` 语法也能防悬空
function first(v: ref(Vec)): ref(i32) { ... }  // 返回值借用自动绑定到 v
// let r = first(borrow(vec));
// push(borrow_mut(vec), 9);  // ✗ 报错：r 存活期间 vec 处于只读锁定

// V1：Slice/Str 为内置非逃逸视图；结构体持久存储须改用 RawSlice/RawStr（unsafe）
struct BadCache { s: Slice; }       // ✗ B1 拒绝：视图不得存入结构体字段
struct RawCache { s: RawSlice; }    // ✓ POD 裸视图，解引用由 unsafe 管辖
```

### 7.6 全局可变状态、跨边界与底层硬件内存访问契约（OS / BIOS / UEFI）

1. **全局可变状态隔离（G1～G3，零额外指令开销）**：
   - **G1**：不可变全局常量（`const`）在安全区直接读，0 开销。
   - **G2**：裸可变全局变量（`mut` 全局）**严禁在安全区直接读写或 `borrow_mut`**，必须置于 `unsafe` 内（由程序员自证单核引导期或已关中断）。
   - **G3**：安全区共享可变全局必须封装在同步原语中（`Atomic*`、`SpinLock(T)`、`IrqCell(T)`、`OnceInit(T)`），在指令级与手写 C 锁/原子等价，零额外抽象损耗，且从类型层杜绝忘记加锁或中断重入竞争。

```matum
const PAGE_SIZE: usize = 4096;  // G1：安全区直接读，0 额外指令
let tick_count: u64 = 0;        // 裸可变全局（非 const）

function on_timer(): void {
    tick_count = tick_count + 1;           // ✗ 报错：裸可变全局须进 unsafe
}
function on_timer_safe(): void {
    unsafe { tick_count = tick_count + 1; } // ✓ G2：显式标记风险边界
}
```
2. **`linear` 资源跨越 `unsafe` / FFI / 硬件边界**：
   - 提供纯编译期类型转换原语 `unsafe { linear_into_raw(res) }`（消费线性值并产出裸地址/句柄，移交硬件或 C/UEFI）与 `unsafe { linear_from_raw(raw) }`（从硬件完成队列或 FFI 回收后恢复线性追踪），生成 **0 条机器指令**。

```matum
// 将 DMA 缓冲区移交给网卡硬件（消费线性值），稍后完成中断里回收并恢复线性追踪
let raw: pointer(byte) = unsafe { linear_into_raw(dma_buf) };
submit_to_nic(raw);
// ... 完成队列取回后 ...
let reclaimed: DmaBuf = unsafe { linear_from_raw(raw) };
free_dma(reclaimed);
```

3. **硬件级访问四项契约**：

| 底层场景 | 规划契约 | 设计理由 |
| --- | --- | --- |
| **未初始化内存**（磁盘扇区缓冲、DMA 环、大栈数组） | 普通变量编译期强制先赋值后使用（Definite Initialization）；延迟初始化提供 `MaybeUninit(T)`（写入安全，读出/转为 `T` 需 `unsafe`）；`address(uninit)` 采纳**策略 A**：安全区报错，`unsafe` 内放行（详见 §7.6.1 / [ADR-0061](../adr/0061-maybe-uninit-and-init-tightening.md)） | 兼顾零强制清零的性能、杜绝安全区栈垃圾 UB 与兼容 C/UEFI 出参写法 |
| **MMIO / DMA 共享内存** | **严禁**对 MMIO/DMA 地址创建 `ref(T)` / `mut ref(T)`；必须通过 `pointer(T)` + `volatile_read`/`volatile_write`（ADR-0024）在 `unsafe` 内访问 | 硬件随时可能异步改写内存，违背 `ref` 的独占/不可变前提；隔离硬件易变性以保护普通 `ref` 的激进优化空间 |
| **并发原子内存序** | 在 ADR-0025 现有 `seq_cst` 基础上，已落地标准五档：`Relaxed` / `Acquire` / `Release` / `AcqRel` / `SeqCst`（详见 §7.6.2 / [ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md)） | x86-64 TSO 下 `Acquire`/`Release` 零额外 `lock` 指令开销，避免全员 `seq_cst` 带来不必要性能损耗 |
| **数组 / 切片越界检查** | 安全区 `s[i]` 与 `arr[i]` 默认边界检查（常量越界 `compile_error` + 运行期无符号比较 `panic("index out of bounds")`），`unsafe` 内普通下标仍保留检查；提供方法形式 `unsafe { arr.get_unchecked(i) }` / `unsafe { s.get_unchecked(i) }` 作为极热路径零开销逃生舱（详见 §7.6.3 / [ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md) / `TC-0275`） | 默认安全 + 内核热路径可控逃生 |

```matum
// MMIO：严禁建 ref(u16)，必须 pointer + volatile_read/volatile_write（ADR-0024）
unsafe {
    let vga: pointer(u16) = cast(pointer(u16), 0xB8000);
    volatile_write(vga, cast(u16, 0x0F41));
    let ch: u16 = volatile_read(vga);
}

// 切片边界检查 vs 极热路径逃生舱（ADR-0063 M4c-2 / TC-0275 已落地）
let b: byte = s.get(i);                                  // 默认检查：usize(i) >= s.length 时 panic("index out of bounds")
let y: i32 = unsafe { arr.get_unchecked(i) };            // 显式放弃检查，与手写 C p[i] 指令等价
let c: byte = unsafe { s.get_unchecked(i) };             // 显式放弃检查，零比较/跳转
```

#### 7.6.1 `address(uninit)` 收紧策略与示例（M4a 选型定案，2026-12-30）

M1（[ADR-0058](../adr/0058-definite-init-and-errdefer.md)）在 `MaybeUninit(T)` 落地前留了过渡宽松规则：只要代码里写了 `address(x)`，编译器就**盲信**出参函数一定会把 `x` 写满，直接将其状态置为 `Init`。这在安全区存在两类真实 UB 漏检：

- **例 1：根本未写入，却骗过编译器读出栈垃圾**
  ```matum
  function bad(): i32 {
      let x: i32;
      let p: pointer(i32) = address(x);  // M1 盲信：x 现在已初始化
      return x;                          // 实际读取未初始化栈垃圾
  }
  ```
- **例 2：出参只写部分字段，或中途失败提前返回**
  ```matum
  struct Info { a: i32; b: i32; }
  function partial(): Info {
      let info: Info;
      fill_only_a(address(info));        // 只写了 info.a 或出错提前返回
      return info;                       // info.b 是栈垃圾，M1 仍放行
  }
  ```

把未初始化变量的地址交出去后，编译器无法证明它是否被写满，“保证写满”的责任从编译器转移给了程序员——这正好属于 `unsafe` 的边界。两种收紧方案对比：

| 方案 | 安全区 `address(uninit)` | `unsafe` 内 `address(uninit)` | 代价与适用性 |
| --- | --- | --- | --- |
| **策略 A（采纳，[ADR-0061](../adr/0061-maybe-uninit-and-init-tightening.md)）** | **报错**，要求改用 `MaybeUninit(T)` | **放行**（程序员承诺由 FFI/出参初始化） | 堵住安全区漏洞，同时保持 UEFI/C ABI 出参简洁，存量迁移成本更低 |
| **策略 B（未采纳）** | **报错** | **也报错**，一律 `MaybeUninit(T)` + `as_mut_ptr()` | 规则零特例，但 FFI/UEFI 出参更啰嗦、存量迁移面更大 |

**策略 A 用法示意**：

```matum
// 安全区：显式使用 MaybeUninit
let info: MaybeUninit(Info) = MaybeUninit::uninit();
info.write(Info { a: 1, b: 2 });
let ready: Info = unsafe { info.assume_init() };

// FFI / UEFI 出参：契约显式放进 unsafe
let handle: usize;
unsafe {
    efi_get_handle(address(handle));   // 程序员承诺成功时会写入 handle
}
```

#### 7.6.2 五档原子内存序表达选型与示例（M4c-1 定案，2026-12-30）

在扩展 [ADR-0025](../adr/0025-atomic-operations-and-memory-barrier-builtins.md) 到五档原子内存序（[ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md) / `TC-0274`）时，围绕「怎么表达内存序」讨论并拍板了三个正交问题：

**背景：为何内存序必须是编译期常量？**
内存序决定的是**编译器生成什么机器指令、以及优化遍能否重排周围内存访问**，而不是运行期分支变量：x86-64 TSO 下 `atomic_store(p, v, Ordering::Release)` 发普通 `mov`，而 `Ordering::SeqCst` 发昂贵的 `lock xchg`；ARM64 等弱序架构下 `Relaxed` 是 `ldr`/`str`，`Acquire`/`Release` 是 `ldar`/`stlr`。

**决策 1：必填显式参数 vs 可选尾参（默认 `SeqCst`）**

```matum
// 否决（可选尾参默认 SeqCst）：调用点看不出隐藏的 lock xchg 重开销，且开了默认参数特例
unsafe {
    let v: i32 = atomic_load(p);
    atomic_store(p, 1);                             // x86-64 静默发射 lock xchg！
    let ok: bool = atomic_compare_exchange(p, 0, 1);
    memory_barrier();                               // 静默发射 mfence！
}

// 采纳（必填显式 Ordering::*）：每个调用点的语义与硬件开销 100% 透明
unsafe {
    let v: i32 = atomic_load(p, Ordering::Acquire);
    atomic_store(p, 1, Ordering::Release);          // x86-64 仅发普通 mov（无 lock）
    let old: i32 = atomic_fetch_add(p, 1, Ordering::Relaxed);
    let prev: i32 = atomic_exchange(p, 2, Ordering::AcqRel);
    let ok: bool = atomic_compare_exchange(p, 0, 1, Ordering::AcqRel, Ordering::Acquire);
    memory_barrier(Ordering::SeqCst);
}
```

| 方案 | 写法示例 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- | --- |
| **可选尾参（默认 `SeqCst`）** | `atomic_store(p, 1);` | 兼容 ADR-0025 旧写法 | 在调用点隐藏昂贵的 `lock xchg`；给 6 个内建开了普通函数没有的变参/默认参数特权 | 否决 |
| **必填显式参数（采纳）** | `atomic_store(p, 1, Ordering::Release);` | 硬件开销与并发契约在调用点 100% 可见；语言规则一致（无默认参数特例）；实测 `src/lib/` 与 `compiler/src/` 实际调用点均为 0，迁移成本极低 | 需一次性迁移存量测试文件中约 40 余行调用点 | **采纳** |

> **延伸参考：为何 Rust 不支持函数默认参数？**
> ① 调用点局部可读（不用跳转查签名猜隐藏默认值）；② 函数是一等值并可转 `fn(...) -> R` / 实现 `Fn` trait，默认参数会破坏单一函数签名类型且与借用/生命周期纠缠；③ 改默认值会静默改变调用方行为（SemVer 风险）；④ 已有 `Option<T>`、`..Default::default()`、Builder 等零成本替代。Matum 同样**不引入通用默认参数语法**——即便早期讨论过“内建允许省略尾参”，最终也因不背历史包袱而选择彻底必填显式。

**决策 2：命名空间 `Ordering::*` vs 裸短名 vs 字符串/整数**

```matum
// 采纳：Ordering::*（与 Matum `::` 命名空间风格一致，不污染顶层标识符）
unsafe {
    atomic_fetch_add(address(rx_packets), 1, Ordering::Relaxed);
    atomic_store(address(lock_flag), 0, Ordering::Release);
}

// 否决：裸短名（占用 5 个顶层名，易与用户自己的 Acquire/Release 冲突）
// unsafe { atomic_store(address(lock_flag), 0, Release); }

// 否决：字符串或裸整数魔法值（可读性差、易拼错）
// unsafe { atomic_store(address(lock_flag), 0, "release"); }
// unsafe { atomic_store(address(lock_flag), 0, 3); }
```

**决策 3：编译器静态识别伪命名空间 vs 真实 `enum Ordering`**

```matum
// 真实枚举（方式二）允许把内存序存变量、传给普通函数：
//   let o: Ordering = Ordering::Release;
//   function my_store(p: pointer(i32), v: i32, ord: Ordering): void {
//       atomic_store(p, v, ord);  // 若无 LLVM 级常量折叠，这里只能在运行期 match 分发跳表！
//   }
//
// 伪命名空间（方式一，采纳）：
//   let o = Ordering::Release;    // ✗ 直接报错：Ordering 不是运行期类型
//   atomic_store(p, 1, 3);        // ✗ invalid atomic memory ordering
//   atomic_store(p, 1, Ordering::Release); // ✓ 编译期直接映射到 IR_ORD_RELEASE -> mov
```

| 对比维度 | 伪命名空间 `Ordering::*`（**采纳**） | 真实枚举 `core::Ordering`（否决） |
| --- | --- | --- |
| 是否定义运行期类型 | 否（仅在 6 个原子内建参数位静态识别） | 是（`export enum Ordering { ... }`） |
| 裸机 / `--no-runtime` | 开箱即用，零 `core` 依赖 | 需 `import core` 或语言预置全局 |
| 写 `let o = Ordering::Release;` | 编译期拒绝（诚实反映“必须是编译期常量”） | 允许存变量/传参，但若无 LLVM 级常量折叠，热路径会偷偷生成 `match` 分发跳表（Rust 的 `Ordering` 就是靠运行期 `match` 分发 + LLVM 折叠兜底） |
| 双前端（C11 + L2）成本 | **极低**（parser 零改动：C11 已解析为 `AST_ENUM_VARIANT`，L2 已解析为 `AST_FIELD(flags=1)`） | 需处理枚举声明、跨模块导入与变量常量折叠 |
| 未来演进 | 如以后落地受限 `comptime` 或强常量折叠，升级为 `enum Ordering` **用户调用点零迁移** | 一步到位但过早引入割裂心智模型 |

**选型定案（2026-12-30）**：结合 Matum「带着镣铐跳舞」哲学（**显式、零隐藏运行期开销、诚实心智模型、双前端易维护**），采纳 **必填显式 + 编译器静态识别的 `Ordering::*` 伪命名空间**（已于 `ADR-0063` / `TC-0274` 落地）。

#### 7.6.3 数组/切片默认边界检查与 `unsafe { get_unchecked }` 选型与示例（M4c-2 定案，2026-12-30）

在落地 [ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md) 第二子切片（`M4c-2` / `TC-0275`）时，围绕「默认边界检查怎么覆盖、逃生舱 API 长什么样、以及无 `#[panic_handler]` 的裸机/16 位 ROM 目标越界怎么处理」进行了详细评估与拍板。

**背景知识：为何默认开启无符号边界检查，且 `unsafe` 内也不隐式关闭？**
1. **默认开启（Debug 与 Release 一致）**：系统/内核的 Release 构建恰恰是越界读写（buffer over-read / out-of-bounds write）漏洞危害最高的场景；仅在 Debug 开启检查会制造「测试环境安全、生产环境裸奔」的错觉。
2. **用无符号比较一次捕获上下界**：对运行期下标 `i` 与已知长度 `N`（或 `s.length`），编译器统一将 `i` 转换为 64 位无符号整数 `usize` 后做 `cmp (usize)i, N`（x86-64 下用 `jb` 跳转至正常访问路径）。若 `i` 为负数（例如 `-1`），转换为无符号后变为极大数（`0xFFFFFFFF` 或 `0xFFFFFFFFFFFFFFFF`），天然满足 `>= N` 并进入越界 `panic` 分支——**只需一条比较指令同时拦截负索引与上界越界**。
3. **编译期常量零开销折叠与报错**：若索引是编译期常量表达式（`eval_const_int` 命中），`0 <= i < N` 时直接跳过比较与跳转（零额外指令）；`i < 0` 或 `i >= N` 时直接在编译期报 `compile_error: index out of bounds`，不必等到运行时踩雷。
4. **`unsafe` 块内普通 `a[i]` 仍保留检查**：在 OS/驱动代码中，`unsafe` 块往往只是为了调用 MMIO、`volatile_read` 或转换裸指针，顺手写的普通数组下标 `arr[i]` 依然希望受到保护。如果进入 `unsafe` 就静默关闭所有 `arr[i]` 的检查，极易引入隐蔽越界。只有程序员**显式写出** `arr.get_unchecked(i)` / `s.get_unchecked(i)` 时，才放弃边界检查。
5. **IR 策略 `IR-A`**：首版在前端 `irgen` 直接展开为平台无关的无符号比较 + 条件跳转 + 既有 `panic("index out of bounds")` 出口（不新增 `IR_BOUNDS_CHECK` 指令、不改 `x64_ir.c`），把显式 `IR_BOUNDS_CHECK` 与循环值域消除优化延后至 **M4d**。

**决策 1：逃生舱与切片访问 API 形式（方法语法 vs 全局内建名）**

| 方案 | 书写示例 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- | --- |
| **选项 A：全局内建名** | `get_unchecked(arr, i)`、`slice_get(s, i)`、`slice_set(s, i, v)`、`slice_get_unchecked(s, i)` | 风格与 `atomic_load(p, order)`、`borrow(x)`、`dereference(p)`、`volatile_read(p)` 一致，双前端零 `AST_METHOD_CALL` 拦截改动 | 点号链式感不如方法语法，读起来更像 C 辅助函数 | 未采纳 |
| **选项 B：方法语法（采纳）** | `arr.get_unchecked(i)`、`arr.set_unchecked(i, v)`、`s.get(i)`、`s.set(i, v)`、`s.get_unchecked(i)`、`s.set_unchecked(i, v)` | 与 Rust / 现代系统语言心智模型一致，数组与 `Slice`/`Str` API 对称、调用点简洁直观；同样零 parser 改动 | 双前端需在方法调用降级与类型推导处显式拦截（C11 拦截 `AST_METHOD_CALL`，L2 拦截 `AST_CALL` + `AST_FIELD`，并从 `cg.sr.names` 识别跨模块 `Slice`/`Str`） | **采纳**（用户 2026-12-30 拍板 `1 = B`） |

完整正/反代码示例：

```matum
import "memory";

function get_idx(v: i32): i32 {
    return v;
}

function demo_bounds_check(): void {
    let arr: i32[4];
    arr[0] = 10;
    arr[1] = 20;
    arr[2] = 30;
    arr[3] = 40;

    // 1. 合法编译期常量：编译期折叠，零比较、零跳转指令
    println(arr[1]);

    // 2. 编译期常量越界：直接编译期报错 `index out of bounds`
    // println(arr[4]);   // ✗ compile_error: index out of bounds
    // println(arr[-1]);  // ✗ compile_error: index out of bounds

    // 3. 运行期索引：自动插入无符号比较 `usize(i) >= 4` -> panic("index out of bounds")
    let i_ok: i32 = get_idx(3);
    let i_bad: i32 = get_idx(4);
    let i_neg: i32 = get_idx(-1);
    println(arr[i_ok]);   // ✓ 输出 40
    // println(arr[i_bad]); // 运行期退出码 101，输出 `panic: index out of bounds`
    // println(arr[i_neg]); // 负有符号数转无符号后 >= 4，同样触发 `panic: index out of bounds`

    // 4. unsafe 块内普通 arr[i] 仍默认检查（防止顺手写错）
    unsafe {
        // println(arr[i_bad]); // 依然触发 `panic: index out of bounds`
        println(arr.get_unchecked(i_ok));   // ✓ 显式放弃检查，零比较指令
        arr.set_unchecked(i_ok, 99);        // ✓ 显式放弃检查，直接写内存
    }

    // 5. 安全区调用 get_unchecked：直接编译期报错
    // println(arr.get_unchecked(0)); // ✗ compile_error: get_unchecked() requires an unsafe block

    // 6. Slice / Str 视图安全访问与逃生舱（Str 为只读视图，不开放 set / set_unchecked）
    let buf: byte[3];
    buf[0] = 65;
    buf[1] = 66;
    buf[2] = 67;
    let s: Slice;
    unsafe {
        s.data = address(buf[0]);
    }
    s.length = 3;

    println(cast(i32, s.get(get_idx(0))));  // ✓ 默认检查 `usize(i) >= s.length`
    s.set(get_idx(1), 88);                  // ✓ 写透前先做边界检查

    unsafe {
        println(cast(i32, s.get_unchecked(get_idx(0)))); // ✓ 零检查读取
        s.set_unchecked(get_idx(2), 90);                 // ✓ 零检查写入
    }

    // 空切片（length == 0）访问任何下标均触发越界 panic
    let empty: Slice;
    empty.data = null;
    empty.length = 0;
    // println(cast(i32, empty.get(get_idx(0)))); // 运行期 `panic: index out of bounds`

    // 安全区调用切片逃生舱同样报错
    // println(cast(i32, s.get_unchecked(0))); // ✗ compile_error: get_unchecked() requires an unsafe block
}
```

> **明确不做边界检查的对象**：裸指针 `pointer(T)` 解引用与指针算术（本身已受 `unsafe` 管辖，[ADR-0032](../adr/0032-unsafe-boundary.md)）。

**决策 2：无 `#[panic_handler]` 的 freestanding / `8086-rom` 目标越界策略**

当目标程序在 `--target=x64-freestanding` 或 `--target=8086-rom` 下编译，并且包含了**运行期未知下标**（例如从硬件端口或参数读来的 `i`）：

```matum
// 编译命令：matumc --target=8086-rom rom.mtm
function main(): i32 {
    let table: i32[4];
    let i: i32 = read_port();   // 编译期不知道 i 是几
    return table[i];            // 编译器必须在这里插入“若 i >= 4 则越界处理”的分支
}
```

两种候选方案对比：

| 方案 | 无 `#[panic_handler]` 时的行为 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- | --- |
| **选项 A：直接复用 `lower_panic`（采纳）** | 编译期直接报错：`freestanding target requires a #[panic_handler] function` | 与 [ADR-0051](../adr/0051-panic-and-panic-handler.md) 契约 100% 一致，绝不在开发者不知情的情况下静默塞入 `cli; hlt` 死机；逼迫作者显式提供处理器或显式写出 `unsafe { table.get_unchecked(i) }` | 存量无 `#[panic_handler]` 的裸机内核/ROM 代码必须显式补处理器或迁移为 `get_unchecked` | **采纳**（用户 2026-12-30 拍板 `2 = A`） |
| **选项 B：最小 `hlt` 兜底** | 编译通过；运行时若真的发生 `i >= 4`，CPU 直接 `cli; hlt` 停机，无任何诊断信息 | 不要求老代码补 `#[panic_handler]` | 静默死机难以排查，破坏 ADR-0051「freestanding 必须有 `#[panic_handler]`」的统一契约 | 否决 |

**落地验证与真实案例（`TC-0275`）**：
- **x64-freestanding 内核案例（`tests/x64_os/kernel/kernel.mtm`）**：内核 `kput_u64` 内有运行期下标 `buf[pos]`，无处理器时被编译期准确拦截，补齐最小 `#[panic_handler]` 后双前端与 Bochs 全绿：
  ```matum
  #[panic_handler]
  unsafe function kernel_panic(msg: String): void {
      kputs("panic: ");
      let _ = msg;
      cpu_halt_loop();
  }
  ```
- **8086-rom 案例（`tests/rom8086/{s2_tables,s3_ram,s3b_seg}.mtm`）**：按 ADR-0051 决策 5，`8086-rom` 目标本身**禁止**定义 `#[panic_handler]`，因此 16 位 ROM 上的运行期查表无法靠添加处理器解决，正确写法是将其显式迁移到零开销的 `unsafe { zeroes.get_unchecked(i) }` / `unsafe { table.set_unchecked(i, i) }`（双前端 `backend_8086` 已放行该内建数组逃生舱，不误报 `struct/class is not supported`）。
- **多单元 L2 自举链接经验**：库单元发射运行期越界分支时，错误字符串标签采用模块唯一命名 `matum_oob_str_m<cur_mod_idx>`（避免跨 `.obj` 重定义），且主单元须显式导出 `PUBLIC __matum_panic_default`（避免多单元链接报 `LK005: undefined symbol '__matum_panic_default'`）。

#### 7.6.4 SSA `noalias` 标记、屏障保护、`IR_BOUNDS_CHECK` 与 `--ssa-stats` 可观测性（M4d 定案，2026-12-30）

> **状态声明（P-04 / I-07）**：本节记录 2026-12-30 用户批准的 [ADR-0064](../adr/0064-ssa-noalias-and-bounds-check-elim.md)（`Accepted`，L3）完整选型决策、背景与示例。按 `M4d-1`（`noalias` + 屏障保护）→ `M4d-2`（`IR_BOUNDS_CHECK` + 三规则保守消除 + `--ssa-stats` 4 项统计）拆卡实施，落地前不得将其中优化能力宣称为已实现。

##### 决策 1：`noalias` 标记范围与屏障保护（拍板 `NA-A`）

**背景与问题**：

- 在底层编译优化中，阻止编译器「少读一次内存、把值缓存在寄存器里」的最大障碍叫 **指针别名（Pointer Aliasing）**——编译器不知道两个指针 `dst` 和 `src` 是否指向同一块内存。如果怀疑它们可能重叠，每次写 `*dst` 后都必须假设 `*src` 的值可能被改写，从而被迫重新从内存加载。
- Matum 在 M3（[ADR-0060](../adr/0060-borrow-exclusivity-and-global-isolation.md)）已经通过借用检查保证了：**安全区 `mut ref(T)` 存活期间，不存在指向同一对象的其他 `ref(T)` 或 `mut ref(T)`**。但在当前代码里，这个「保证不重叠」的事实进入 SSA IR（`src/ir/ssa.h`）后就丢掉了。
- 与此同时，处于 `unsafe` 语义域的裸指针 `pointer(T)`（例如 C FFI、MMIO 寄存器、侵入式链表节点）**没有**经过 XOR 独占检查，两个裸指针完全可能指向同一地址或同一硬件寄存器。
- 此外，M4c-1（[ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md)）引入的五档原子序中，在 x86-64 TSO 下 `IR_FENCE(Acquire/Release/AcqRel)` 仅作为编译器屏障（0 字节机器指令），后续任何 SSA 优化遍都不得删除或跨越它重排内存操作。

**备选方案对比**：

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **NA-A（采纳）**：在 `SsaValue` 与 `IrInstr`（标志 `IRF_NOALIAS = 1024`）上携带布尔 `noalias` 标记（仅对 `mut ref(T)` 形参、经 XOR 验证的局部非逃逸借用置位）；`--ssa` / `--ssa-opt` 显式打印 `[noalias]` | 零新语法、与现有 `SsaValue` 元数据模型（`is_array`/`is_param`/`is_string`）同构；前端判定一次即可随值传播；`--ssa-stats` 可直接统计 `noalias_values` | 仅表达「与本函数其他指针/全局不别名」的基础独占契约，不表达成对别名图（pair-wise alias set） | **采纳**（用户 2026-12-30 拍板） |
| **NA-B**：在 SSA 层实现完整的 LLVM 风格 TBAA + AliasSet 矩阵 | 理论精度最高 | 复杂度与双前端维护成本剧增，超出 M4d 最小闭环目标 | 否决 |
| **NA-C**：仅在文档中承诺 `noalias`，不在 IR 中显式记录 | 零改动 | 违反 I-07 与「优化生效可观测」验收标准 | 否决 |

**结论与取舍理由**：采纳 `NA-A`。`mut ref(T)` 形参经前端语义层一次性置位 `is_noalias = 1`；`pointer(T)` / `pointer(immut T)` 裸指针、全局可变变量地址、`volatile`/`atomic` 指针一律保持 `is_noalias = 0`。同时确立屏障保护铁律：`ssa_optimize_program`（含 DCE、常量传播、内联与后续 CSE/LICM）必须将 `IR_FENCE`（全部五档内存序，含 `Acquire`/`Release`/`AcqRel` 编译器屏障）、`IRF_VOLATILE`、`IRF_ATOMIC` 与 `IR_BOUNDS_CHECK` 视为有副作用/不可消除锚点，严禁删除或跨越它们重排内存访问。

**完整的正/反代码示例**：

```matum
// 例 1（可标 [noalias]）：mut ref(T) 经 ADR-0060 保证 dst 与 src 绝不指向同一对象
function accum_twice(dst: mut ref(i32), src: ref(i32)): void {
    dereference(dst) = dereference(dst) + dereference(src);
    dereference(dst) = dereference(dst) + dereference(src);
}
// - 若不标 [noalias]：写回 dst 后，编译器必须怀疑 src 可能被改写，第二次被迫重新 load_ind src。
// - 若标 [noalias]：编译器确知 dst 与 src 不重叠，可直接复用第一次 load_ind src 的寄存器值。

// 例 2（严禁标 [noalias]）：裸指针可能别名（比如调用方传入 copy_raw(p, p) 或相邻重叠区）
unsafe function copy_raw(dst: pointer(i32), src: pointer(i32)): void {
    dereference(dst) = dereference(src);
    dereference(dst) = dereference(dst) + dereference(src);
}
// 若错误给 dst/src 标了 [noalias]，当 dst == src 时，优化器复用旧值就会算错。

// 例 3（严禁标 [noalias] + 严禁跨屏障重排）：内核发布/获取模式（ADR-0063）
unsafe function publish_flag(data: pointer(i32), ready: pointer(i32)): void {
    dereference(data) = 42;
    memory_barrier(Ordering::Release); // x64 TSO 下为 0 字节编译器屏障，绝不能删
    atomic_store(ready, 1, Ordering::Relaxed);
}
// 若删除或跨越 IR_FENCE 重排，ready = 1 可能先于 data = 42 发射，引发并发可见性 bug。
```

##### 决策 2：SSA `IR_BOUNDS_CHECK` 表达、三规则保守消除与双切片划分（拍板 `BC-A` + 双切片）

**背景与问题**：

- 在 `M4c-2`（[ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md) / `TC-0275`）中，为了默认内存安全，所有运行期数组/切片下标访问 `a[i]` 都自动插入了边界检查：若 `usize(i) >= len` 则调用 `panic("index out of bounds")` 并 trap。
- **但这里存在一个直接冲突**：`src/ir/irgen.c` 的 `emit_bounds_panic`（L4079）在开启 SSA 双发射时直接设置了 `cx->ssa_func->incomplete = 1`，而 `src/ir/ssa.c` 的 `ssa_optimize_program`（L1885）**只要看到 `incomplete == 1` 就跳过整个函数**。结果就是：现在任何一个包含 `a[i]` 运行期下标的函数（几乎涵盖所有真实算法与内核循环），都完全无法进入 SSA 优化或 `--ssa-codegen`。
- 如果不新增显式 `IR_BOUNDS_CHECK(idx, len)` 指令，优化遍就只能用脆弱的模式匹配去认 `IR_BINOP(>=) + IR_JZ + panic + trap` 四条散装指令，一旦中间插了内联或常量折叠就会认不出来。

**备选方案对比**：

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **BC-A（采纳）**：在 SSA 新增显式 `IR_BOUNDS_CHECK(idx, len)` 指令（解除 `incomplete = 1`），在 `ssa_optimize_program` 中执行三规则保守消除；Lowering 时将剩余检查展开为既有 `cmp >= unsigned` + `jz ok` + `panic("index out of bounds")` + `trap` | 彻底解除 `emit_bounds_panic` 对 SSA 的阻塞；优化遍无需脆弱地模式匹配散装指令；`--ssa-opt` 与 `--ssa-stats` 能精确对比消除前后数量；`x64_ir.c`/`backend_8086.c` 零改动 | 需在 `ir.h` / `ssa.c` 新增 `IR_BOUNDS_CHECK` 指令及 Lowering 分支，短期内与线性 IR 路径存在轻微不对称 | **采纳**（用户 2026-12-30 拍板） |
| **BC-B**：保持 `irgen` 展开为 `IR_BINOP >=` + `IR_JZ` + `panic`，在 SSA 中做模式匹配消除 | 不新增 `IrOp` | 模式脆弱，易受内联/常量折叠/块合并影响；且仍需为 `panic` + `trap` 补齐 SSA 发射 | 否决 |
| **BC-C**：将边界检查消除推迟到后端汇编层 | 不碰 SSA | 违背 I-01/I-03，无法复用于多个后端（x64/8086/未来 ARM64） | 否决 |

**结论与取舍理由**：采纳 `BC-A`，严格遵守「**宁可漏消一次边界检查，绝不误消一次可能越界的访问**」保守正确性原则，在 `ssa_elim_bounds_checks_func(SsaFunc *f)` 中先实现三条确定性规则：① **常量证明**（`lhs`、`rhs` 均为 `IRV_IMM` 且 `unsigned(lhs) < unsigned(rhs)` 则删除，否则保留）；② **同块支配去重**（同块先前已有相同 `(lhs.id, rhs.id)` 检查且未修改则删后续重复检查）；③ **规范计数循环证明**（`i = 0` 非负常量初值 → 块头 `br (i < N)` → 循环体使用 `i` 且 `len >= N` → 回到块头仅做严格正步长递增 `i = i + 1`，消除循环内 `IR_BOUNDS_CHECK(i, len)`）。并拆为两张独立任务卡：**`M4d-1`**（`noalias` + 屏障保护，改动小、不改控制流）与 **`M4d-2`**（`IR_BOUNDS_CHECK` + 三规则消除 + 统计，集中回归 `tests/arrays/` 与 `tests/ir_ssa/`）。

**完整的正/反代码示例**：

```matum
// 例 1（规范递增循环 → 可安全消除）：
function sum_arr(a: i32[8]): i32 {
    let s: i32 = 0;
    let i: i32 = 0;
    while i < 8 {
        s = s + a[i];   // 现状：emit_bounds_panic 置 incomplete=1，整函数跳过 SSA 优化
                        // BC-A：发 IR_BOUNDS_CHECK(i, 8)；优化遍证明 0 <= i < 8 后删除检查
        i = i + 1;
    }
    return s;
}

// 例 2（同块重复检查 → 可安全去重）：
function sum_pair(a: i32[8], idx: i32): i32 {
    let x: i32 = a[idx]; // 第一次检查：保留 IR_BOUNDS_CHECK(idx, 8)（越界在此 panic）
    let y: i32 = a[idx]; // 第二次检查：idx 与 len 均未变，删除重复检查
    return x + y;
}

// 例 3（无法证明的外部索引 → 必须保留）：
function read_at(a: i32[8], idx: i32): i32 {
    return a[idx];       // 无法证明 0 <= idx < 8：保留 IR_BOUNDS_CHECK(idx, 8)，越界必 panic
}
```

##### 决策 3：`--ssa-stats` 可观测统计指标（拍板采纳 4 个确定性字段）

**背景与问题**：

- 架构宪章与 [memory-model-plan.md](./plan/memory-model-plan.md) §4 对 `M4d` 写明的硬性验收门槛是：**「边界检查与 `noalias` 优化生效可观测」**。
- 在 Matum 中，目前没有一套 LLVM 风格的 pass 调试日志；现有 `--ssa-stats`（`src/main.c` L221）是唯一的量化优化前后对比入口。如果只靠人眼翻 `--ssa-opt` 文本，很难写自动化回归断言，也容易在后续重构时不小心把优化弄失效却没人发现（静默退化）。

**结论与取舍理由**：在 `--ssa-stats` 输出中新增 4 个确定性字段：`noalias_values`、`bounds_checks_before`、`bounds_checks_after`、`bounds_checks_removed`，写入 `tests/ir_ssa/` 自动化断言，杜绝静默退化。

**预期输出示例**（`matumc --ssa-stats tests/ir_ssa/test_ssa_bounds_elim.mtm`）：

```text
=== SSA STATS ===
@sum_arr:
  instrs: 14 -> 13 (-1)
  noalias_values: 0
  bounds_checks_before: 1
  bounds_checks_after: 0
  bounds_checks_removed: 1

@sum_pair:
  instrs: 9 -> 8 (-1)
  noalias_values: 0
  bounds_checks_before: 2
  bounds_checks_after: 1
  bounds_checks_removed: 1

@read_at:
  instrs: 5 -> 5 (0)
  noalias_values: 0
  bounds_checks_before: 1
  bounds_checks_after: 1
  bounds_checks_removed: 0

@accum_twice:
  noalias_values: 1
  bounds_checks_before: 0
  bounds_checks_after: 0
  bounds_checks_removed: 0
```

有了这四个确定性字段，测试用例可以直接断言：
- `@sum_arr`：`bounds_checks_removed: 1`、`bounds_checks_after: 0`（证明循环消除真生效）；
- `@sum_pair`：`bounds_checks_before: 2`、`bounds_checks_after: 1`（证明同块去重真生效，且没误删第一次检查）；
- `@read_at`：`bounds_checks_after: 1`（证明未知索引没有被误消，安全底线守住）；
- `@accum_twice`：`noalias_values: 1`（证明 `mut ref(T)` 独占性真传到了 SSA）。

### 7.7 内存分配模型定案（A1 + 四层金字塔 + Arena-1/2 + N1）

1. **彻底显式分配器（A1）**：语言核心与 `core`/`alloc` 不存在隐式全局堆；历史 `new`/`delete` 在 **M4b 直接报错拒绝**（2026-12-30 定案，不再仅发 deprecation 警告）。凡触发动态分配的函数须在签名显式接收 `alloc: mut ref(A)`；全链路分配与扩容默认可失败，返回 `Result(T, AllocError)`；泛型包装 `alloc_one(T)`/`alloc_slice(T, n)` 编译期从 `TypeTable`（ADR-0057）提取 `sizeof(T)` 与 `alignof(T)`（含 `#[align(4096)]`），实现零运行时计算开销与 Sized Free 对齐安全。
2. **四层分配金字塔**：
   - **L0 零分配**：栈、静态区、`FixedVec(T, N)`、`MaybeUninit(T)`（引导与中断路径首选）。
   - **L1 区域分配（`Arena`）**：O(1) 递增分配、整块回收，采用两种互补形态：
     - **Arena-1（临时切片/对象）**：`Arena` 本身为 `linear`，`alloc_slice` 仅借用只读 `ref(Arena)`（内部由标准库极小受控 `unsafe` 游标单调递增，确保分出切片严格不相交且可连续分配），`reset()` 需 `mut ref(Arena)`、`deinit(backing)` 消费 `Arena`，在 B1 + XOR 下编译期 100% 杜绝 `reset`/`deinit` 后悬空 UAF。
     - **Arena-2（索引池）**：返回整数句柄 `NodeId`（POD），用于 AST/树/图等自引用结构，零 `unsafe` 且 32 位索引更省内存。
   - **L2 固定块对象池（`Pool` / `Slab`）**：O(1) 无碎片分配与精确 `linear` 归还，服务高频同尺寸内核对象。
   - **L3 通用页/堆（Buddy / TLSF / UEFI `AllocatePool` / OS `mmap`）**：主要作为 L1/L2 后备内存来源或处理变长交错分配。

```matum
// Arena-1（LinearArena）：alloc_slice 只借用 ref(LinearArena)，可连续分配而不触发 XOR 冲突
let arena: LinearArena = linear_arena_init(base, 4096);
let a = linear_arena_alloc_slice(borrow(arena), 16, 4, 4)?;
let b = linear_arena_alloc_slice(borrow(arena), 8, 8, 8)?;   // ✓ 与 a 严格不相交
// linear_arena_reset(borrow_mut(arena));  // 若 a/b 仍存活，XOR 独占检查拦截悬空 UAF
linear_arena_deinit(arena);                                // 消费线性值，漏写即 compile_error

// Arena-2（IndexArena）：返回 32 位 NodeId 句柄，适合 AST/树/图等自引用结构
let pool: IndexArena = index_arena_init();
let id: u32 = index_arena_push(borrow_mut(pool), 42)?;
let val: Option(i64) = index_arena_get(borrow(pool), id);  // 越界返回 Option::None

// D-A 淘汰历史 new/delete（ADR-0062 M4b-3 已落地）：
// let p = new Node; delete p;   // ✗ compile_error: new/delete are removed; use explicit Allocator
```
3. **非阻塞分配静态约束（N1，[ADR-0062](../adr/0062-nonblocking-allocator-arena-and-new-delete.md) 拍板 N-B）**：通过 `trait Sub: Super` 继承与 `impl Trait for Type;` 显式标记声明（`impl`/`for` 作上下文关键字），在 `Allocator` 之上定义零开销标记 trait `NonBlockingAllocator: Allocator`（`Arena`/`LinearArena`/无锁 `Pool`/中断应急池显式 `impl`，会睡眠换页的分配器不 `impl`）。中断或持锁路径 API 约束 `A: NonBlockingAllocator`，编译期拦截经典中断分配死锁，无需引入运行期 `AllocFlags` 或约定式空壳标记方法。

```matum
// 否决 N-A：在空标记 trait 里塞约定式空壳函数（未来 Send/Sync 等都要复制）
// trait NonBlockingAllocator { function non_blocking_marker(): void; }

// 采纳 N-B：trait 继承 + 显式零开销标记 impl
trait NonBlockingAllocator: Allocator { }
impl NonBlockingAllocator for Arena;

function on_irq[A: NonBlockingAllocator](a: A): void {
    let r = alloc_raw(a, 64, 8);
}
// on_irq(arena);          // ✓ 通过
// on_irq(blocking_heap);  // ✗ type 'BlockingHeap' does not implement trait 'NonBlockingAllocator'
```

### 7.8 后续分阶段 ADR 落地建议（规划）

遵循 Matum「按切片逐项 ADR、双前端（C11 + L2）同步」的工程纪律，建议按以下依赖顺序拆分正式 ADR 与实施切片：

1. **切片 M1（前置基建，已落地：`ADR-0058` / `TC-0260`）**：`Definite Initialization`（先赋值后使用静态检查）+ `errdefer` 语句（补齐与 `defer` 的对称性）。
2. **切片 M2（销毁机制 C1，已落地：`ADR-0059` / `TC-0261`）**：`linear` 类型标记、传染性规则、移动后失效（use-after-move）、分支汇合消费一致性、`defer`/`errdefer` 线性消费联动、以及 `linear_into_raw`/`linear_from_raw`。
3. **切片 M3（访问与借用 B1 + XOR + V1 + R1 + 全局隔离，已落地：`ADR-0060` / `TC-0264`～`TC-0267`）**：局部可变独占检查（精简版 Polonius，含结构体非重叠字段拆分）、禁止自定义结构体/全局存 `ref(T)`、内置非逃逸 `Slice(T)`/`Str` 视图、返回借用隐式绑定、以及裸可变全局 `unsafe` 隔离。
4. **切片 M4（分配体系与底层硬件/SSA 衔接，按 `M4a → M4b → M4c → M4d` 推进）**：
   - **M4a**（[ADR-0061](../adr/0061-maybe-uninit-and-init-tightening.md)，`Accepted`，`TC-0268` 已落地）：`core::MaybeUninit(T)`、安全区 `address(uninit)` 禁令（策略 A：`unsafe` 内放行）与聚合部分初始化收紧；
   - **M4b**（[ADR-0062](../adr/0062-nonblocking-allocator-arena-and-new-delete.md)，`Accepted`，拍板 N-B + D-A）：`trait Sub: Super` + `impl Trait for Type;`、`NonBlockingAllocator` 静态约束、`Arena-1/2` 标准库升级、历史 `new`/`delete` 立即报错（按 `M4b-1 → M4b-2 → M4b-3` 实施）；
   - **M4c**（[ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md)，`Accepted`）：**M4c-1**（`TC-0274` 已落地）必填显式 `Ordering::*` 五档原子内存序（`Relaxed`/`Acquire`/`Release`/`AcqRel`/`SeqCst`）+ x64 TSO 映射；**M4c-2**（`TC-0275` 已落地）数组/切片默认边界检查（常量越界 `compile_error` + 运行期 `panic`、freestanding 无 `#[panic_handler]` 直接报错）与方法形式 `unsafe { arr.get_unchecked(...) }` / `Slice`/`Str` 逃生舱；
   - **M4d**（[ADR-0064](../adr/0064-ssa-noalias-and-bounds-check-elim.md)，`Accepted`，拍板 `NA-A` + `BC-A` + 4 项统计）：向 Block-Argument SSA（[ADR-0029](../adr/0029-block-argument-ssa-ir.md)）传递 `noalias` 标记、保护 `IR_FENCE`/`volatile`/`atomic` 屏障、引入 `IR_BOUNDS_CHECK` 并落地三规则保守消除与 `--ssa-stats` 可观测统计（详见 §7.6.4，按 `M4d-1 → M4d-2` 开卡实施）。

## 8. IR 形态选型评估记录（工程实践与性能第一视角）

> 本节补充记录 2026-12-30 基于「**工程实践可行（非研究语言）+ 性能第一**」定位对内部 IR 形态的综合复核结论，与已批准的 [ADR-0029](../adr/0029-block-argument-ssa-ir.md) 保持一致。

### 8.1 四种主流工程 IR 综合对比

| 维度 | 纯线性 TAC（现状） | 经典 `phi` SSA（LLVM 风格） | **Block-Argument SSA（采纳，ADR-0029）** | Sea of Nodes（TurboFan 风格） |
| --- | --- | --- | --- | --- |
| **运行时性能上限** | 较低（跨块优化难做） | **最高** | **最高（与 `phi` 严格同构等价）** | 最高 |
| **优化算法通用性** | 差（需反复重建 def-use） | 极好（学术/工业资料最多） | 极好（SCCP/GVN/DCE/LICM 全通用） | 好但调度易出错 |
| **构造与校验复杂度** | 最低 | 较高（需支配树 + 支配边界 + `phi` 前驱对齐） | **低**（单遍构造 + 边参数个数契约） | 极高 |
| **销毁 / 寄存器分配** | 难做高质量分配 | 中高（关键边拆分 + `phi` 并行拷贝消解） | **较干净**（跳转边天然承载并行拷贝） | 极高（全局调度） |
| **双前端/自举可维护性** | 好 | 较差（C11 + L2 同步成本高） | **好**（Cranelift / MLIR / Swift SIL 同路线） | 极差 |
| **结论** | 不足以支撑性能第一 | 无必要回头替换 | **工程最优平衡点** | **明确排除** |

### 8.2 核心结论：为何不回头采用经典 `phi` 指令 SSA

1. **性能天花板完全等价**：Block-Argument SSA 与经典 `phi` 指令 SSA 在数学上严格一一等价（`block B(x: T)` + 边 `jump B(v)` ⟺ `B:` 入口 `x = phi [pred: v]`）。

```text
// 经典 phi SSA（LLVM 风格）          // Block-Argument SSA（Matum ADR-0029 采纳）
then:                                 then:
    %v1 = const 1                         %v1 = const 1
    jmp merge                             jmp merge(%v1)
else:                                 else:
    %v2 = const 2                         %v2 = const 2
    jmp merge                             jmp merge(%v2)
merge:                                merge(%x: i32):
    %x = phi [then: %v1, else: %v2]       ret %x
    ret %x
```

所有决定最终机器码速度的核心手段——**寄存器分配、常量折叠/传播、DCE、CSE/GVN、轻量内联、LICM、`noalias` 与边界检查消除、指令选择**——在两者上完全通用，换用 `phi` 不会带来额外指令级性能收益。
2. **工程投入产出比差异显著**：
   - 在无 LLVM 依赖、且需维护 C11 + L2 自举双前端（I-05）的约束下，经典 `phi` 要求实现支配树、支配边界、`phi` 前驱校验与消解，bug 面与维护成本明显更高；
   - Block-Argument SSA 支持 `irgen` 单遍直出（I-03），结构校验退化为清晰的「目标块参数个数 == 边实参数量」契约（已于 TC-0241 验证，首次运行即捕获分支局部变量泄漏缺陷）；
   - 若未来确需对接只接受 `phi` 的外部后端（例如导出 LLVM IR），仅需编写单向百行级导出转换器，无需替换内部 IR。
3. **三条工程取舍边界**：
   - **单层精简 IR**：保持单一强类型、无平台方言（I-02）的 Block-Argument SSA（携带 `TypeId` 与 `volatile`/`atomic`/`noalias` 属性），避免过早叠加多层 IR 塔拖慢工程节奏；
   - **高性价比优化优先**：按 `S1b 切主路径 → S2 基础优化（常量折叠/DCE/轻量内联） → S3 线性扫描寄存器分配（最大单体收益）` 顺序推进，避免陷入激进研究级优化泥潭；
   - **先单端跑出硬数字再双端同步**：先在 C11 前端落地 SSA 优化遍与寄存器分配并实测性能/指令数/栈帧收益，再按节奏同步至 L2 自举前端，避免早期双倍返工。

### 8.3 复审触发条件

沿用 ADR-0029 触发条款：若实测发现块参数 lower 到 Win64 ABI 存在不可消除的性能或代码体积开销，重新复审 `phi` 方案。

## 9. 其他关键语言与架构选型速查（背景与示例）

本节补齐 `ADR-0032` 与 `ADR-0051`～`ADR-0057` 中经常被问到「为什么这么选、代码长什么样」的核心决策。

### 9.1 `#[cfg]` 条件编译（ADR-0056）

- **背景**：跨平台（Windows / Linux / macOS / x64-freestanding / 8086-rom）需要按目标剔除不适用代码。若用运行期 `if (is_windows)`，另一平台的系统调用或汇编指令仍会被编译报错；若引入 C 预处理器 `#ifdef`，则会把词法/宏替换复杂度拉进双前端。
- **选型**：封闭谓词集合 + 顶层声明/`use` 编译期静态剔除（未命中分支**不参与语义检查与代码生成**）。

```matum
#[cfg(target_os = "windows")]
use std::sys::windows;

#[cfg(target_os = "macos")]
use std::sys::macos;

#[cfg(freestanding)]
#[panic_handler]
unsafe function kernel_panic(msg: String): never {
    asm { cli; hlt; }
}
```

### 9.2 `panic` 与 `#[panic_handler]`（ADR-0051）

- **背景**：Rust 等通用语言支持 `panic = "unwind"`（栈展开），要求生成 `.eh_frame`/展开表并维护 Drop Flag，裸机/中断内核几乎从不使用。
- **选型**：Matum 只有不可恢复终止语义——hosted 默认向 stderr 打印 `panic: <msg>` 并以 `101` 退出；freestanding 强制要求用户提供 `#[panic_handler]`，**零展开表、零隐式栈展开**。

```matum
// freestanding 目标下若调用 panic("boom") 但未定义 #[panic_handler] -> compile_error
#[panic_handler]
unsafe function on_panic(msg: String): never {
    // 写入串口 / VGA 后由编译器追加终止兜底（如 ud2 / hlt）
}
```

### 9.3 ABI 边界与节区控制（ADR-0053）

- **背景**：OS 内核和引导器必须把特定函数/数据放进指定节区（如 `.multiboot`、`.text.boot`），并以约定链接名和调用约定（SysV / Win64）暴露给汇编或 C。
- **选型**：提供语言级 `#[section]`、`#[export_name]` 与 `extern "<abi>"`，避免把脆弱的符号重命名逻辑藏进构建脚本。

```matum
#[section(".text.boot")]
#[export_name("_start")]
function boot_entry(): void { ... }

extern "sysv64" function c_callback(a: i64, b: i64): i64;
```

### 9.4 interned `TypeId` 与 `TypeTable`（ADR-0057）

- **背景**：重构前双前端多处用结构体/递归字符串比较类型，既慢（`strcmp` + 拼接规范名）又容易在指针/泛型/函数指针组合下出现不一致；且难以集中挂载 `is_linear`、`sizeof`、`alignof` 等元数据。
- **选型**：引入全局 `TypeTable` 与整数句柄 `TypeId`（interned），**相同结构类型只存一份，类型相等比较退化为 `O(1)` 整数比较 `a == b`**。

```c
// 概念对比：
// 重构前：strcmp(type_name_a, type_name_b) == 0  // 递归拼接 + 字符串比对，元数据分散
// 重构后：tid_a == tid_b                        // O(1) 整数比较；TypeTable 集中存 is_linear / size / align
```

### 9.5 `std.sys` OS 原语抽象与 UTF-8 单一文本契约（ADR-0055）

- **背景**：自举编译器（L2）和标准库需要命令行、文件 I/O 与子进程执行。若把 `#ifdef _WIN32` / 平台 syscall 散落在编译器业务代码里，会违反 `I-12`（平台相关代码边界）。
- **选型**：统一收口至 `std.sys` 原语层（按 `windows`/`linux`/`macos` 分文件实现），文本契约全链路固定 **UTF-8**（Windows 窄/宽转换仅发生在 `std.sys` 边界内）。

### 9.6 `unsafe` 隔离舱（ADR-0032）

- **背景**：底层开发离不开裸指针、MMIO、原子操作和内联汇编，但绝不能让它们无声混入普通业务代码。
- **选型**：仅将**无法由编译器静态证明内存安全**的操作关进 `unsafe`（审计代码时只需 `grep unsafe` 即可定位全部风险面）：

```matum
unsafe {
    let p: pointer(u32) = cast(pointer(u32), 0xB8000);
    volatile_write(p, cast(u32, 0x0F41));           // MMIO
    atomic_store(p, cast(u32, 1), Ordering::Release); // 原子操作
    let x: u32 = dereference(p);                    // 裸指针解引用
    asm { cli; }                                    // 内联汇编
}
```

### 9.7 永不返回类型 `never`（ADR-0067 / TC-0285）

> 本节完整记录 2026-12-31 围绕 `NP-14` 永不返回类型的背景知识、跨语言对比、三项核心拍板（`Q1=B`、`Q2=A`、`Q3=A`）与最终取舍动机。

#### 1. 背景知识：`()`、`void`、`never` 有什么区别？

| 类型 | 含义 | 合法值个数 | 典型场景 |
| --- | --- | --- | --- |
| **`()`**（Unit 单元类型，`ADR-0066`） | “正常返回了，但没有携带数据” | **1 个值**（就是 `()`） | `Result((), Error)` 表示成功但无数据 |
| **`void`** | 函数返回位置的“无返回值”旧写法（`ADR-0066` 后等价于 `()`） | 1 个（仅用于返回位置） | `function print_hi(): void` |
| **`never`**（Bottom Type 底类型，`ADR-0067`） | **“永远不会正常返回”**（程序会死循环、停机、重启或 `panic`） | **0 个值**（没有任何值能造出来） | `panic(...)`、`halt()`、`#[panic_handler]` |

在类型理论中，`never` 是**底类型（Bottom Type）**：因为它不可能在运行期返回一个值，所以它可以**隐式兼容（coerce）任意目标类型 `T`**——程序运行到这里就已经停机/终止，永远不会真的需要那个 `T` 值。

**关键直觉：`never` 是类型，不是动作**。就像你不会在 `Ok` 分支写 `Ok(v) => i32`（而是写 `Ok(v) => v`，编译器知道 `v` 的类型是 `i32`），你也不能写 `Err(_) => never`，因为 CPU 运行到这里不知道该干什么——是停机崩溃（`panic`）？还是提前返回（`return -1`）？还是跳出循环（`break`）？因此程序员写的是**动作**（如 `panic("boom")`），编译器知道这个动作的类型是 `never`。

#### 2. 主流语言横向对比（含 Rust 的 `!` 三重重载）

| 语言 | 写法 | 是类型还是属性 | 特点与心智负担 |
| --- | --- | --- | --- |
| **TypeScript** | `function fail(msg: string): never` | 一等底类型 | 单词语义直白清晰，零符号重载，可放进联合/泛型类型 |
| **Zig** | `fn halt() noreturn` | 一等底类型 | 关键字直白（`noreturn`），`@panic` 与 `unreachable` 返回 `noreturn` |
| **Rust** | `fn die() -> !` | 一等底类型 | 符号简洁，但 `!` 在 Rust 中被**三重重载**（见下），阅读负担较重 |
| **C23 / C++11+** | `[[noreturn]] void halt(void);` / `_Noreturn` | **函数属性** | 明确直白，但**不是类型**：不能放进 `Result` 或函数指针签名，也不能参与通用 `match` 推导 |

**Rust 中 `!` 的三重重载示例**（三者含义完全无关）：

```rust
// 1. 逻辑非 / 按位取反运算符
let inverted = !flag;

// 2. 宏调用（print! / vec! / panic! 等，编译期展开代码）
println!("hello {}", name);
let xs = vec![1, 2, 3];

// 3. never 底类型（永不返回）
fn die(msg: &str) -> ! {
    panic!("{}", msg);
}
```

**TypeScript / Zig / C++ 对照示例**：

```ts
// TypeScript：语义清晰的 never 底类型
function fail(msg: string): never {
    throw new Error(msg);
}
```

```zig
// Zig：关键字 noreturn 底类型
fn halt() noreturn {
    while (true) {}
}
```

```cpp
// C++：[[noreturn]] 属性（不是类型，无法写 Result<int, noreturn>）
[[noreturn]] void halt() {
    for (;;) {}
}
```

#### 3. 备选方案对比

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：TypeScript 风格关键字底类型 **`never`**（`TYPE_NEVER = 25`） | 一眼看懂、不与逻辑非 `!` 混淆；保留完整类型能力（`match` 统一、`Result(T, never)`、`function(String): never`）；可直接拦截 `(): never` 意外返回；占用 `src/types.h` 已预留槽位 | 新增关键字 `never`（全仓已核实无任何标识符冲突） | **采纳** |
| **B**：Rust 风格符号 **`!`** | 不新增关键字 | 与逻辑非 `!` 重载（且易与 Rust 宏 `print!()` 混淆），阅读签名时心智负担较重 | 否决 |
| **C**：C++ 风格属性 **`#[noreturn]`**（保留 `: void`） | 类型系统零改动、无新关键字 | 不是一等类型，无法表达 `Result(T, never)` 与 `function(...): never`，`match`/`if-else` 仍需特判 | 否决 |
| **D**：标准库定义无变体空枚举 `enum Never {}` | 不占用 `TypeTable` 原语槽位 | 语言无“空枚举自动强制转换到任意 `T`”规则，无法统一 `match` 臂或表达内建 `panic` | 否决 |

#### 4. 三项关键决策（Q1 / Q2 / Q3）的取舍与动机

1. **Q1 = B：`#[panic_handler]` 立即要求返回 `: never`（而非兼容期同时接受 `: void`）**
   - **动机**：在裸机与 UEFI 内核中，`#[panic_handler]` 意外返回会跳向未知地址导致灾难性故障。既然已引入 `never`，直接收紧为 `: never` 可以保持语义单一、消除“`: void` 也能当永不返回处理器”的双口径历史包袱。本仓存量测试（`tests/panic/`、`tests/utf8_types/test_str_freestanding.mtm`、`tests/x64_os/kernel/kernel.mtm`）已同步迁移（跨仓 `atalanta` 升级时需同步将 `: void` 改为 `: never`）。
2. **Q2 = A：`return` / `break` / `continue` 保持纯语句（不在 S1 放开 `Err(_) => return -1`）**
   - **动机**：在 `let port: i32 = match r { Ok(v) => v, Err(_) => return -1 };` 这类写法中，虽然从类型论角度看 `return -1` 确实不会给 `port` 产出值（隐式类型为 `never`），但对习惯 C/Go/Java/TS 语句式风格的开发者而言，“明明写了 `return -1`，怎么说是 `never`？”反而会带来额外的理解与心智负担。Matum 已经支持 `?` 错误传播和 `match` 语句，不需要在 S1 强行把控制流语句表达式化；且该决策**单向可逆**——将来确有刚需时可再独立开切片放开。
3. **Q3 = A：禁止普通 `struct` 字段直接声明 `f: never`（仅允许 `(): never`、`function(...): never` 与 `Result(T, never)` 等泛型实参）**
   - **动机**：普通 `struct Bad { x: i32; y: never; }` 永远不可能被构造出任何实例，放开只会制造没有实用价值的怪类型；而在 `Result(T, never)` 中，`Ok(v)` 依然可以合法构造，类型签名明确表达“该操作永不失败”。

#### 5. 完整的 Matum 正 / 反代码示例

**正例**：

```matum
import "core";

// 1. 声明返回 never 的函数：调用 panic、调用其他 never 函数或无 break 的死循环
function die(msg: String): never {
    panic(msg);
}

function halt_forever(): never {
    while (1) {
    }
}

function die_wrap(msg: String): never {
    die(msg);
}

// 2. #[panic_handler] 必须返回 never（Q1=B）
#[panic_handler]
unsafe function on_panic(msg: String): never {
    // 打印错误信息到串口/屏幕...
    halt_forever();
}

// 3. 在 if/else 中统一发散分支与值类型
function pick(ok: bool): i32 {
    if (ok) {
        return 42;
    } else {
        die_wrap("fail");
    }
}

// 4. 在 match 中调用 panic，与 i32 臂自动统一
function unwrap_or_panic(r: Result(i32, i32)): i32 {
    return match r {
        Ok(v) => v,
        Err(_) => panic("boom"),
    };
}

// 5. 表达“永不失败”的 Result(i32, never)
function always_ok(): Result(i32, never) {
    return Result::Ok(42);
}

// 6. never 是零大小底类型：size_of(never) == 0, align_of(never) == 1
function check_size(): usize {
    return size_of(never);
}
```

**反例（全部在编译期拒绝）**：

```matum
// 反例 1：声明返回 never 的函数包含显式 return
// error: function returning 'never' must not return
function bad_ret(): never {
    return;
}

// 反例 2：非发散值（如 i32）不能转为 never
// error: function returning 'never' must not return
function bad_coerce(): never {
    return 1;
}

// 反例 3：声明返回 never 的函数可能正常落出函数体末尾
// error: function returning 'never' may return
function bad_fallthrough(flag: bool): never {
    if (flag) {
        panic("stop");
    }
}

// 反例 4：禁止普通 struct 字段直接声明为 never（Q3=A）
// error: struct field cannot have type 'never'
struct Bad {
    x: i32;
    y: never;
}

// 反例 5：#[panic_handler] 不再接受 : void（Q1=B）
// error: '#[panic_handler]' function must take exactly one String parameter and return never
#[panic_handler]
unsafe function old_handler(msg: String): void {
}

// 反例 6：不能直接把 never 当成运行期动作来写
// 必须写具体动作（如 panic("...")），由编译器推导其类型为 never
// 错误写法：Err(_) => never

// 反例 7（Q2=A）：S1 不把 return / break / continue 作为 match 臂值表达式
// 如需提前返回，使用 ? 错误传播或显式 if/match 语句
// 暂不支持：let port: i32 = match r { Ok(v) => v, Err(_) => return -1 };
```

### 9.8 原生非标签 `union` 类型（ADR-0068 / TC-0286）

#### 1. 背景与问题

在系统编程、OS 内核、UEFI 固件、网络/文件协议解析与 C ABI 互操作中，经常需要**多字段共享同一段内存、从偏移 `0` 开始重叠、且没有任何额外判别位**的类型：

- 既有的带负载 `enum`（[ADR-0037](../adr/0037-result-s1-payload-enum.md)）为了支持安全的 `match` 穷尽性检查，强制在偏移 `0` 放置 **4 字节 `i32` 判别位**，负载区从 `align_up(4, P_align)` 开始，因此无法零开销映射 C `union`（如 `tests/freestanding/test_linux.py` 中的 `union { int64_t number; double ratio; }`）或硬件寄存器多视图。
- 没有原生 `union` 时，开发者只能用 `u8[N]` 字节数组加 `cast(pointer(T), ...)` 手动管理大小、对齐与偏移，代码冗长且极易发生未对齐访问或尺寸算错。
- 全仓核实无任何 `union` 关键字或标识符冲突（仅 `enum` 负载区注释/局部变量及 C 测试夹具字符串中出现）。

#### 2. 主流系统语言横向对比

| 语言 | 声明写法 | 写字段 | 读字段 | 含资源/非 POD 类型 | 泛型支持 |
| --- | --- | --- | --- | --- | --- |
| **C（C11/C23）** | `union U { uint32_t i; float f; };` | 安全（无 `unsafe` 概念） | 安全（无静态防错，type punning 易踩 UB） | 无析构器 | 无 |
| **C++** | `union U { int i; std::string s; };` | 安全（非平凡类型需手动构造） | 安全（无静态防错） | 需手动调用析构/placement new，极易漏销毁 | 支持模板 `template<typename T> union U` |
| **Rust** | `union U { i: u32, f: f32 }` | **安全**（`u.i = 1;`） | **`unsafe`**（`unsafe { u.i }`） | 默认禁止带 `Drop` 类型（须包 `ManuallyDrop<T>`） | 支持 `union U<T>` |
| **Zig** | `extern union { i: u32, f: f32 }` | 安全 | 安全（Debug 模式部分安全检查，Release 无检查） | 仅允许布局确定的值类型 | 支持通过 `comptime` 函数返回 `union` |
| **Matum（采纳）** | `union U { i: u32; f: f32; }` | **安全**（Q1=A，写任意字段即初始化） | **`unsafe`**（编译器拦截安全读） | 禁止 `linear`、非逃逸引用/视图、`never` 与 `String`（Q2=B） | 支持 `type U(T) = union { ... };`（Q3=B） |

对比直观代码：

```c
// C：读写均无安全边界标记，把整数误当指针读也不会有编译期提示
union Reg { uint64_t raw; uint8_t *ptr; };
union Reg r;
r.raw = 0x1234;
uint8_t x = *r.ptr; // 编译期零警告，运行期直接崩
```

```rust
// Rust：写字段安全，仅读字段需要 unsafe；禁止裸含 Drop 类型
union IntOrFloat { i: u32, f: f32 }
let mut u = IntOrFloat { i: 0 };
u.i = 0x3F800000;              // 安全：仅覆盖字节
let val = unsafe { u.f };      // unsafe：程序员承诺类型解释正确
```

#### 3. 备选方案对比

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：独立关键字 `union Name { f: T; ... }`（复用 `StructDef` / `AST_STRUCT_DECL` 管线并标记 `is_union` / `EF_UNION()`） | 语义清晰直白，符合 C/C++/Rust/Zig 直觉；所有字段偏移固定为 `0`，复用现有结构体符号表、值拷贝、传参/返回/sret、布局属性与泛型单态化代码，双前端改动集中可控 | 新增关键字 `union`（已核实无冲突）；需在字段读取、初始化分析与类型检查处显式区分 `is_union` | **采纳** |
| **B**：属性形式 `#[union] struct Name { ... }` | 不新增关键字 | 语义与普通 `struct` 本质不同（字段重叠且读字段必须 `unsafe`），外观伪装成普通 `struct` 容易误导读者 | 否决 |
| **C**：无判别位枚举 `#[untagged] enum` | 复用 `enum` 语法 | `enum` 的核心契约是判别位 + `match` 穷尽性检查；无标签枚举既不能做 `match`，又易与带负载 `enum` 混淆 | 否决 |
| **D**：纯库方案（`u8[N]` + 裸指针强制转换） | 无需改编译器 | 无类型安全、无自动对齐与尺寸推导、代码冗长且易错 | 否决 |

#### 4. 三大关键决策（Q1 / Q2 / Q3）的背景、对比与动机

##### 决策 Q1：`union` 字段写入（`u.f = v;`）是否要求 `unsafe`？（拍板 **Q1 = A**）

- **背景**：非标签 `union` 不记录“当前存的是哪个字段”，因此：
  - **读字段**一定会产生内存解释风险（例如刚写入 `u.f: f32 = 1.0`，紧接着读 `u.ptr: pointer(u8)`，会得到野指针），所以读字段必须 `unsafe` 没有争议。
  - **写字段**只是把一段新字节覆盖进去。在 Matum 中，由于已经禁止了 `linear` 资源与引用视图进入 `union`，覆盖旧字节**不会**跳过资源销毁，也不会破坏借用/内存安全；只有后续“读”的时候才可能读错类型。
- **代码对比**：

```matum
union IntOrFloat {
    i: u32;
    f: f32;
}

function example(): u32 {
    let u: IntOrFloat;

    // ─── Q1 = A（Rust 口径，采纳）───
    // 写字段安全，只有读字段需要 unsafe：
    u.i = 0x3F800000;
    unsafe {
        return u.i;
    }

    // ─── Q1 = B（更严格，未采纳）───
    // 写字段也必须放进 unsafe：
    // unsafe {
    //     u.i = 0x3F800000;
    //     return u.i;
    // }
}
```

- **最终动机**：**Q1 = A** 与 Rust 标准语义一致；初始化与覆盖写不需要套 `unsafe`，代码更清爽，而真正的风险点（解释读）被 `unsafe` 显式标出。同时在确定性初始化分析（`check_definite_init`）中，对 `union` 写入**任意一个字段**即视作整个 `union` 已初始化（`DI_INIT`）。

##### 决策 Q2：`union` 字段允许的类型范围与 `String` 历史包袱（拍板 **Q2 = B**）

- **背景与全量类型核查**：在敲定允许范围时，逐一核查了 `src/ast.h`、`src/types.h` 全部 26 个内建原语类型以及 `src/lib/` 中全部调用 `malloc`/`realloc`/`free` 的库类型，结论非常明确：

  1. **语言内建类型层里，只有 `String` 这一个异类**：

  | 分类 | 类型 | 有无隐式堆 / 销毁问题 | 能否进 `union` |
  | --- | --- | --- | --- |
  | 纯标量 / 值类型 | `bool`, `i8..i128`, `u8..u128`, `f32`, `f64`, `usize`, `isize`, `int`, `char`, `byte`, `rune` | 无 | 可以 |
  | 原始指针 / 函数指针 | `pointer(T)`, `pointer(immut T)`, `function(...): R` | 无 | 可以 |
  | 零大小单元 | `()` | 无 | 可以 |
  | **内建拥有型（历史包袱）** | **`String`** | **有**：唯一会隐式调全局 `realloc` 的内建类型，且无 `linear`/Drop 追踪 | **Q2 唯一争议点（已禁）** |
  | 已有规则禁止的类型 | `never`（不可构造，ADR-0067）、`ref(T)` / `mut ref(T)`（非逃逸，ADR-0060 B1）、`void`（非值类型） | 已有明确禁令 | 禁止 |

  2. **标准库（`src/lib/`）里的非 `linear` 堆容器性质不同**：
     - `src/lib/buffer.mtm`：`ByteBuffer`、`StrBuf`、`Vec`、`CString`
     - `src/lib/alloc.mtm`：`ArenaState`、`Arena`、`IndexArena`、`VecCore`（注：`LinearArena` 已标 `linear struct`）
     - `src/lib/core.mtm`：`Slice(T)` / `Str`（ADR-0060 M3c 已纳入 B1 非逃逸禁令）
     - 它们只是普通的 `struct`/`class`（字段为 `pointer(byte)` / `usize`），不是语言内建类型。未来只要给它们加上 `linear` 标记，就会**自动**被 `union` 的「禁 `linear`」规则拦截，不需要在编译器里硬编码任何库类型名。

- **关于「无隐式堆下，现有 `String` 设计是否合理」的评估**：
  - 历史上 `String`（[ADR-0008](../adr/0008-string-fat-pointer.md)）是内建 `{ptr, len}` 胖指针，字面量默认是 `String`，拼接/扩容隐式 `call realloc`——这与 Matum「无隐式堆、显式分配器」的系统语言理念确实存在张力，属于历史过渡态。
  - [ADR-0065](../adr/0065-zero-heap-str-and-rune.md)（`TC-0278`/`0279`）已经拆分出零堆、不可变 UTF-8 视图 `str`（`x64-freestanding` 下字面量直接落 `.rdata`、零 `malloc`/`realloc`/`free` 引用）。
  - 拥有型可增长字符串未来应迁入 `alloc` 层并显式带分配器，并**计划移除内建 `String`**。
- **代码对比**：

```matum
// ✅ 两种方案都允许（标量、指针、POD struct、定长数组、非 linear enum）：
union Reg64 {
    raw: u64;
    lo: u32;
    b: u8;
}

// ─── 争议用例：含 String 的 union ───
// Q2 = B（采纳）：直接编译期报错 `union field 'text' cannot have type 'String'`
union Value {
    num: u64;
    text: String; // 16 字节 { ptr, len }，历史内建隐式堆拥有型
}
```

- **最终动机与零残留核实**：选择 **Q2 = B（禁止 `String` 进 `union`）**，既符合「非拥有 POD 才能按位重叠」的直觉，也为下一步删除内建 `String` 避免产生任何遗留 `union` 包袱。且全仓为此新增的判断**只有 2 处单行代码**（C11 `src/ir/irgen.c` 的 `ir_type_contains_string` 与 L2 `compiler/src/codegen_x64.mtm` 的 `node_is_string_type` 检查，外加 2 条负例）；未来删除 `TYPE_STRING` / `TY_STRING()` 时，编译器会直接报错指出这两行，顺手删除即可，**不会留下隐蔽冗余**。

##### 决策 Q3：S1 是否同步支持泛型 `union`？（拍板 **Q3 = B**）

- **背景与泛型 `union` 的实际用途**：
  非标签 `union` 最常见的场景是具体定型的硬件寄存器/协议头/C ABI 结构，但底层库与分配器作者在以下 3 类场景中确实需要泛型 `union`：

  1. **内存池空闲链表节点（零额外开销 Free-list）**：对象槽位空闲时复用同一块内存存放链表指针，已分配时存用户对象 `T`，省去额外的指针字段开销：
     ```matum
     type PoolSlot(T) = union {
         value: T;                        // 已分配时使用
         next_free: pointer(PoolSlot(T)); // 空闲时复用同一块内存
     };
     ```
  2. **自定义紧凑标签的变体（1 字节 tag 或低位指针压缩）**：Matum 的 `enum` 判别位固定占 4 字节 `i32`；如果需要极致紧凑的 1 字节 tag，只能自行组合 `struct { tag: u8; data: Payload(T); }`。
  3. **底层未初始化槽位 `MaybeUninit(T)`**：Rust 标准库就是用 `pub union MaybeUninit<T> { uninit: (), value: ManuallyDrop<T> }` 实现的（Matum 已有专门的 `core::MaybeUninit(T)`，见 [ADR-0061](../adr/0061-maybe-uninit-and-init-tightening.md)）。

- **最终动机**：虽然实际使用频率不如具体 `union`，但因 Matum 双前端的 `union` 复用 `AST_STRUCT_DECL` / `StructDef`，且 L2 的 `mono_inst_struct` 本身就会完整克隆 `inp.flags = tflags`（自动继承 `EF_UNION()`），C11 的 `ast_clone_subst` 也只需多拷贝 `is_union`、`struct_layout`、`explicit_align` 与 `is_must_use`——**一步到位支持泛型 `union`（Q3 = B）增量成本极低**，同时在 `check_union_decls`（C11 遍历 `struct_registry_count/at`）与 `register_struct`（L2）中统一兜底检查泛型实例（例如 `Slot(String)` 同样被拒绝）。注：`match` 本身不适用于无标签 `union`，两种方案均不支持。

#### 5. 完整的 Matum 正 / 反代码示例

**正例**：

```matum
// 1. 基本重叠布局：所有字段偏移恒为 0；写字段安全，读字段须在 unsafe 内
union IntOrFloat {
    i: u32;
    f: f32;
}

function basic_demo(): void {
    let u: IntOrFloat;
    u.i = 42;
    let v: u32 = 0;
    unsafe {
        v = u.i;
    }
    // size_of(IntOrFloat) == 4, align_of(IntOrFloat) == 4
    // offset_of(IntOrFloat, i) == 0, offset_of(IntOrFloat, f) == 0
    println(v);
}

// 2. 布局属性：#[packed] 与 #[align(16)]
union Reg64 {
    raw: u64;
    lo: u32;
    b: u8;
}

#[packed]
union PackedU {
    a: u32;
    b: u16;
}
// size_of(PackedU) == 4, align_of(PackedU) == 1

#[align(16)]
union AlignedU {
    a: u32;
    b: u64;
}
// size_of(AlignedU) == 16, align_of(AlignedU) == 16

// 3. 按值传参：写任意字段即视作整个 union 已初始化
function read_lo(r: Reg64): u32 {
    unsafe {
        return r.lo;
    }
}

// 4. 泛型 union（Q3=B）
type PoolSlot(T) = union {
    value: T;
    raw: u64;
};

function generic_demo(): void {
    let s: PoolSlot(i32);
    s.raw = 0;
    s.value = 99;
    let out: i32 = 0;
    unsafe {
        out = s.value;
    }
    // size_of(PoolSlot(i32)) == 8
    println(out);
}
```

**反例（全部在编译期拒绝）**：

```matum
union RawBits {
    a: u32;
    b: f32;
}

// 反例 1（Q1=A）：安全代码中读取 union 字段
// error: reading union field 'a' requires an unsafe block or function
function bad_read(u: RawBits): u32 {
    return u.a;
}

// 反例 2：空 union
// error: union 'Empty' must have at least one field
union Empty {
}

// 反例 3（Q2=B）：禁止 String 字段
// error: union field 's' cannot have type 'String'
union BadStr {
    n: i32;
    s: String;
}

// 反例 4：禁止 linear 资源字段
// error: union field 'h' cannot have linear type
linear struct Handle { fd: i32; }
union BadLin {
    h: Handle;
    raw: i32;
}

// 反例 5：禁止 never 字段（ADR-0067 Q3=A）
// error: union field 'n' cannot have type 'never'
union BadNever {
    x: i32;
    n: never;
}

// 反例 6：禁止非逃逸引用/视图字段（ADR-0060 B1）
// error: union field 'r' cannot have reference type
union BadRef {
    r: ref(i32);
    raw: usize;
}

// 反例 7（Q2=B + Q3=B）：泛型实例化后同样拦截非法字段类型
// error: union field 'val' cannot have type 'String'
type Slot(T) = union {
    val: T;
    raw: u64;
};
function bad_generic(): void {
    let s: Slot(String);
}
```

### 9.9 `Range(T)` / `RangeInclusive(T)` 范围类型与范围运算符技术选型（ADR-0069 / TC-0287）

#### 背景知识：为什么现在要做 `Range(T)`？

1. **`NP-14` 语言完整度收官**：在 [ADR-0056](../adr/0056-cfg-conditional-compilation.md)（`#[cfg]`）、[ADR-0066](../adr/0066-unit-and-tuple-types.md)（单元 `()` 与多元组 `(A, B, ...)`）、[ADR-0067](../adr/0067-never-type.md)（`never`）与 [ADR-0068](../adr/0068-untagged-union-type.md)（原生非标签 `union`）全部双前端落地后，`NP-14` 仅剩最后一项 `Range(T)`。
2. **缺少标准、零堆的区间表示**：[core.mtm](../../src/lib/core.mtm) 已有 `Result(T, E)`、`Option(T)`、`Slice(T)`、`RawSlice(T)` 与 `MaybeUninit(T)`，但此前没有标准类型表达 `[start, end)` 或 `[start, end]` 区间。系统/底层代码（页帧范围、内存区间、数组下标片段、循环边界）只能散传 `start: usize, end: usize` 两个参数，或各模块自行定义 `Span` / `Interval`。
3. **为后续 `for i in 0..n` 和 `slice[a..b]` 铺好底座**：实施前 Matum 既没有 `for`/`in` 保留字，词法层也只识别单个 `.`（不识别 `..` 或 `..=`）。提前冻结 `Range(T)` / `RangeInclusive(T)` 布局与 `..` / `..=` 运算符语义后，后续接入 `for` 循环或切片范围下标时可直接复用，无需二次修改语法或数据结构。
4. **为何不同步引入 `for i in 0..n`**：`for ... in` 涉及新增两个关键字（`for` / `in`）、循环降级、`break`/`continue`、`defer`/`errdefer` 与确定性初始化检查的联动，范围远超 `NP-14` 的类型项。将其拆分为后续独立 ADR 可显著控制变更风险。
5. **词法消歧基础事实**：核实 C11（`src/lexer.c`）与 L2（`compiler/src/lexer.mtm`）扫描整数后的 `.` 时，均要求向前看 1 个字符为数字 `0-9` 才进入浮点字面量分支；因此 `0..5`、`0..=255` 天然不会被误吞作浮点小数点 `0.`，与 `1.5` 和 `a.b` 互不冲突。
6. **无现有标识符冲突**：全仓排查未发现语言级 `Range` 类型或关键字冲突（仅 `src/semver.c`、`src/depspec.c`、`src/resolve.c` 的 C 结构体字段与诊断文本中出现 `range`）。

#### 跨语言对比

| 语言 | 半开区间 | 闭区间 | 底层表示与开销 | 端点类型规则 | 边界/方法设计 |
| --- | --- | --- | --- | --- | --- |
| **Rust** | `a..b`（`Range<T>`） | `a..=b`（`RangeInclusive<T>`） | `struct { start: T, end: T }`（闭区间另含 `exhausted: bool` 供 `Iterator::next` 使用）；零堆 | 同型 `T`，整数可按上下文推断 | `r.contains(&x)`、`r.is_empty()`（实现 `RangeBounds<T>` / `Iterator`）；空区间 `5..2` 合法不 panic |
| **C** | 无原生语法 | 无原生语法 | 开发者手写 `struct { size_t start, end; }` 或散传双参数 | 自行约定 | 无标准 API，易出现开/闭边界 off-by-one 错误 |
| **C++20** | `std::views::iota(a, b)` | 无直接语法糖 | 轻量视图对象，依赖模板库与迭代器协议 | 同型或可比较整数 | 语义表达强，但库模板开销与复杂度高 |
| **Zig** | `0..n`（仅限 `for`/切片语法位置，非一等值） | 无通用闭区间值 | 语法级专用，不可直接作为普通变量/函数参数传递 | 取决于 `for`/切片上下文 | 不支持独立构造 `let r = 0..5;` 作为值传递 |
| **Go** | `for i := range n`（Go 1.22+） | 无闭区间 | 仅循环语法糖，不是一等类型值 | 整数 | 无法将范围存进结构体字段或作为返回值 |
| **Python** | `range(a, b)` | 无直接语法 | 运行期不可变对象 `range`（支持 `step`、懒求值、`in`） | 动态整数（任意精度） | 高层脚本语言设计，不适合零开销裸机系统层 |
| **Swift** | `a..<b`（`Range<T>`） | `a...b`（`ClosedRange<T>`） | 值类型泛型结构体；零堆 | 遵守 `Comparable` | 提供 `contains`、`isEmpty`、`lowerBound`/`upperBound` |
| **Matum（采纳）** | `a..b`（`core::Range(T)`） | `a..=b`（`core::RangeInclusive(T)`） | `core.mtm` 泛型 POD `struct { start: T; end: T; }`；零堆、零新 IR 指令、无 `exhausted` 隐式字节 | 整数标量且非 `bool`；同型（单侧无后缀字面量随另一侧推断，双侧无后缀字面量可随期望类型推断） | 空区间 `5..2` 合法不 panic；最小内核（Q3=B），方法留待 `impl`/关联方法 ADR 落地后以 `Range::contains` 等形态补齐 |

> **关键设计差异（为何 Matum 的 `RangeInclusive(T)` 不带 Rust 的 `exhausted: bool`）**：Rust 的 `RangeInclusive<T>` 多一个 `exhausted: bool` 是因为 `Iterator::next()` 必须在原地修改范围并区分“尚未产出 `end`”与“已经产出 `end` 到达终点”。当前 Matum 尚未引入 `Iterator` trait，范围是纯粹的值对象 `struct { start: T; end: T; }`——`size_of(RangeInclusive(i32)) == 8`、`size_of(RangeInclusive(u8)) == 2`，与手写双字段结构体逐字节等价。

#### 三项核心拍板（Q1=A, Q2=A, Q3=B）与最终选择动机

| 编号 | 议题 | 选项对比 | 最终拍板与动机 |
| --- | --- | --- | --- |
| **Q1** | 是否同时包含闭区间 `RangeInclusive(T)` 与 `..=` | **A**：同时支持 `Range(T)`/`..` 与 `RangeInclusive(T)`/`..=`；<br>**B**：仅半开 `Range(T)`/`..` | **采纳 A**：半开区间适合数组下标/字节长度（`0..len`），但无法安全表达包含整数最大值的区间（例如 `u8` 全部取值：写 `0..256` 会直接溢出 `u8`，而 `0..=255` 精确且零溢出）。双前端额外成本仅为一个同构结构体与一个 `..=` token，一次到位。 |
| **Q2** | 是否支持 `a..b` 与 `a..=b` 运算符语法糖 | **A**：双前端同步支持 `..`/`..=`，在前端直接降级为泛型结构体构造（零新 IR 指令）；<br>**B**：仅在 `core.mtm` 定义结构体，不加运算符 | **采纳 A**：若只加结构体，每次都必须写 `Range(i32) { start: 0, end: 5 }`（甚至因 Matum 无结构体字面量而需先声明再逐字段赋值），冗长且后续 `for`/`slice` 仍要补 `..` token。采用独立轻量 AST 节点 `AST_RANGE`（而非在 parser 盲拼 `AST_STRUCT_LIT`），可在 `irgen`/`codegen_x64` 阶段利用静态类型环境完成单侧字面量推断、期望类型定型与精确报错。 |
| **Q3** | 是否顺带在 `core.mtm` 提供自由辅助函数（如 `range_contains`） | **A**：同步在 `core.mtm` 添加 `range_contains` / `range_is_empty`；<br>**B**：最小内核，仅落地类型与构造语法，方法/迭代/切片下标留待后续独立 ADR | **采纳 B**：当前 Matum 的 `impl` 语法仅支持标记实现 `impl Trait for Type;`（[ADR-0062](../adr/0062-nonblocking-allocator-arena-and-new-delete.md)），尚不支持泛型结构体上的外部 `impl` 块或 `Range::contains(r, x)` 关联函数调用。若现在提前引入 `range_contains(r, x)` 自由函数，会把临时命名锁死在 `core` 公共 API 中形成历史包袱；保持最小内核后，将来一旦落地 `impl`/关联方法能力，即可按 [ADR-0017](../adr/0017-namespace-and-member-separators.md) 的 `::`/`.` 口径自然设计为 **`Range::contains(r, x)`** 或 **`r.contains(x)`**，零迁移成本。 |

#### 架构决策与被否决方案

- **采纳方案 A（`core.mtm` 泛型结构体 + `AST_RANGE` 前端降级）**：
  - 在 `src/lib/core.mtm` 定义 `type Range(T) = struct { start: T; end: T; };` 与 `type RangeInclusive(T) = struct { start: T; end: T; };`。
  - 词法新增 `TOK_DOTDOT` / `TOK_DOTDOTEQ`（L2 `TK_DOTDOT()` / `TK_DOTDOTEQ()`）。
  - 解析器在 `parse_expr` 最外层（`parse_or` 之上）新增非结合 `parse_range()`，确保 `1 + 1..2 * 4` 解析为 `(1 + 1)..(2 * 4)`，并拒绝链式 `0..5..10`。
  - 语义阶段校验两端点均为整数标量且**显式排除 `TYPE_BOOL`**（实现中实测发现 C11 `type_is_integer(TYPE_BOOL)` 返回 `1`，已在 `range_resolve_cx` 中显式拦截），复用既有泛型单态化机制（C11 `generic_struct_instantiate`、L2 `mono_inst_struct`）并写入栈槽返回地址。
- **否决方案 B（仅加结构体不加运算符）**：易用性不足，后续 `for`/`slice` 仍要二次改词法/语法。
- **否决方案 C（编译器内置不透明 `Range` 类型）**：参考 `Option`/`Result`/`MaybeUninit` 的演进方向，能用 `core.mtm` 泛型结构体表达的类型不再做成硬编码内置类型，避免给双前端增加历史负担（类似旧内建 `String`）。
- **否决方案 D（同步引入 `for i in 0..n`）**：范围过大，拆开交付。
- **否决新增专用 `IR_RANGE` 指令**：范围本质上就是两个同型标量字段的结构体，复用现有聚合槽位与字段写入指令，保持 `src/ir/` 极简。

#### 详尽正 / 反代码示例

**正例 1：半开区间 `Range(T)`、`..` 语法、空区间与函数按值传参**

```matum
import "core";

function sum_range(r: Range(i32)): i32 {
    let acc: i32 = 0;
    let i: i32 = r.start;
    while (i < r.end) {
        acc = acc + i;
        i = i + 1;
    }
    return acc;
}

function main(): i32 {
    let r: Range(i32) = 0..5;       // 半开 [0, 5) -> 0, 1, 2, 3, 4
    let empty: Range(i32) = 5..2;   // 合法空区间（start >= end，不 panic）
    let lit: Range(i32);            // 传统逐字段构造同样完全兼容
    lit.start = 3;
    lit.end = 7;

    println(size_of(Range(i32)));   // 8
    println(sum_range(r));          // 10
    println(sum_range(empty));      // 0
    println(lit.start);             // 3
    println(lit.end);               // 7
    return 0;
}
```

**正例 2：闭区间 `RangeInclusive(T)`、`..=` 语法与避免 `u8` 溢出**

```matum
import "core";

function sum_inclusive(r: RangeInclusive(i32)): i32 {
    let acc: i32 = 0;
    let i: i32 = r.start;
    while (i <= r.end) {
        acc = acc + i;
        i = i + 1;
    }
    return acc;
}

function main(): i32 {
    let r: RangeInclusive(i32) = 1..=5;       // 闭区间 [1, 5] -> 1+2+3+4+5 = 15
    let u8_all: RangeInclusive(u8) = 0..=255; // 覆盖全部 u8，避免半开 0..256 溢出

    println(size_of(RangeInclusive(i32)));    // 8
    println(sum_inclusive(r));                // 15
    println(cast(i32, u8_all.start));         // 0
    println(cast(i32, u8_all.end));           // 255
    return 0;
}
```

**正例 3：单侧字面量推断、运算符优先级与词法消歧（浮点共存）**

```matum
import "core";

function main(): i32 {
    let n: usize = 10;
    let sr: Range(usize) = 2..n;          // 左端无后缀字面量 2 随右端 n 推断为 usize
    let pr: Range(i32) = 1 + 1..2 * 4;    // 优先级低于 + - * /，解析为 (1 + 1)..(2 * 4)
    let fv: f64 = 1.5;                    // 浮点小数点与 .. 词法互不干扰

    println(cast(i32, sr.start));         // 2
    println(cast(i32, sr.end));           // 10
    println(pr.start);                    // 2
    println(pr.end);                      // 8
    println(size_of(Range(usize)));       // 16
    println(cast(i32, fv));               // 1
    return 0;
}
```

**反例（全部在编译期拒绝）**

```matum
import "core";

// 反例 1：端点类型不匹配
// error: range endpoints must have matching types
function bad_mismatch(): i32 {
    let x: i32 = 1;
    let y: i64 = 10;
    let r: Range(i32) = x..y;
    return 0;
}

// 反例 2：浮点非整数端点
// error: range endpoints must be integer types
function bad_float(): i32 {
    let r: Range(i32) = 1.0..2.0;
    return 0;
}

// 反例 3：bool 端点（显式排除 TYPE_BOOL，避免被 type_is_integer 误放行）
// error: range endpoints must be integer types
function bad_bool(): i32 {
    let a: bool = (1 == 1);
    let b: bool = (2 == 2);
    let r: Range(i32) = a..b;
    return 0;
}

// 反例 4：链式范围不允许
// error: chained range expressions are not allowed
function bad_chained(): i32 {
    let r: Range(i32) = 0..5..10;
    return 0;
}
```

**未来演进示意图（非当前已实现语法，解释 Q3=B 的动机）**：

```matum
// 未来落地 impl / 关联方法后（需另开 ADR）：
//   关联函数写法（符合 ADR-0017 `::` 限定作用域）
//     Range::contains(r, 3)     // true
//     Range::is_empty(r)        // false
//   或方法写法（符合 ADR-0017 `.` 访问成员）
//     r.contains(3)             // true
//     r.is_empty()              // false
//   以及配套 for 循环与切片范围下标（另开 ADR）：
//     for i in 0..5 { ... }
//     let sub: Slice(i32) = arr[1..4];
```

#### 实施副作用与边界加固记录

- `tests/modules/test.py` 中 `modules/test_invalid_module_name`（输入 `namespace invalid..name;`）原断言 `"error: expected ;, got '.'"`。因新增合法词法 token `'..'`，C11 现在报 `"error: expected ;, got '..'"`；同时发现 L2 `compiler/src/parser.mtm` 原先只拦截 `TK_DOT()` 而在遇到 `TK_DOTDOT()` 时静默放过（`exit=0`）。本次同步补齐 L2 `namespace` 对 `TK_DOTDOT()` / `TK_DOTDOTEQ()` 的拒绝并报 `"expected ;, got '..'"`，双前端行为完全一致，测试用例断言按 `AGENTS.md` §5 逐字对齐。
- 实施验证（提交 `b3ac5a4`）：`python tools/verify.py --bootstrap` 退出码 `0`（L2 13 模块固定点 `SHA256: 9E367DEA56B93322EE2E83D2F95BA396C5DA0D8105D4BEAC514D80EA6D64F4A7`，C11 60 套件 `1115/1115`，L2 60 套件 `872/872`）。

```

### 4.10 零堆动态 Trait 对象（`dynamic(Trait)`）与文本类型（`str` / `String` / `CStr`）综合选型（CM-15 / ADR-0077）

#### 1. 背景与问题

Matum 已在 `ADR-0035` / `ADR-0062` 中落地了**静态单态化 `trait`**（编译期按类型参数 `W: Writer` 生成独立副本，零运行期开销），但静态泛型存在一个根本局限：**无法把不同具体类型放进同一个数组、同一个变量、或运行时才决定的返回值里**。

这对正在模块化的 `atalanta` 内核（`kernel.mtm` 已超 7,200 行）是直接瓶颈——VFS 文件句柄、块设备（`AtaDisk` / `AhciDisk` / `RamDisk`）、控制台（`SerialWriter` / `VgaWriter`）、IPC 与驱动注册表都需要在**无堆（`--target=x64-freestanding --no-runtime`）**前提下实现异构运行时分发。

与此同时，在设计 `dynamic(Writer)` 这类标准 trait 接口时，直接撞上了 `String` 体系的既有分层与历史现状：

1. **`str` 是永久核心类型，并非临时中间产物**：
   - 真正属于「临时过渡」的，是 `ADR-0008` 保留的旧规则（hosted 模式下无标注 `"..."` 默认产出带堆 `realloc` 的 `String`）以及重复库结构体 `core.memory::Str`。
   - 最终形态由 3 个正交角色组成（缺一不可）：
     - **`str`**（永久主角，原生 `TYPE_STR = 22`）：零堆、不可变、借用 UTF-8 切片 `{ ptr: pointer(immut u8), len: usize }`（16B）。字面量、函数参数、`Writer`/`Logger` 等 trait 接口默认都用它。
     - **`String`**（归 `alloc` 层，可选）：拥有型、可扩容的 UTF-8 缓冲。只在需要动态拼接、长期持有文本时显式构造，需要分配器。
     - **`CStr`**（永久边界）：NUL 结尾的 C/ABI 指针视图（8B）。只在 `extern` / BIOS / C 库互操作边界使用。
2. **命名风格取舍（保持 Rust 式：`str` / `String` / `CStr`）**：
   - Matum 实际命名分层为：小写 = 语言内建原语/关键字（`i8..i64`、`u8..u64`、`usize`、`bool`、`f32`、`f64`、`byte`、`char`、`void`、`never`、`str`、`rune`）；PascalCase = 库/聚合类型（`String`、`Slice(T)`、`RawSlice(T)`、`Result(T, E)`、`Option(T)`、`MaybeUninit(T)`、`Range(T)`、`CStr`、`CString`、`StrBuf`）。
   - 虽然「小写缩写 `str` + PascalCase 全拼 `String`」在视觉上有一定割裂感，但与 Rust「内建切片小写 vs 拥有型缓冲大写」一致且零破坏存量代码，已拍板保留方案 A。
3. **关键词全称约束**：
   - 与 Matum 既有关键字风格（`pointer`、`dereference`、`address`、`function`）保持一致，动态 trait 对象**禁止使用缩写 `dyn`**，统一采用全称 **`dynamic(Trait)`** 与显式构造原语 **`as_dynamic(Trait, ptr_or_ref)`**。
4. **实测核实的双前端文本现状（2027-01-01，基于 `026885a`）**：
   - **已修复项（`extern` 字符串字面量 → `pointer(u8)` 传参错位，原 `atalanta/BUG-011`）**：实测 `matum_puts_probe("hello", 42)` 在 C11（`BUG-158`，`src/ir/irgen.c:3025`）与 L2（单指针表示）下**均返回 `146`**（`'h'=104 + 42`），C11 汇编生成 `rcx = lea matum_str4; rdx = 42; call ext_puts`，未发生 `{ptr, len}` 双槽错位。
   - **真实存量缺陷（`BUG-163`，已记账暂缓）**：实测 `let s: str = "a\u0000bc"; return s.len;` 在 **C11 与 L2 下均返回 `1`**（期望 `4`）。
     - C11 根因：`src/ir/ir.h` 的 `IrLit` 只有 `char *value` 无 `len`，`src/backend/x64_ir.c:319/1053` 用 `strlen(...)` 算长度，遇 `\0` 截断（且词法 `Token.literal` / `ASTNode.value` 为 C 字符串）。
     - L2 根因：`compiler/src/codegen_x64.mtm:7900-7916` 对 `str.len` 发射运行期 NUL 扫描循环（且 L2 内部 `String`/`str` 仍为单指针表示）。

#### 2. 备选方案对比

**（A）动态分发机制选型**

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **方案 A（采纳）**：`dynamic(Trait)` 两字胖指针 `{ data_ptr, vtable_ptr }`（16B、`align 8`）+ 静态只读 vtable + 显式 `as_dynamic(Trait, ptr_or_ref)` | 零堆、无 RTTI、`freestanding` 直接可用；与 Matum 括号全称风格一致；编译器静态校验 trait 一致性与对象安全 | 需新增 `dynamic` 关键字；要求对象安全（无泛型方法、非空方法族）；间接调用抑制内联 | **采纳**（`ADR-0077`） |
| **方案 B（否决）**：缩写 `dyn(Trait)` 或裸 `dyn Trait` | 拼写更短 / 贴近 Rust 习惯 | 缩写违背 Matum 全称关键字规范（`pointer`/`dereference`/`address`/`function`）；裸形式增加语法歧义 | 否决 |
| **方案 C（否决）**：仅提供堆分配 `Box(dynamic(Trait))` | 拥有值、生命周期简单 | 强依赖 `malloc`，不可用于早期启动、中断处理、静态驱动表与无堆内核 | 否决 |
| **方案 D（否决）**：隐式转型（`let w: dynamic(Writer) = address(s);`） | 调用点更简短 | 隐式发生 `8B → 16B` 类型擦除与 vtable 绑定；双前端需改动赋值/传参/返回值/数组字面量全部推导路径 | v1 否决（保留后续无痛追加可能） |

**（B）文本类型命名选型**

| 方案 | 借用切片（零堆） | 拥有型缓冲（需分配器） | C 边界 | 评价 |
| --- | --- | --- | --- | --- |
| **A（采纳）**：保持 Rust 式 | `str` | `String`（迁入 `alloc`） | `CStr` | 零改动，符合内建小写 / 库大写分层 |
| **B（否决）**：语义命名统一 | `str` | `StrBuf` | `CStr` | 语义更直白，但需全局重命名既有 `String` |
| **C（否决）**：全小写内建 | `str` | `string` | `cstr` | 与 `Slice`/`Option` 等库容器命名反置 |

#### 3. 结论与取舍理由

1. **批准 `ADR-0077`（`Accepted`）**：采纳全称 `dynamic(Trait)` + 显式 `as_dynamic(Trait, ptr_or_ref)`，先落 **S1**（双前端解析、对象安全校验、一致性检查、`8086-rom` 拒绝）再落 **S2**（静态只读 vtable、指针接收者直连 / 值接收者跳板 thunk、间接调用派发）。
2. **显式 `as_dynamic` 的可逆性**：v1 用显式构造把复杂度控制在单个内建调用点，代码里一眼能看出 `8B → 16B` 类型擦除边界；若 `atalanta` 后续确实嫌冗长，可无痛追加隐式转型而不破坏既有 `as_dynamic`。
3. **对象安全边界**：带泛型参数的方法（`function read[T](buf: T)`）无法放入固定大小 vtable；空标记 trait（如 `NonBlockingAllocator`）无方法可填表，继续仅作静态约束；`8086-rom` 显式拒绝（与 `ADR-0026` 函数指针限制一致）。
4. **先记账不扩面**：`BUG-163`（内嵌 `\0` 截断）登记至 `.ai/bug-log.md`，补齐 `extern` 字符串指针传参回归测试锁死既有修复，立即推进 `CM-15` / `ADR-0077` S1。

#### 4. 完整的正 / 反代码示例

**静态泛型 vs `dynamic(Trait)` 对比（为什么需要胖指针）**：

```matum
trait Writer {
    function write_str(s: str): i32;
}

// 静态泛型：编译期按具体类型单态化，零间接开销
function log_ok[W: Writer](w: W): i32 {
    return w.write_str("OK");
}

// ❌ 静态泛型无法将不同具体类型放入同一数组 / 变量：
// let sinks = [serial, vga];  // 编译失败：SerialWriter 与 VgaWriter 类型不同
```

**正例：`dynamic(Writer)` 异构零堆分发（显式 `as_dynamic`）**：

```matum
struct SerialWriter {
    port: u16;
}

struct VgaWriter {
    cursor: u32;
}

function write_str(w: pointer(SerialWriter), s: str): i32 {
    return cast(i32, s.len);
}

function write_str(w: pointer(VgaWriter), s: str): i32 {
    w.cursor = w.cursor + cast(u32, s.len);
    return cast(i32, s.len);
}

function emit_ok(out: dynamic(Writer)): i32 {
    return out.write_str("OK");
}

function main(): i32 {
    let s: SerialWriter = SerialWriter { port: cast(u16, 0x3F8) };
    let v: VgaWriter = VgaWriter { cursor: 0 };

    // 16 字节胖指针 { data_ptr, vtable_ptr }，零堆分配，freestanding 可用
    let sinks: dynamic(Writer)[2] = [
        as_dynamic(Writer, address(s)),
        as_dynamic(Writer, address(v))
    ];
    return emit_ok(sinks[0]) + emit_ok(sinks[1]); // 4
}
```

**正例：`extern` C 函数传入字符串字面量（已实测双前端无错位）**：

```matum
// C / 汇编侧签名：int ext_puts(const char *s, int flag);
// Win64 ABI：rcx = &"hello\0", rdx = 42（不展开为 {ptr, len} 双槽）
extern function ext_puts(s: pointer(u8), flag: i32): i32;

unsafe function matum_puts_probe(s: pointer(u8), flag: i32): i32 {
    let b0: u8 = dereference(s);
    return cast(i32, b0) + flag;
}

function test_ptr_arg(): i32 {
    return matum_puts_probe("hello", 42); // C11 与 L2 均返回 146 ('h'=104 + 42)
}
```

**反例：裸 trait 名、空标记 trait、缺失实现、内嵌 NUL 已知缺陷**：

```matum
// 反例 1：裸 trait 名仍不得直接出现在类型位置（ADR-0035）
// error: trait 'Writer' cannot be used as a type
function bad_bare(w: Writer): void { }

// 反例 2：空标记 trait 非对象安全，不可用于 dynamic(...)
trait Marker { }
// error: trait 'Marker' is not object-safe: empty marker trait
function bad_marker(m: dynamic(Marker)): void { }

// 反例 3：具体类型未实现 trait 方法
struct Broken { x: i32; }
function bad_missing(): void {
    let b: Broken = Broken { x: 0 };
    // error: type 'Broken' does not implement trait 'Writer': missing 'write_str' with matching signature
    let w: dynamic(Writer) = as_dynamic(Writer, address(b));
}

// 已知缺陷 BUG-163（暂缓，双前端目前均返回 1 而非 4）：
function known_bug_embedded_nul(): usize {
    let s: str = "a\u0000bc";
    return s.len;
}
```

### 9.10 无后缀整数字面量上下文化推导、禁止隐式默认匹配与名义 `CStr` / `c"..."` 字面量（CM-21 / ADR-0079）

#### 1. 背景与问题

在 `atalanta` 内核与用户态实战中，暴露出两类直接影响代码可读性、安全性与 FFI 互操作的痛点：

1. **无后缀整数字面量缺少上下文推导，被迫满屏强转**：
   - C11 前端（`src/ir/irgen.c:1676-1687`）目前仅识别 `i128`/`u128` 后缀，其余无后缀整数字面量一律按数值大小固定判为 `TYPE_I32` 或 `TYPE_I64`。
   - 由于 Matum 严格禁止不同整数类型间的隐式窄化/宽化转换，`atalanta/kernel/heap.mtm` 等底层代码几乎每一行都充斥着 `cast(u64, ...)` / `cast(u32, ...)`：
     ```matum
     g_heap_base = cast(u64, 0x20000000);
     g_heap_cap = g_heap_base + cast(u64, 0x200000);
     g_heap_free_head = cast(u64, 0);
     if ((dereference(cast(pointer(u64), block)) & cast(u64, 1)) == cast(u64, 0)) { return 1; }
     if (dereference(cast(pointer(u32), block + cast(u64, 8))) == cast(u32, 0x48454150)) { return 1; }
     ```
   - 噪音过大不仅降低可读性，还会掩盖真正危险的跨宽度强转。

2. **隐式默认推断与重载默认匹配违背「明确、零猜测」设计原则**：
   - 讨论中同时暴露出一个历史漏检：C11（`src/parser.c:2537-2545`）早已禁止普通变量声明省略 `: Type`（仅允许 `let _ = expr;` 丢弃与 `let (a, b) = expr;` 元组解构），但 L2（`compiler/src/parser.mtm:1726-1736`）漏掉了变量名必须为 `"_"` 的校验，意外放行了 `let x = 0x20000000;`（已登记并修复 **`BUG-164`**，`0fe0252`）。
   - 若在重载函数同时存在 `foo(i32)` 与 `foo(u64)` 时，传 `foo(8)` 静默默认匹配 `foo(i32)`，同样属于“编译器替人猜类型”的隐患来源。

3. **C/ABI 互操作字符串需要类型级契约（`atalanta/BUG-011`）**：
   - 字符串在系统编程中有两种表示：
     - **胖指针 / 切片 `{ptr, len}`**（Matum `String`/`str`、Rust `&str`）：取长度 O(1)、允许内嵌 `\0`，占 2 个槽位，不能直接按单个指针参数传给 C 函数。
     - **NUL 结尾 C 字符串 `const char *` / `pointer(u8)`**：单指针，遇 `0x00` 结束，是 C 标准库、OS API 与内核 `sys_open` 的通用约定。
   - `atalanta/BUG-011`（2026-12-25）曾记录把 `"..."` 直接传给 `extern function(path: pointer(u8), flags: i32, mode: i32)` 时被展开为 `{ptr, len}` 双槽导致参数右移错位；源码核查确认 C11 已在 `BUG-158`（`src/ir/irgen.c:3201-3210`）改为只传首地址单槽，L2（`compiler/src/codegen_x64.mtm:8251`）也是单指针 `rax` 且末尾自带 `\0`。
   - 但单靠 `pointer(u8)` 仍无法在类型层面把“保证末尾有 `\0` 且中间无 `\0` 的 C 字符串”与普通字节指针严格区分。

#### 2. 备选方案对比

**整数常数表达**：

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：无后缀整数字面量**上下文化推导** + 编译期越界检查 + 重载歧义直接报错（无新后缀） | 消除 `atalanta` 绝大部分 `cast(u64, ...)`；不引入不直观的字面量后缀；保持“显式、零猜测”；无需改双前端词法器 | 极少数重载歧义调用点（如同时存在 `foo(i32)`/`foo(u64)`）需写 `cast(u64, 8)` | **采纳** |
| **B（否决）**：同时引入整数后缀（`8u64`、`0x1F7u16`、`1usize`、`0b10101010u8`、`0o755u32`、`-1i16`） | 无上下文或重载歧义时可直接在数字后钉死类型 | 语法不直观、增加双前端词法器与测试面；且普通 `let x = ...;` 已被禁止，收益有限 | 否决 |
| **C（否决）**：允许变量间的隐式整数转换（C 式算术提升） | 强转最少 | 破坏 Matum 显式强转安全防线，极易静默引入截断与符号扩展 Bug | 否决 |
| **D（否决）**：重载歧义时静默默认选 `i32` | 少写少数 `cast` | 违背“禁止隐式默认匹配/零猜测”的设计原则，容易静默调错重载 | 否决 |

**`extern` C 字符串互操作**：

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **A（采纳）**：名义类型 **`CStr`**（8 字节单指针）+ **`c"..."` 字面量**（编译期禁内嵌 `\0`、末尾自动补 `\0`） | 一眼区分 C 字符串与胖指针 `str`/`String`；编译期拦住内嵌 `\0`；零堆、单 ABI 槽、freestanding 直接可用 | 需双前端词法/类型/代码生成同步新增 `CStr` 与 `c"..."` | **采纳** |
| **B（否决）**：仅冻结 `pointer(u8)` 单槽契约，不加 `CStr` | 零新类型 | 无法在类型层面区分 NUL 结尾 C 字符串与普通字节指针，也无法编译期拒绝内嵌 `\0` | 否决 |
| **C（否决）**：用 `CStr::from("...")` 替代 `c"..."` 字面量 | 无词法器改动 | 静态字面量写法冗余、像运行期调用；且容易让人误以为任意动态 `str`（可能含 `\0` 或无结尾 `\0`）都能零成本安全转为 `CStr` | 否决 |

#### 3. 结论与取舍理由

1. **Q1 定案（纯上下文化推导，不加整数后缀）**：
   - 在 7 类类型导向位置（变量/全局/常量初始化、赋值与解引用写右值、`return` 表达式、唯一匹配的调用实参、结构体字段与数组元素初始化、二元运算、一元 `-`/`~`），无后缀整数字面量直接采纳唯一的目标整数类型 `T`，并在编译期校验是否落在 `[min(T), max(T)]`。
   - **明确禁止三类隐式行为**：
     1. 普通 `let` 必须显式写 `: Type`（仅 `let _ = expr;` 与 `let (a, b) = expr;` 例外；`BUG-164` 已收紧 L2）；
     2. 重载函数同时匹配多个整数重载时**禁止静默默认选 `i32`**，必须编译报错并要求显式 `cast(T, lit)` 消歧；
     3. 变量与变量之间仍禁止隐式整数转换。
   - **为何不加后缀**：用户拍板 `8u64` / `0x1F7u16` 等后缀表示法不直观；在禁用无类型 `let` 后，绝大多数常数都能由上下文唯一确定，仅在极少数歧义处使用统一且显式的 `cast(T, lit)` 即可。
2. **Q2 定案（名义 `CStr` + `c"..."` 字面量）**：
   - `CStr` 为 8 字节单指针名义类型（`size_of == 8`, `align_of == 8`），ABI 严格占 1 个槽位。
   - `c"..."` 字面量类型为 `CStr`，在只读数据段末尾自动补 `0x00`，**编译期直接拒绝内嵌 `\0`/`\u0000`**。
   - 保留已有 `BUG-158`（`"..."`/`str`/`String` 传给 `pointer(T)` 单槽首地址）作为存量过渡兼容；动态/运行期字节缓冲后续如有需求再补 `unsafe CStr::from_ptr(pointer(u8))` 或 `Result` 校验的 `CStr::from_bytes_with_nul`。
   - **为何选 `c"..."` 而非 `CStr::from(...)`**：前者是零开销、编译期可证明无内嵌 `\0` 且带结尾 `\0` 的独立字面量形态；后者模糊了编译期常量与运行期检查/分配的边界。

#### 4. 完整的正 / 反代码示例

**正例：上下文化整数字面量 + `c"..."` 字面量调用 `extern` API**：

```matum
extern function sys_open(path: CStr, flags: i32, mode: i32): i64;

function init_heap(block: u64): i32 {
    // 无后缀字面量由显式类型与操作数上下文唯一确定为 u64，告别满屏 cast(u64, ...)
    let base: u64 = 0x20000000;
    let cap: u64 = base + 0x200000;
    let flags: u64 = 0;

    if ((flags & 1) == 0 && base < cap) {
        // c"..." 字面量类型为 CStr（8 字节单指针，末尾自带 '\0'，零堆，不挤歪后续参数）
        let path: CStr = c"/HELLO.TXT";
        let fd: i64 = sys_open(path, 2, 0);
        if (fd >= 0) {
            return 0;
        }
    }
    return 1;
}
```

**对照示例：被否决的整数后缀写法 vs 本项目采用写法**：

```matum
// 被否决（ADR-0079 Option B）：不直观的后缀表示法
// let a: u64 = 0x20000000u64;
// let b: u32 = 0x48454150u32;
// let c: u16 = 0x1F7u16;
// let d: u8  = 0b10101010u8;
// let e: u32 = 0o755u32;
// let f: i16 = -1i16;
// let g: usize = 4096usize;
// let n: u64 = 1u64 << 40;

// 采用写法：上下文化推导 + 显式 cast 消歧
let a: u64 = 0x20000000;
let b: u32 = 0x48454150;
let c: u16 = 0x1F7;
let d: u8 = 0b10101010;
let e: u32 = 0o755;
let f: i16 = -1;
let g: usize = 4096;
let n: u64 = cast(u64, 1) << 40;
```

**对照示例：`c"..."` vs 被否决的 `CStr::from("...")`**：

```matum
extern function sys_open(path: CStr, flags: i32, mode: i32): i64;

// 采用写法：编译期检查无内嵌 \0、零开销、语义一目了然
let fd: i64 = sys_open(c"/HELLO.TXT", 2, 0);

// 被否决（ADR-0079 Option E）：像运行期函数调用，模糊了静态常量与动态 str 的边界
// let fd2: i64 = sys_open(CStr::from("/HELLO.TXT"), 2, 0);
```

**反例：必须编译报错的写法**：

```matum
function foo(x: i32): i32 { return x; }
function foo(x: u64): i32 { return 1; }

function bad_examples(): i32 {
    // 1. 禁止普通变量声明省略类型（C11 早已报错，L2 已由 BUG-164 / 0fe0252 收紧）
    let x = 0x20000000;           // error: expected :

    // 2. 编译期越界检查
    let a: u8 = 256;              // error: integer literal out of range for 'u8'
    let b: u8 = -1;               // error: integer literal out of range for 'u8'
    let c: i8 = 128;              // error: integer literal out of range for 'i8'

    // 3. c"..." 编译期禁止内嵌 NUL 字节
    let d: CStr = c"a\u0000b";    // error: c-string literal cannot contain embedded NUL byte

    // 4. 重载函数禁止静默默认匹配 i32，必须显式 cast 消歧
    let r: i32 = foo(8);          // error: ambiguous call to overloaded function 'foo' for integer literal; specify explicit type with cast(...)
    let ok1: i32 = foo(cast(u64, 8)); // OK
    let ok2: i32 = foo(cast(i32, 8)); // OK

    // 5. 变量间依然禁止隐式整数转换
    let n: i32 = 1;
    let w: u64 = n;               // error: still requires explicit cast(u64, n)
    return r;
}
```

## 10. 产品版本身份与构建输入注入（`ADR-0082` / `FR-38` / `TC-0366`）

> 规范性契约、不变量检查与被否决方案全文见 [adr/0082-build-input-constants-and-version-identity.md](../adr/0082-build-input-constants-and-version-identity.md)。本节保留选型讨论的完整内容：背景知识、具体例子、各决策点与方案优劣对比表格、最终采纳方案。

### 10.1 背景知识：为什么编译器需要"两个版本号"

版本信息其实在回答三个不同问题，把它们混为一谈正是"每次编译都是 0.1.0"的病根：

1. **这个产物承诺了什么？** → **发布号**（`MAJOR.MINOR.PATCH`），由人决定的语义承诺，提交在源码里。
2. **这个二进制到底来自哪一份源码？** → **构建身份**（VCS 修订 + 脏状态），只能由构建时的版本库状态给出。
3. **这是不是正式发布版？** → 干净提交上的 **tag**，版本串本身说了不算。

**影响方案形态的 SemVer 2.0.0 规则：**

| 规则 | 对 Matum 的含义 |
| --- | --- |
| 格式 `MAJOR.MINOR.PATCH[-prerelease][+build]` | `0.2.0+g027c9947049f` 是合法 SemVer 2.0.0 版本串 |
| 构建元数据（`+...`）在优先级比较中被忽略 | `0.2.0+gAAA` 与 `0.2.0+gBBB` 同优先级；`+g<sha>` 能定位提交，但无法给两个开发构建排序 |
| 预发布版低于同号正式版；点分段按数值比较 | `0.2.1-dev.2 < 0.2.1-dev.10 < 0.2.1 < 0.3.0`（若选自动 dev 计数方案就要依赖这条） |
| `0.x` 阶段任何东西都可能变 | 1.0 前惯例：破坏性/语言/CLI/包契约变更升 MINOR；修复/测试/工具升 PATCH |
| Matum 包解析器拒绝 `+build`（`src/pkg/semver.c:19` `ERR_BUILD`）、支持 `-prerelease` | `compiler/matum.toml` 的 `version`（包身份，`src/pkg/depclosure.c` 比对）必须保持纯 `X.Y.Z`；`+g<sha>` 只出现在 `--version` 输出 |

**发布号与构建身份为什么必须分开——hash 为什么写不进源码：**

- commit 的 SHA 由提交内容算出；把 SHA 写进某个源文件，SHA 立刻改变（自指）。发布号可以在提交前写好；SHA 只能在提交之后、构建时读取。
- 用二进制自身的哈希更荒谬（先有鸡还是先有蛋）。
- 时间戳、主机名、路径、环境变量会让输出依赖机器，违反 `NFR-01` / `I-05`，而且同一天两次构建仍然无法区分。
- 业界参照：`rustc 1.75.0 (82e1608df 2023-12-21)`（发布号 + commit）；Go 1.18+ 自动嵌入 `vcs.revision`/`vcs.modified`；Linux 内核给本地修改过的工作树加 `+`；容器用 `tag@sha256` 同时表达两者。Matum 采用同一分工，落进 SemVer 的 build metadata 槽：`+g<rev12>` 与 `.dirty`。
- 读取方式：`git rev-parse HEAD` 由我们自己的代码截取前 12 位小写十六进制（不用 `--short`，它的长度随 `core.abbrev` 配置变化）；脏状态取自非空的 `git status --porcelain`；没有 `.git` 时省略 `+g...`，不编造身份。
- **Matum 自身约束**：双前端（C11 `matumc-stage0` 与自举 `matumc`）必须逐字节一致；`.mtm` 源码没有编译期环境/文件读取（`ADR-0075` 纯 `comptime`）；`ADR-0056` 已拒绝用户自定义 `--cfg` 旗标（理由正是它会扩大编译输入）；自举要求 `matumc-stage2 == matumc-stage3` 固定点；`tools/build.py:275-280` 只在 `CMakeCache.txt` 缺失时才重跑 CMake configure，只在 configure 期算一次的 stamp 在增量构建时会过期。

### 10.2 改造前的实际状态（2027-01-02 实测）

| 位置 | 现状 |
| --- | --- |
| `CMakeLists.txt:5,68` | `project(matumc VERSION 0.1.0)` → `MATUM_VERSION` 编译宏 |
| `src/main.c:1031-1035` | `matumc-stage0 --version` 输出 `matumc 0.1.0`，还有一份硬编码回退字面量 |
| `bootstrap/matumc.exe --version` | `unknown option: --version`，exit 1（自举驱动只有 `--help/-h`） |
| `src/main.c:210`、`compiler/src/driver.mtm:2197` | 两个 `--help` 横幅都还写着 `matum compiler v0.0.1` |
| `compiler/matum.toml:4` | `version = "0.1.0"`（第三份字面量） |
| `CHANGELOG.md` / git | `[0.1.0] - 2026-12-26`（`cf02450`）、`[Unreleased]`、`git tag -l` 为空、距 HEAD `027c9947049f` 已有 299 个提交 |

### 10.3 决策点 1：发布号怎么推进

用真实仓库数据演示时间轴（基线 `cf02450` 即 0.1.0，HEAD `027c9947049f` 在其后第 299 个提交；本次功能按 pre-1.0 的 MINOR 规则发布时定为 `0.2.0`）：

| 构建点 | A：发布时人工 bump | B：自动 dev 计数 | C：每提交 bump PATCH |
| --- | --- | --- | --- |
| 基线 `cf02450`，打 `v0.1.0`，clean | `0.1.0+gcf02450` | `0.1.0+gcf02450` | `0.1.0` |
| 基线后第 1 个提交 | `0.1.0+g<sha>` | `0.1.1-dev.1+g<sha>` | `0.1.1` |
| 当前 HEAD（第 299 个提交） | `0.1.0+g027c9947049f` | `0.1.1-dev.299+g027c9947049f` | `0.1.299` |
| 发布提交（版本改 0.2.0，打 `v0.2.0`） | `0.2.0+g<sha>` | `0.2.0+g<sha>` | `0.1.300`（MINOR 语义丢失） |
| 带未提交改动构建 | `0.1.0+g<sha>.dirty` | `0.1.1-dev.299+g<sha>.dirty` | 同名 + `.dirty` |

| 选项 | 有利 | 不利 |
| --- | --- | --- |
| **A：发布时人工 bump，始终带 `+g<rev12>[.dirty]`** | 只需 HEAD 与工作树状态；浅克隆 CI（当前构建 job 就是 `fetch-depth: 1`）可用；发布周期内发布号稳定；与既有事实源约定一致（`docs/process/document-versioning.md:36` 写明 `CMakeLists.txt` + `CHANGELOG.md`）；SemVer 优先级忽略 `+g...`，下游 `>=` 门禁不会被开发提交误导；三仓格式统一 | 版本串本身分不出正式发布版与同一发布号之后的开发提交（要拿 sha 对 tag）；依赖发布纪律；漏 bump 只能靠门禁发现 |
| **B：自动 `X.Y.(Z+1)-dev.<n>+g<rev12>`** | 自描述：`-dev.N` 一眼是未发布构建；SemVer 排序有意义（`dev.2 < dev.10 < 正式版`）；下游只看 `--version` 即可判断是否正式版，不必查 tag | 依赖 tag 与完整历史（三仓目前均无 tag，CI 构建 job 均为浅克隆，须改 `fetch-depth: 0`）；同一 commit 在完整克隆与浅克隆/压缩包下得到不同串，与 `NFR-01` 预期冲突；PATCH 位是猜的（当前 HEAD 实际应发 `0.2.0`，却会打印 `0.1.1-dev.299`）；清单版本与二进制版本失去前缀包含关系；成本 ×3 |
| **C：每提交 bump PATCH** | 纯版本号即全序；不依赖 tag/历史 | 299 个提交变成 `0.1.299`，MINOR 语义彻底丢失；每提交改三处版本字面量，分支合并冲突且跨分支撞号；仍要靠 sha 才知道是哪个提交 |

| 维度 | A | B | C |
| --- | --- | --- | --- |
| 版本串即可区分发布/开发 | 否（靠 tag） | 是 | 是 |
| 不依赖 tag 与完整历史 | 是 | 否 | 是 |
| 同 commit 各环境输出一致 | 是 | 否（浅克隆/压缩包降级） | 是 |
| SemVer 排序正确 | 是（metadata 忽略） | 是 | 是（号义失真） |
| 发布号可预告 | 是（人决定） | 否（PATCH 位是猜的） | 否 |
| 三仓统一成本 | 低 | 高 ×3 | 中 ×3 且合并噪音大 |
| 清单版本与产物版本前缀一致 | 天然一致 | 需额外规则 | 天然一致 |

**最终选 A**。A 已经覆盖线性可比与提交级可定位（`X.Y.Z` + sha）；B 多买到的只有"字符串自描述发布/开发"，代价是 tag 纪律、深浅克隆分叉、PATCH 位猜测，D3 统一时还要乘三。而且 A 可升级：将来真要加 `-dev.N`，只需在 `X.Y.Z` 与 `+` 之间插入 prerelease 段，既有格式与三仓解析正则都不被破坏。

### 10.4 决策点 2：构建身份怎么进到自举编译器

| 选项 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| 1：stamp 生成 `compiler/src/version.mtm`（gitignore）+ C 头文件 | 无需改语言 | 生成文件落在 `compiler/src/`；漏 gitignore 或 stamp 中断会让工作树变脏并翻转 `.dirty`；裸跑 `--manifest` 需先生成文件；手改被静默覆盖 | 否决 |
| 2：源码只存发布号，sha 放 `bootstrap/matumc.build.json` 旁路 | 零生成源码 | 二进制单文件拷走即丢身份（CI 产物、安装器、手工复制的工具全部退回老问题）；`--version` 根本报不出 sha | 否决 |
| 3：语言级正式构建输入注入（`--build-define NAME=VALUE` + `build_const("KEY")`） | 一种机制承载所有构建派生字符串；源码树零生成物；编译输入显式且确定；双前端共享同一契约；用户程序也能嵌入自己的构建身份；彻底消除生成文件的"脏循环" | L3 语言与 CLI 变更，双前端都要改；扩展 `NFR-01` 的输入定义；新增保留字；每个自举阶段都必须收到同一组旗标 | **采纳** |

### 10.5 决策点 3：只改 matum 还是三仓统一

| 选项 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A：只做 matum | 范围最小 | 跨仓日志混着 `matumc 0.2.0+g...` 与 `tatum 0.1.0`，没有统一解析规则；排障仍无法对齐 | 否决 |
| B：统一格式，matum 先落地，再向 `tatum`、`atalanta` 的 `.ai/inbox/` 发交接单 | 所有对外二进制统一 `<tool> <X.Y.Z>[+g<rev12>][.dirty]`；本会话内其他仓保持只读；对方可按同一规则与同款 `version.py` 自行落地 | 对方的实现与验证不在本仓门禁内，需要后续跟进 | **采纳** |

### 10.6 最终采纳方案与示例

- **格式**：`matumc <X.Y.Z>+g<rev12>[.dirty]`（无 git 构建：`matumc <X.Y.Z>`）；stdout 单行、exit 0、stderr 为空、`-V` ≡ `--version`。
- **语言**：`build_const("KEY")` 只接受字符串字面量键，返回注入的 UTF-8 文本，按等值字符串字面量同路径降级（托管默认 `String`；期望 `str` 或 freestanding 下零堆 `.rdata`；注入字节绝不重新词法/语法分析）。上限：键名 `[A-Za-z_][A-Za-z0-9_]*` ≤ 64 字节，值 ≤ 256 字节合法 UTF-8 且无控制字节，最多 64 条，重复即报错；未知键是编译错误，双前端诊断逐字一致。
- **编译器自举**：`tools/version.py` 从 `CMakeLists.txt` + git 算一次 stamp；`tools/build.py` 每次构建都刷新 `build/` 下的生成头；`tools/bootstrap.py` 用同一组三元组作为 `--build-define` 编译每一个阶段，保持 `matumc-stage2 == matumc-stage3`。
- **三条护栏**：① `tools/version.py --check` 对齐 `CMakeLists.txt` / `compiler/matum.toml` / `CHANGELOG.md`（HEAD 恰好有 `vX.Y.Z` tag 时声明版本必须等于它）；② 发布流程写入 `docs/operations.md`；③ 三仓格式契约，matum 验证通过后发交接单。

```matum
// app.mtm —— 构建命令：
//   matumc --build-define APP_REV=027c9947049f --build-define APP_CHANNEL=nightly app.mtm -o app.exe
import "std";

function main(): i32 {
    println(build_const("APP_REV"));      // 027c9947049f
    println(build_const("APP_CHANNEL"));  // nightly
    return 0;
}
```

```text
$ matumc --version            # 位于 tag v0.2.0 的干净工作树
matumc 0.2.0+g<c330 sha12>
$ matumc --version            # 工作树有未提交改动
matumc 0.2.0+g<c333 sha12>.dirty
$ matumc --build-define APP_REV app.mtm
error: malformed --build-define 'APP_REV' (expected NAME=VALUE)
```
