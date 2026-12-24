---
title: 三层标准库（core / alloc / std）
adr_id: ADR-0030
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-24
source_of_truth: false
---

# ADR-0030 三层标准库（`core` / `alloc` / `std`）

## 状态

`Accepted`（2026-12-19 批准：评审确认三层结构与裁剪规则冻结完备，与 ADR-0027 堆钩子、ADR-0028 泛型衔接一致；补充记录——现存自举源码 `matumc.mtm` 声明 `module core;`，与 `core` 层命名存在占位冲突，须在 T-16 ④ 命名空间落地时一并处理，不阻塞本 ADR；TC-0132 切片 3 已将其改名 `module matumc;`，占位冲突解除；TC-0132/0133 已落地 14 个标准库模块的分层声明与 `core.memory` L1 拆至 `alloc.heap`，TC-0134 已落地决策 5 的分层编译门禁）

## 背景

`docs/plan/os-language-plan.md` §3 C2 记录「三层 stdlib」为语言层未完成项：当前无标准库命名空间（T-16 ④ 待办），语言内建能力（`String`、`new`/`delete`）散落在编译器内部与宿主桩，无法按「是否依赖堆/OS」分层。OS/Shell 需要一套可按层裁剪的标准库：内核态只用无堆的 `core`，用户态 Shell 用 `alloc`/`std`。

## 约束

- 与 T-16 ④「标准库命名空间」既有规划对齐，不得另起冲突命名。
- `core` 层不得产生堆分配或 OS 依赖；`alloc` 层经堆钩子（ADR-0027）访问分配器；`std` 层依赖 OS 服务。
- 编译器不得隐式注入标准库符号；一律显式 import。
- I-05：双前端同步；I-06：分层能力正例 + 负例。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| 三层 core/alloc/std | 清晰裁剪边界、Rust 验证过、适配裸机→用户态 | 需要命名空间与 import 机制（T-16 ④）先行 | **采纳** |
| 单层 std | 简单 | 无法在无堆/无 OS 环境使用 | 拒绝 |
| 编译器隐式注入运行库 | 使用方便 | 与 freestanding/确定性冲突、不可裁剪 | 拒绝 |

## 决策

1. 标准库分三层：`core`（无堆、无 OS、纯语言原语与类型）、`alloc`（依赖堆钩子，含 `List`/`Vec`/`HashMap` 等）、`std`（依赖 OS 服务，含 I/O、进程等）。
2. 一律显式 import，编译器不隐式注入。
3. `String` 迁移至 `core`（fat pointer 本身无堆），堆 `String` 增长能力归 `alloc`；`new`/`delete` 接线保持 ADR-0027 契约，不因分层改变 ABI。
4. 命名空间落地依赖 T-16 ④（另开 ADR/任务卡），本 ADR 只冻结三层结构与裁剪规则。
5. 分层编译：`--target=x64-freestanding` 缺省只允许 `core`/`alloc`，`std` 显式拒绝（或须显式目标能力声明，实施 ADR 定稿）。**已落地（TC-0134）**：按被导入文件（及主输入）的 `module` 声明判定层归属，`std` / `std.*` 报 `std layer module '<name>' is not allowed for --target=x64-freestanding (only core/alloc)` 并带 `文件:行:`；C11 与 L2 双前端同步。决策 2 的「编译器不得隐式注入标准库符号」未因本决策改变，仍为存量 prelude 机制，需另开 L3 卡处理。

## 理由

三层裁剪是裸机内核与用户态 Shell 共存的唯一结构化方式，且与 ADR-0027 堆钩子、ADR-0028 泛型（容器需要类型参数）自然衔接。

## 后果

- 正：内核/Shell 按层裁剪、无隐式运行库、可审计。
- 负：需要命名空间/import 机制先行，迁移现有 `String`/内建能力有成本。
- 中性：为 UEFI（ADR-0031）与 unsafe 边界（ADR-0032）提供 stdlib 落点。

## 不变量合规检查

| 不变量 | 影响 | 说明 |
| --- | --- | --- |
| I-02 | 是 | 分层不引入汇编文本 |
| I-05 | 是 | 双前端同步 |
| I-06 | 是 | 分层裁剪正例 + 越层使用负例 |
| I-10 | 是 | L3 变更，ADR 先行（本 ADR） |

## 复审触发条件

- 出现第四层（如 `proc_macro`/构建期执行）需求时复审分层。
- T-16 ④ 命名空间落地后，本 ADR 需据实际命名机制复审。

## 关联

- `docs/plan/os-language-plan.md` §3 C2、§2 T-16 ④
- ADR-0027（堆钩子）、ADR-0028（泛型）、ADR-0031（UEFI）、ADR-0032（unsafe）
- `docs/design/next-gen-architecture.md`
