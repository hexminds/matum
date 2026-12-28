---
title: Matum 技术选型
doc_id: TECH
version: 0.9
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-28
source_of_truth: true
---

# 技术选型

本文件记录**选型结论**：用什么、为什么、明确不引入什么。理由主要在 ADR 中，本文件只给结论与边界。

## 1. 选型原则

1. **编译器本体零第三方依赖**：只允许 C11 标准库与目标平台 API（Win32 / POSIX）。
2. **工具链复用优于自研**：汇编与链接交给成熟工具（`ml64`/`link`、`as`/`ld`），编译器只产汇编文本。
3. **构建系统只做一件事**：CMake 负责把 `src/**/*.c` 编成 `matumc.exe`，不承载代码生成或测试编排。
4. **测试与门禁不引入生态包袱**：PowerShell 跑套件，Python 标准库跑文档门禁，不引入 Jest/Vitest/pytest 之类的框架。
5. **任何新增依赖都是 L2 变更**：先写 ADR，再进 §5 白名单。

## 2. 评估矩阵（关键项）

| 决策点 | 采纳 | 备选 | 否决理由 |
| --- | --- | --- | --- |
| 宿主实现语言 | C11 | C++17 / Rust / Go / 自举优先 | C++/Rust 引入运行时与构建复杂度，违背"最小可信内核"；Go 需 GC；自举优先会陷入"没有编译器就写不了编译器" |
| 构建系统 | CMake ≥ 3.21 | MSBuild 手写 / Makefile / 直接 cl 脚本 | Makefile 在 Windows 上依赖额外 shell；直接 cl 脚本无法表达 Debug/Release 与依赖 |
| 目标代码落地 | 外部汇编器 + 链接器 | 自研汇编器 / 自研 ELF/PE 写出 | 自研会让"编译器是否正确"与"目标格式是否正确"耦合，破坏可验证性（ADR-0006） |
| 目标架构 | x86-64 | 32 位 x86 / ARM64 | 寄存器与 ABI 复杂度最低、工具链最成熟；ARM64 需重写后端且当前无验证环境 |
| 汇编方言 | Windows MASM；Linux C11 使用 Tatum 原生 x64 语法 | 只做 MASM / GNU GAS AT&T | 单一方言无法覆盖 Linux；AT&T 与现有发射模板差异过大；Linux 目标由 Tatum 原生语法处理，不依赖 GNU as |
| 中间表示 | 自研三地址码 | LLVM IR / 无 IR（AST 直发） | LLVM 是巨型依赖且与自举目标冲突；无 IR 已被证明维护困难（ADR-0003） |
| 自举 I/O | stdin/stdout | 文件 I/O / 命令行 | 自举编译器不能用依赖运行时的文件 API（鸡生蛋问题，ADR-0004） |
| 测试编排 | PowerShell 套件 + JSON/HTML 报告 | CTest / Pester / 自研 runner | CTest 无法表达"编译后运行并断言 stdout"的用例形态；Pester 增加依赖（ADR-0009） |
| 文档门禁 | Python 标准库脚本 | Node 脚本 / PowerShell 脚本 | Node 引入 npm 生态；PowerShell 处理 UTF-8/YAML 文本易踩编码坑；Python 标准库足够（ADR-0010） |
| 文档渲染 | Markdown 为源，本地生成 HTML | 手工维护 HTML / 引入静态站点框架 | 手工维护已出现漂移；框架引入依赖（ADR-0011） |
| 代码组织模型（目标态，ADR-0016） | 四层：Package / Module / Namespace / Symbol | 保持 ADR-0005 文件级模块 | 已被 L3 决策取代；实现待 T-16 切片，未落地前不得写成现状 |
| 链接器（Windows x64） | Visual Studio 2026 `link.exe`（现状 `ml64` + `link`） | `tatum-link` / 自研链接器 | 使用者 2026-12-10 决定暂不采用 `tatum-link`；自研违反 I-04/ADR-0006；ADR-0016 明确不授权 |

## 3. 运行时与构建依赖

| 组件 | 版本要求 | 用途 | 缺失后果 |
| --- | --- | --- | --- |
| MSVC（`cl`/`ml64`/`link`） | VS 2022+（本机实测 VS 18 Enterprise，MSVC 14.51） | 编译宿主前端、汇编链接生成物 | 无法构建、无法运行测试 |
| Windows SDK | 10.0.26100 实测 | `rc`/`mt`、链接库 | CMake 配置失败、链接缺库 |
| CMake | ≥ 3.21（本机 4.3.1-msvc1） | 构建 `matumc.exe` | 只能手工调用 `cl` |
| PowerShell | 5.1 或 7+ | `build.ps1`/`test.ps1`/`verify.ps1` | 无法构建与测试 |
| Python | ≥ 3.10（本机 3.13 Win / 3.10.0 macOS） | 构建、测试、自举与文档门禁（全部 `tools/*.py` 入口） | 任一 Python 工具入口均不可用（`tools/*.py` 用 PEP 604 `X \| None`，<3.10 import 即崩；详见 [process/build-environment-requirements.md](./process/build-environment-requirements.md) §2） |
| Node.js | ≥ 18（本机 22） | `tests/scripts/gen_html.js` 生成测试报告 | 测试仍跑，只是不产 HTML 报告 |

## 4. 依赖清单

- **编译器本体**：无第三方库。链接的系统库仅 `advapi32`（Windows 平台层使用注册表相关 API），其余由 `link` 默认提供。
- **测试与门禁**：Python 标准库（`pathlib`/`re`/`json`/`subprocess`/`argparse`）、Node 内置模块（`fs`/`path`）、PowerShell 内置 cmdlet。
- **生成物**：`build/matumc.exe`、`tests/test_reports/{results.json,report.html}`、`docs/site/**`（均不入库或入库但非事实源）。
- **外部工具（不打包、只调命令行）**：`nasm`（`-f bin` 出 16 位 flat 镜像，`--target=8086-rom` 的唯一汇编器，I-04）与 `bochs`（跑 ROM，`port_e9_hack` 作执行证据）。两者都只在 8086 目标与 `tests/rom8086` 里用到；缺失时该套件显式跳过，不影响 x86-64 链路。路径分别由 `MATUM_NASM` / `MATUM_BOCHS` 覆盖。
- **Linux x86-64 外部工具**：`tatum` 使用 `--syntax=tatum` 汇编 Linux 后端发射的原生语法；freestanding 以 `-f elf64` 生成 relocatable object，普通目标再调用 `tatum-link`。二者是目标工具链，不链接进编译器；缺失时明确失败，不静默回退。`tests/freestanding/test_linux.py` 需可用 GCC C 编译器作为互操作驱动。
- **外部工具（依赖获取，ADR-0020）**：`git`（`--fetch` 时克隆 `git:` 依赖，`https://` 专用）。**不是库依赖**——不引入 libgit2/libcurl，NFR-02 不变。只在 `--fetch` 且清单含 `git:` 依赖时调用；缺失即报错，不做内置实现（ADR-0020 D7）。调用时固定 `-c core.hooksPath= -c core.autocrlf=false -c advice.detachedHead=false`，不执行依赖包内脚本。路径由 `MATUM_GIT` 覆盖。**当前未实现**：`--fetch` 与缓存目录都还不存在，本行登记的是已冻结的决策（ADR-0020 Accepted），不是已落地能力。

## 5. 暂不引入（白名单外一律需 ADR）

| 不引入 | 原因 |
| --- | --- |
| LLVM / libclang / any C++ IR 框架 | 巨型依赖，与自举定位冲突 |
| 任何汇编器/链接器库（Keystone、LIEF、Capstone 等） | 违反 I-04；也把目标格式正确性拉进本项目 |
| 单元测试框架（Pester、pytest、GoogleTest、Catch2） | 现有套件已覆盖"编译-运行-断言"形态；引入框架需重写全部用例 |
| 包管理器（vcpkg、Conan） | 无第三方依赖，无需解析；**注意**：ADR-0016 的「包管理」是 Matum **语言级** Package（清单/锁/版本），与此表的 C/C++ 构建期包管理器不是同一概念，解禁前者不等于引入后者 |
| 静态分析器（clang-tidy、PVS）作为门禁 | 当前以 `/W4` + 评审为准；引入需先解决误报治理（后续可评估） |
| 文档静态站点框架（MkDocs、Docusaurus） | 需要 Node/Python 生态；`tools/gen_docs_site.py` 已够用 |
| CI 服务与远端（GitHub Actions 等） | 已使用 GitHub 托管远端与 `.github/workflows/ci.yml`（`docs-and-governance` + `build-windows` + `build-linux` + `build-macos`）；macOS x86_64 job 由 ADR-0054 决策 7 授权，仅只读 checkout 兄弟仓 `hexminds/tatum` 与调用纯 Python 入口，不引入新第三方依赖 |
| 代码格式化工具（clang-format） | 现有代码风格稳定，格式化会制造巨量 diff；如需引入先冻结改动窗口 |

## 6. 变更规则

新增/替换依赖、升级大版本、把 §5 中的项目拉进白名单，都属于 **L2 变更**：必须先有 `Accepted` ADR，并同步本文件 §3–§5、`09-operations.md` 与 `plan/risks.md`。