---
title: Block-Argument SSA 中间表示（IR 重构）
adr_id: ADR-0029
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-19
source_of_truth: false
---

# ADR-0029 Block-Argument SSA 中间表示（IR 重构）

## 状态

`Accepted`（2026-12-19 批准：评审确认块参数 SSA 方案完备——无 phi 消解负担、`irgen` 直接生成 SSA、lower 到基本块 + jump，不变量 I-02/I-03/I-05 合规，与 next-gen 蓝图一致。IR 重构属编译器内部变更，不受 OS 内核范围冻结影响；实现另开任务卡，固定点哈希变更须一次性、可解释地更新）

## 背景

`documents/plan/os-language-plan.md` §3 C1 记录「SSA IR」为语言层未完成项：当前 IR 为线性 IR（见 `06-low-level-design.md`），变量可重赋值、以内存槽/寄存器槽承载，未做静态单赋值化。这使别名分析、逃逸分析、公共子表达式消除、死代码消除等优化难以在 IR 层系统开展。

`documents/design/next-gen-architecture.md` 蓝图核心为「Block-Argument SSA」，本 ADR 将其收敛为 IR 层变更的决策边界。

## 约束

- I-02：IR 不得出现汇编方言文本、寄存器名、段名或 ABI 常量；SSA 化后仍须以 IR 指令表达。
- I-03：类型推断/重载在 irgen 完成；SSA 构造亦在 irgen 完成，发射阶段不做数据流重建。
- I-05：C11 前端与 L2 自举前端须同步产出同一套 SSA 语义，`bootstrap.ps1` 固定点保持一致（若固定点因此改变，须经 ADR 明确并同步更新）。
- NFR-01：确定性，SSA 化不引入非确定顺序。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| Block-Argument SSA（块参数，无 phi） | 构造简单、无需 phi 指令与支配边界消解、易于 lower 到基本块 + jump | 需要跳转携带参数；与现有线性 IR 差异大 | **采纳** |
| 经典 phi 指令 SSA | 业界成熟、LLVM 风格 | phi 消解与支配树实现复杂 | 拒绝 |
| CPS（延续传递风格） | 统一控制流 | 与裸机汇编映射不直接、复杂度高 | 拒绝 |
| 维持线性 IR，仅加 use-def | 改动最小 | 不是真 SSA，优化收益有限 | 拒绝 |

## 决策

1. 采用 Block-Argument SSA：基本块通过参数传递「跨块的活跃值」，跳转处显式传实参，替代 phi 指令。
2. `irgen` 直接生成 SSA（而非「先生成线性 IR 再转 SSA」），SSA 构造与类型检查同阶段完成（I-03）。
3. SSA IR 作为目标汇编前的唯一中间表示；目标汇编 lower（`src/backend/**`）以 SSA 基本块 + 跳转为基础。
4. 现有线性 IR 结构在 SSA 落地后退役，迁移期间以受控切片推进（逐前端、逐目标）。
5. 优化 pass（CSE、DCE、别名/逃逸分析）在 SSA 上新增，但各自另开 ADR/任务卡，不在本 ADR 展开。

## 理由

块参数 SSA 无 phi 消解负担、构造与 lower 直接，是自举编译器在小团队下可维持的最简 SSA 形态；同时为 next-gen 优化（解引用消除、逃逸分析）提供数据流基础。

## 后果

- 正：IR 层可做别名/逃逸/CSE/DCE 等优化；为 next-gen 编译器底座。
- 负：IR 全量重构，波及 `src/ir/`、`src/backend/**`、自举前端、`--ir` 观察器、测试基线。
- 中性：固定点哈希可能因 IR 重构而改变，须一次性、可解释地更新。

## 不变量合规检查

| 不变量 | 影响 | 说明 |
| --- | --- | --- |
| I-02 | 是 | SSA 仍为 IR，不含汇编文本 |
| I-03 | 是 | SSA 构造归属 irgen，发射不复推 |
| I-05 | 是 | 双前端同步，固定点一致性（如需变更须显式说明） |
| I-06 | 是 | SSA 相关特性正例 + 诊断负例 |
| I-10 | 是 | L3 变更，ADR 先行（本 ADR） |

## 复审触发条件

- 若发现块参数 lower 到 Win64 ABI 存在不可消除的开销，复审 phi 方案。
- 若引入寄存器分配 pass，另开 ADR。

## 关联

- `documents/design/next-gen-architecture.md`（蓝图）
- `documents/plan/os-language-plan.md` §3 C1
- `documents/06-low-level-design.md`（现行线性 IR）
- ADR-0028（泛型单态化在 SSA 上展开）
