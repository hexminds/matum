---
title: Matum 变更控制与漂移防护
doc_id: CHANGE-CONTROL
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# 变更控制与漂移防护

## 1. 变更来源

| 来源 | 例子 | 通常级别 |
| --- | --- | --- |
| 语言设计调整 | 新增类型、改隐式转换、改字面量语法 | L2 / L3 |
| 技术发现 | 发现降级逻辑缺陷、固定点失败 | L1（修 bug）/ L2（若改契约） |
| 使用者反馈 | 诊断看不懂、程序编译不过 | L0 / L1 |
| 缺陷修复 | 输出错误、栈槽覆盖、链接失败 | L0（符合既有定义） |
| 实现中发现设计缺陷 | IR 指令粒度不足、ABI 数据缺字段 | L2（先改设计再实现） |
| 工具链/环境变化 | MSVC 升级、SDK 路径变化 | L1 / L2 |

**任何来源都走同一流程**，不因"改动很小"而跳过。

## 2. 分级决策树

```
是否修改宪章 §3.2 Non-goals / §5 不变量 / 目标架构 / 模块 ABI / Gate 判定？
  └─ 是 → L3（ADR + funnyddq 批准 + 全量影响面）
  └─ 否 ↓
是否修改语言行为（类型规则、转换、字面量、指针语义、字符串表示）？
  └─ 是 → L2（ADR 必需）
  └─ 否 ↓
是否修改跨模块契约（IR 指令集、Backend 字段、调用约定、布局、命名）？
  └─ 是 → L2（ADR 必需）
  └─ 否 ↓
是否新增/删除依赖、改门禁口径、改测试契约、改命令行语义？
  └─ 是 → L2（ADR 必需）
  └─ 否 ↓
是否改实现细节、内部结构、任务顺序、文档措辞？
  └─ 是 → L1（任务卡 + 文档同步 + 交接记录）
  └─ 否 → L0（任务卡或免卡，事后记录）
```

判断不清时**按高一级处理**。

## 3. ADR 强制触发清单

- [ ] 新增/替换/删除依赖，或大版本升级
- [ ] 语言行为变化（类型、转换、字面量、运算符、指针、数组、struct/class/enum 语义）
- [ ] `String`/切片/容器表示变化
- [ ] IR 指令集增删改，或 IR 与平台边界变化
- [ ] `Backend` 接口/ABI 数据变化，或调用约定变化
- [ ] 类型布局（大小、对齐、字段偏移）变化
- [ ] 命名规则（mangling）变化
- [ ] 模块系统语义或库搜索顺序变化
- [ ] 新增目标平台/架构或方言
- [ ] 预置库注入方式或 `src/lib` 边界变化
- [ ] 测试 runner、断言模型、门禁判定、纯文档豁免口径变化
- [ ] 受控文档范围、版本步长、提交锁方式变化
- [ ] 架构不变量 I-01～I-12 的增删改
- [ ] Non-goal 解禁（GC / JIT / 自研汇编器 / 优化遍 / 泛型 / 函数指针 / 二进制模块 ABI）
- [ ] Gate 判定项变化

## 4. 影响面检查清单（L2/L3 起草 ADR 时逐项确认）

| # | 检查项 | 对应文档 |
| --- | --- | --- |
| 1 | 是否违反 I-01～I-12 | `01-charter.md` §5 |
| 2 | 是否引入术语表外的新概念 | `02-glossary.md` |
| 3 | 哪些 FR/NFR 的验收标准受影响 | `03-requirements.md` |
| 4 | 是否触及技术选型 §5 暂不引入清单 | `04-tech-selection.md` |
| 5 | HLD 的分层/数据流/双前端对照表是否需更新 | `05-high-level-design.md` |
| 6 | LLD 的 IR/调用约定/布局/命名/诊断契约是否需更新 | `06-low-level-design.md` |
| 7 | 追踪矩阵哪些行需改状态或映射 | `07-traceability.md` |
| 8 | 哪些 ADR 需标 `Superseded` | `adr/README.md` |
| 9 | 计划/风险是否需更新 | `plan/roadmap.md`、`plan/risks.md` |
| 10 | `design/` 下详细设计文档是否需同步 | `design/*.md` |
| 11 | 哪些用例需新增或失效 | `tests/**`、`07-traceability.md` |
| 12 | 是否影响固定点（自举） | ADR-0004 |
| 13 | 是否影响已有生成程序的 ABI（与外部 C 函数交互） | `06-low-level-design.md` §3 |
| 14 | 是否影响安全边界（`asm` 透传、库搜索路径） | `08-security-privacy.md` |
| 15 | 是否需要新开或关闭风险 | `plan/risks.md` |
| 16 | 本轮改动哪些受控文档、是否已 `--bump` 且只升一级 | `document-versioning.md` |
| 17 | 收口提示音类型是否明确 | `notification-protocol.md` |

## 5. 文档同步顺序

```
0. python tools/doc_version.py --check（必须 clean）
1. python tools/doc_version.py --bump <本轮全部受控文档>
2. ADR（Proposed → 人工批准 → Accepted）
3. 宪章/术语表（仅 L3 或新术语）
4. 需求文档
5. 技术选型
6. HLD → LLD
7. 追踪矩阵
8. 计划 / 风险 / status
9. 详细设计（design/、implementation/）
10. 红（用例）→ 绿（实现）→ python tools/verify.py
11. 会话交接记录
12. git commit（pre-commit 再跑门禁）
13. 提示音
```

L1 可裁剪为：任务卡 → `--bump` → 代码/用例 → 受影响文档 → `verify.py` → 交接 → 提交 → 提示音。**步骤 0/1/12 不可裁剪。**

## 6. 废弃与回滚

- 文档废弃：标 `Deprecated` 并指向替代者，**不删除**；ADR 用 `Superseded`。
- 决策被推翻：新开 ADR，写明"原决策为何不再成立"；旧 ADR 保留。
- 实现回滚：代码回退后必须把追踪矩阵行状态退回，并更新交接记录；否则形成"文档说已实现、代码里没有"。
- 编号（ADR / FR / NFR / T / RISK / BUG / TC）**永不复用**。

## 7. 紧急变更（Hotfix）

本机工具场景的 hotfix 指"构建被环境问题阻塞、测试被误判"等必须立刻越过的情况：

1. 允许先提交修复（带 `fix` 类型与缺陷编号）。
2. **24 小时内**补办：任务卡、影响面检查、ADR（若 L2/L3）、文档同步、用例补充、交接记录。
3. 补办完成前，该变更不计入 Gate 的 `Verified`。
4. 每个阶段审计检查是否存在未补办的 hotfix。

## 8. 变更记录表

| 日期 | 变更 | 级别 | ADR | 影响文档 | 批准 |
| --- | --- | --- | --- | --- | --- |
| 2026-11-15 | 移植 lucia 文档与治理框架：编号文档、ADR、流程、运行时记录、门禁 | L2 | ADR-0001、ADR-0010～0012 | 全部受控文档（初版 v0.1） | funnyddq |
| 2026-11-15 | HTML 文档副本降级为历史副本，Markdown 为唯一源 | L2 | ADR-0011 | `design/*.html`、`implementation/*.html`、`index.html` | funnyddq |
