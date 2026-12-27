---
title: ADR-0002 宿主前端采用 C11 + CMake，零第三方依赖
adr_id: ADR-0002
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-27
source_of_truth: false
---

# ADR-0002 宿主前端采用 C11 + CMake，零第三方依赖

## 状态

Accepted（回溯自既有实现：初始提交 `ff1665b`，CMake 构建自 `3db2231` 起稳定）

## 背景

自举编译器需要一个"第一推动力"——在 Matum 还没有编译器时，能编译 `matumc.mtm` 的东西。这个前端决定三件事：能不能在任何一台开发机上 5 分钟起构建、能不能被一个人读完、以及它自身会不会成为新的依赖链。

当前实现：`src/` 下 C11 源码（约 44 个文件，C 前端 + IR + 后端 + 平台），`CMakeLists.txt` 单一目标 `matumc`，无第三方库，Windows 只链接 `advapi32`。

## 约束

- 零第三方依赖（`01-charter.md` P-06 / NFR-02）：不允许 vendor 目录、不允许包管理器。
- 必须能在 Windows + MSVC 上构建（唯一实测平台），且为将来 Linux/GCC 留出可能。
- 必须能被一个人通读：单文件职责清晰，不做抽象层套娃。
- 构建产物是**单文件可执行**，不需要安装器或运行时。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A C11 + CMake | MSVC/GCC/Clang 都直接支持；零运行时；构建脚本短 | 手工管理内存；没有泛型容器 | **采纳** |
| B C++17 + CMake | 可用 `std::string`/`std::vector`，少写内存代码 | 引入异常/RTTI/名称修饰，跨平台 ABI 复杂；与"最小可信内核"冲突 | 否决 |
| C Rust / Go 写宿主 | 内存安全 / 自带构建 | Rust 需 cargo 生态与更长构建；Go 需 GC 运行时，产物非裸 exe | 否决：违背"零依赖 + 单文件" |
| D 跳过宿主，直接手写汇编引导 | 彻底无依赖 | 引导代码不可维护，且无法跑测试 | 否决 |
| E Autotools / Makefile | 无 CMake 依赖 | Windows 上需要额外 shell；无法表达 Debug/Release | 否决 |

## 决策

宿主前端用 **C11**（`-std=c11`，`CMAKE_C_EXTENSIONS OFF`）编写，用 **CMake ≥ 3.21** 构建单一目标 `matumc`，**不引入任何第三方库**；警告等级 `MSVC /W4`、`GCC/Clang -Wall -Wextra`，不关闭警告来"通过构建"。

## 理由

- 自举要求"编译器能被另一个已存在的编译器构建"。C 是唯一在所有目标平台上默认存在、且不需要额外运行时的选择。
- 本项目大量代码是"遍历树 + 追加文本"，C 的显式性反而降低了理解成本：`irgen.c` 的每个分支都对应一条语言规则。
- C++/Rust 带来的抽象（异常、模板、所有权）会在 IR 与发射层制造隐式行为，而本项目的核心卖点是**行为显式**（P-02）。
- 零依赖是可验证的：`CMakeLists.txt` 里没有任何 `find_package`，`src/` 下没有 vendor 代码。

## 后果

- **正面**：任何装了 VS 的机器 `git clone` + `.\build.ps1` 即可构建；CI 若启用只需一套工具链；产物体积小（Release 量级数百 KB）。
- **负面**：需要手工管理动态数组（`grow_array`）、字符串池与生命周期；缺少泛型导致 `Vec` 只能是 `usize` 元素的过渡方案（`design/design.md` §1.6）；内存错误只能靠审查与测试发现，没有编译器兜底。
- **中性 / 后续义务**：新增源文件必须同步 `CMakeLists.txt`；`limits` 套件负责守护扩容路径；`08-security-privacy.md` §4 登记了内存安全控制。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 管线单向 | 是 | CMake 只做编译，不介入阶段顺序 |
| I-04 不自行写目标文件 | 是 | 宿主前端自身由 MSVC 产出，语言产物仍走外部工具链 |
| I-12 平台隔离 | 是 | 平台代码只在 `src/platform/**`，CMake 按 `WIN32` 分支选择 |
| 其他 | 否 | — |

## 复审触发条件

- 需要引入第二个宿主编译器（如自举前端独立发布），或构建时间超过 60 秒；
- 手工内存管理导致的缺陷连续两次进入 `Accepted` 变更（说明 C 的成本超过收益）；
- 需要支持 macOS/ARM64 且 MSVC 不再是主工具链。

## 关联

- 需求：NFR-02、NFR-04
- 文档：`04-tech-selection.md` §2 §4、`05-high-level-design.md` §2、`09-operations.md` §1
- 追踪矩阵：NFR-02、NFR-04 行
