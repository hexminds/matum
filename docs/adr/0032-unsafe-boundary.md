---
title: unsafe 边界（MMIO / 原子 / 内联汇编 / 裸指针解引用）
adr_id: ADR-0032
version: 0.4
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-20
source_of_truth: false
---

# ADR-0032 `unsafe` 边界（MMIO / 原子 / 内联汇编 / 裸指针解引用）

## 状态

`Accepted`（2026-12-19 批准：评审确认显式 `unsafe` 块/函数标记方案完备、不引入 borrow checker、边界可审计，不变量 I-02/I-03/I-05/I-06 合规。存量 OS 原语调用点迁移成本与 unsafe 操作类别清单在实施任务卡定稿，不阻塞本 ADR）

## 背景

`docs/plan/os-language-plan.md` §3 C4 记录「unsafe 边界」为语言层未完成项：当前 MMIO/`volatile_read`/`volatile_write`/原子内建/系统指令内联汇编与裸指针解引用均无显式安全边界，调用点不标注「此处绕过安全检查」。这在 OS 开发中不可审计：无法一眼区分「受语言保证的代码」与「绕过保证的代码」。

## 约束

- 不改变既有 OS 原语（FR-30：`volatile_*`、`atomic_*`、`#[naked]`/`#[interrupt]`）的 ABI 与行为，只在其调用点引入边界标注。
- I-02：不引入汇编文本。
- I-05：双前端同步；I-06：unsafe 边界正例 + 负例（在 unsafe 外调用被拒）。
- 不引入 borrow checker / 生命周期借用检查（那是 next-gen 远期项，不在本 ADR）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| 显式 unsafe 块/函数标记 | 可审计、边界清晰、Rust 验证 | 需语法 + 语义检查 | **采纳** |
| 全局「危险原语」清单，无调用点标注 | 改动最小 | 不可审计、无法区分调用点 | 拒绝 |
| 引入完整 borrow checker | 最安全 | 复杂度远超当前范围 | 拒绝（远期另议） |

## 决策

1. 引入 `unsafe` 边界：MMIO/系统指令内联汇编、裸指针解引用、`extern` 函数调用、`#[naked]`/`#[interrupt]` 定义须置于 `unsafe` 块内或在 `unsafe` 函数体内。
2. `volatile_*`/`atomic_*` 内建本身为 unsafe 操作，调用点须处于 unsafe 上下文。
3. 在 unsafe 上下文之外出现上述操作，报 `compile_error`，文案可读。
4. 不引入 borrow checker / 生命周期检查；`unsafe` 是「人工审计边界」而非自动安全证明。
5. 既有 OS 原语（FR-30）语义与 ABI 不变，仅加调用点标注（迁移成本显式评估，实施 ADR 定稿）。

## 决策边界（unsafe 操作清单）

须置于 `unsafe` 上下文（`unsafe { }` 块或 `unsafe function` 函数体）内的操作，共六类：

1. 裸指针解引用 `dereference(...)`（含读 `dereference(p)` 与写 `dereference(p) = v`）。
2. 内联汇编 `asm { ... }`。
3. `extern` 函数调用。
4. `#[naked]` / `#[interrupt]` 函数定义。
5. `volatile_read` / `volatile_write`。
6. `atomic_*` / `memory_barrier`。

**明确排除（无需 unsafe）**，与 Rust 语义一致——「创建、传递、复制裸指针是安全的值操作，只有解引用才可能 UB」：

- 创建空裸指针 `null`。
- 取址 `address(x)`。
- 类型转换 `cast(T, v)`。
- 指针的赋值、传递（实参 / 返回值）、复制（值拷贝）。

`unsafe` 只做「调用点 / 上下文」编译期检查（I-03 一次性完成），不做运行时校验：在 `unsafe` 内解引用 `null` 仍属运行时 UB，编译器不拦截。

## 理由

OS 开发中「绕过语言保证」的操作集中且不可少；显式 `unsafe` 边界让审查者聚焦高风险代码，是比「全有或全无」更务实的安全治理。

## 后果

- 正：可审计的安全边界，聚焦内核高风险代码。
- 负：存量 OS 原语调用点需迁移加标注；语法与检查器新增。
- 中性：为 next-gen 可能的借用检查预留边界语义。

## 不变量合规检查

| 不变量 | 影响 | 说明 |
| --- | --- | --- |
| I-02 | 是 | 不引入汇编文本 |
| I-03 | 是 | unsafe 检查在语义/irgen 一次完成 |
| I-05 | 是 | 双前端同步 |
| I-06 | 是 | unsafe 外调用正例/负例 |
| I-10 | 是 | L3 变更，ADR 先行（本 ADR） |

## 复审触发条件

- 若引入借用检查/lifetime，复审 unsafe 边界与借用体系的关系。
- 若新增更多 unsafe 操作类别（如 volatile 之外的硬件指令），更新本 ADR 清单。

## 关联

- `docs/plan/os-language-plan.md` §3 C4
- `docs/03-requirements.md` FR-30
- ADR-0022/0023/0024/0025（OS 原语既有事实）
- ADR-0028（泛型容器内部裸指针）、ADR-0030（三层 stdlib 中 unsafe 封装层）
