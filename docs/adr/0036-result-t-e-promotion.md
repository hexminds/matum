---
title: Result(T,E) 推广（阶段二）：带负载枚举、模式匹配与 `?` 错误传播
adr_id: ADR-0036
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-23
source_of_truth: false
---

# ADR-0036 Result(T,E) 推广（阶段二）：带负载枚举、模式匹配与 `?` 错误传播

## 状态

`Accepted`（2026-12-22 批准，L3；用户同日确认三个拍板点 A/A/A 与切片顺序 S1→S4；2026-12-23 用户确认 S1 边界调整：S1 只做带负载枚举能力，Result 迁移并入 S4）

本 ADR 是 ADR-0034 决策 3 与 ADR-0035 复审触发条件所指向的「`Result(T,E)` 推广」切片。ADR-0034 已把 `Result` 的最小形状（`type Result(T,E) = struct { ok: T; error: E; }`）作为 trait 签名占位落地；本 ADR 定义**阶段二**：把 `Result(T,E)` 从无 tag 的 struct 升级为带判别位的带负载枚举，并落地消费它的模式匹配与 `?` 传播语法。对应需求 FR-33 的「未实现」面，属 L3 变更（扩展 `enum` 语义 + 新增 `match` 关键字 + 新增 `?` 运算符）。

本 ADR 是**上位契约**：冻结语义边界、切片分解与依赖顺序，不冻结具体 token 序列。每个切片的具体语法由该切片的独立 ADR / 任务卡定稿（与 ADR-0034 → ADR-0035 的关系一致）。

## 背景

以下为已核实事实，不含结论：

1. ADR-0034（Accepted，0.3）决策 3 规定 trait 方法返回参数化 `Result(T,E)`，采用 ADR-0028 决策 2 允许的 `type Result(T,E) = struct { ok: T; error: E; }` 形式（非 enum、无模式匹配），并明确「`Result` 的推广与错误码枚举化由独立 ADR 定义，不在本 ADR 重复定义」。
2. ADR-0035（Accepted，0.5）复审触发条件写明「错误码 `i32` 占位无法满足调用方的区分需求——启动 `Result(T,E)` 推广 ADR」。当前 `Allocator` trait 的错误码为 `i32` 占位。
3. 2026-12-21 八题交互式评审第 6 题（`.workbuddy/memory/2026-12-21.md`）：错误模型选 A 分两阶段——阶段一最小 `Result` struct 只给 trait 与新 API 用、老库函数不动；**阶段二待 `?`/模式匹配落地后全量迁移**。并注明「matum 无 ADT/模式匹配/enum payload，Result 实为带类型参数的 struct」。
4. 现有 `enum`（FR-12，已落地）：tagless C 风格，`enum Name { A, B = 3 }`，变体按 4 字节有符号整数表示，`Color::RED` 访问、`to_number` 转整数。**无 payload、无判别联合**。
5. 现有 `#[must_use]`（TC-0048，已落地）+ `let _ = expr;` 显式丢弃，可承接「错误不可静默丢弃」的强制。
6. 现有 `defer`（TC-0045，已落地）确定性清理，可承接 `?` 早退时的 LIFO 语义。
7. 双前端 tokens 均无 `match` 关键字、无 `?` 运算符；`enum` 已作为关键字存在（扩展其语义即可，无需新增 `enum` 关键字）。
8. next-gen-architecture.md §3.6（Draft，目标态）蓝图：`enum Result(T, E) { Ok(T), Err(E) }` + 后缀 `?` + `#[must_use]` + zero-cost niche optimization。该蓝图标注「未替代当前实现」。
9. ADR-0030（Accepted）三层标准库：`core` 层提供 `Result`（next-gen 蓝图）；当前 `Result(T,E)` 别名落在 `src/lib/alloc.mtm`，需随推广迁到 `core` 层。
10. ADR-0026（Accepted）受限函数指针：matum 无闭包 / 高阶函数，故 `.map_err`/`and_then` 等组合子式错误传播在现行语言能力下**不可行**。

## 约束

- I-01：编译管线单向；enum payload 布局、`match` 展开、`?` 降级全部在 `irgen` 完成，不得引入 `backend → irgen` 反向依赖。
- I-02：`src/ir/` 与平台无关；tag 判别、变体选择、`?` 早退在 IR 中只表现为既有控制流（比较/分支/跳转），不得出现寄存器名、汇编助记符、方言文本。
- I-03：变体判别、模式匹配、`?` 降级只在 `irgen` 发生一次，发射阶段不二次推断。
- I-05：C11 与 L2 自举前端同步实现，根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致。
- I-06：每个能力须有正例与 `compile_error` 负例，负例断言诊断文案片段。
- I-10：语言行为 / 类型系统变更属 L3，须本 ADR `Accepted` + 用户显式批准 + 任务卡后才可改代码。
- I-11：能力须可追到 FR-33（或新增 FR）/ 设计 / 本 ADR / 模块 / 测试。
- 语法骨架保持（ADR-0034 约束）：圆括号类型实参、`pointer(T)`、`dereference(p)`、`ref(T)`；不引入尖括号、`ptr`、`p.*`、`[]T`、`using`。
- 不引入闭包 / 高阶函数 / 组合子（ADR-0026 边界）；错误传播只走 `match` 与 `?`。
- 8086-rom：enum payload、`match`、`?` 均为纯降级（无运行时 helper、无虚表），目标无关，应照常可用；但变体 payload 为 `String`/`pointer` 时仍受 FR-28 既有拒绝约束，不新增 16 位分配器 / 堆能力。
- 不引入运行期动态分派 / 虚表（ADR-0028 约束继续有效，与本 ADR 无关但不得被本 ADR 突破）。

## 备选方案（三个拍板点）

### 拍板点 1：`Result(T,E)` 的表示形态

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳）扩展现有 `enum` 支持带负载变体（判别联合 / tagged union）：`enum Result(T,E) { Ok(T), Err(E) }` | 与 next-gen §3.6 蓝图一致；引入判别位，消费方只能经 `match` 安全解构；复用既有 `enum` 关键字与注册表，改动面小于新增关键字；`Result` 由「无 tag struct」升级为「带 tag 联合」，消除 ADR-0034 负面后果点名的「忘查 tag 读未初始化字段」 | 需扩展 `enum` 解析与布局（tag + 变体 payload 排布）；双前端与固定点需重做；`Result(T,E)` 的 Ok/Err 变体名成为约定 | 采纳 |
| B：保持 tagless enum，`Result` 继续用 struct + 手动判 `ok`/`error` | 改动最小 | 无判别位，消费方忘记检查仍读到未初始化字段（ADR-0034 已点名）；`?` 无稳定形状可依；等于不推广 | 否决，理由：不解决本 ADR 要解决的问题 |
| C：新增独立 `union` 关键字（untagged union）+ 手动 tag | 表达力与 C union 对齐 | 无判别位、无安全解构，把类型不安全重新引入；新增关键字成本高 | 否决，理由：untagged union 不提供判别与穷尽性检查，与本 ADR 目标相悖 |

### 拍板点 2：解构语法

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳）新增 `match` 关键字 + 变体模式 `Ok(v) => ...`，带穷尽性检查（所有变体覆盖或 `_` 通配） | next-gen 蓝图已用 `match`；穷尽性检查保证解构安全；变量绑定直接给出 payload | 新增关键字与模式语法；双前端解析器与 irgen 展开均要动 | 采纳 |
| B：不做 `match`，用 `if r.is_ok()` + 访问器 | 零新语法 | 回到 tag 手动检查时代，无法保证安全解构；`?` 需要模式；与「消费方只能安全解构」的目标冲突 | 否决，理由：不提供安全解构与穷尽性保证 |
| C：命名改用 `switch`/`when` 等 | 语义相同 | `switch` 暗示 C 式整数值匹配，与变体解构语义不符；next-gen 蓝图已固定 `match` 术语 | 否决，理由：术语与蓝图不一致 |

### 拍板点 3：`?` 运算符与错误传播

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳）新增后缀 `?` 运算符，作用于 `Result(T,E)`：`Ok` 时取 payload，`Err` 时按 `defer` LIFO 执行后早退返回 `Err`；零成本降级为条件分支 | next-gen §3.6 明确项；无 unwinding、无 `.eh_frame`；与现有 `defer` 语义一致；样板代码最少 | 新增运算符 token；需在 `irgen` 定义早退与 defer 展开顺序；`Result` 的 Ok/Err 形状成为 `?` 识别的约定 | 采纳 |
| B：不做 `?`，只用 `match` + 手动传播 | 零新运算符 | 每个调用点样板代码爆炸，违反「Fallible by Default」目标；next-gen 蓝图明确要求 `?` | 否决，理由：ergonomics 不达标，且与本 ADR 要兑现的蓝图不符 |
| C：用 `.map_err`/`and_then` 组合子替代 `?` | 表达力强 | matum 无闭包 / 高阶函数（ADR-0026），组合子不可行；引入闭包是另一项 L3 且超出范围 | 否决，理由：与 ADR-0026 边界冲突，超范围 |

## 决策

采纳三个拍板点的 A 方案。本 ADR 冻结以下语义边界与切片分解：

1. **表示形态**：扩展 `enum` 支持带负载变体（判别联合）。`Result(T,E)` 定义为带负载枚举 `enum Result(T,E) { Ok(T), Err(E) }`，引入判别位（tag），消费方只能经 `match`/`?` 安全解构。`Result(T,E)` 归 `core` 层（ADR-0030），从 `alloc.mtm` 的 struct 别名迁出。现有 tagless enum（FR-12）语义不变，带负载是**扩展**而非替换。
2. **解构语法**：新增 `match` 关键字，形式为 `match <expr> { <Variant>(<bind>)? => <expr>, _ => <expr> }`（具体 token 序列由 S2 切片 ADR 定稿），带穷尽性检查：未覆盖所有变体且无 `_` 通配报 `compile_error`。
3. **`?` 传播**：新增后缀 `?` 运算符，仅作用于 `Result(T,E)`（按 Ok/Err 变体名约定识别）。`Ok(v)` 取 `v`；`Err(e)` 执行作用域内已注册 `defer`（LIFO）后早退返回 `Err(e)`。零成本降级为条件分支，无 unwinding、无 `.eh_frame`、无运行时 helper。`?` 与 `#[must_use]` 正交：`?` 消费 `Result` 不触发 `must_use` 丢弃诊断。
4. **切片分解与依赖顺序**（每个切片为独立 L3，须各自任务卡 + 正例/负例 + 双前端 + 固定点）：
   - **S1 带负载枚举**：`enum` 支持泛型参数 + `Variant(T)` payload、判别位布局、变体构造表达式 `Enum::Variant(x)`。前置：无。**不含** `Result` 迁移与 `alloc.mtm` 改动（2026-12-23 调整）。
   - **S2 模式匹配 `match`**：`match` 关键字、变体模式、变量绑定、穷尽性检查。前置：S1。
   - **S3 `?` 运算符**：后缀 `?`、Err 早退 + `defer` LIFO、`must_use` 正交性。前置：S1 + S2。
   - **S4 错误码枚举化 + 全库迁移**：定义 `core` 错误码枚举（替换 `i32` 占位），`Result(T,E)` 迁到 `core` 层（含 `alloc.mtm` 别名迁移），`alloc`/`memory`/`buffer` 等层错误返回 API 从 `i32`/null 迁到 `Result(T, Error)`。前置：S1 + S2 + S3。
5. **边界与禁止项**：不引入闭包/高阶函数/`.map_err` 组合子；不引入动态擦除（与 ADR-0028 无关，维持现状）；不引入 `panic`/`!` 类型（非本 ADR 范围，另开 ADR）；不把 tagless enum 替换为带负载；不改变 `new`/`delete` 现行 lowering。

## 理由

- **对齐 next-gen 蓝图而非另起机制**：`enum Result(T,E) { Ok(T), Err(E) }` + `match` + `?` 是 next-gen §3.6 已写的目标态；本 ADR 是把它拆成可回滚的切片落地，而非发明新模型。
- **否决「保持 struct」的依据**：ADR-0034 负面后果已点名「调用方忘记检查 tag 仍会读到未初始化字段，Fallible by Default 在阶段二语法糖落地前只停留在结构层」；带负载枚举 + 穷尽性 `match` 正是关闭该负面后果的最小机制。
- **复用既有资产而非重造**：`enum` 关键字、`#[must_use]`、`defer` 均已落地，本 ADR 只做扩展与接线；`?` 早退可直接复用 `defer` 的 LIFO 清理，`must_use` 承接「不可静默丢弃」。
- **否决组合子的依据**：ADR-0026 只给了受限函数指针、无闭包，`.map_err` 需要闭包，是本 ADR 范围外的另一项 L3；`?` 是零新概念的最小解。
- **可证伪**：若实测发现「带负载 enum 布局与 sret / 泛型单态化冲突」或「`?` 早退与 `defer` 展开顺序无法在 irgen 一次确定」，对应切片方案即失败，须停手复审。

## 后果

- **正面**：
  - `Result(T,E)` 从无 tag struct 升级为判别联合，错误不可静默丢弃、只能安全解构，关闭 ADR-0034 的负面后果。
  - `?` 提供零成本错误传播，无 unwinding，与 freestanding / 无堆目标兼容。
  - 带负载枚举是通用能力，除 `Result` 外可承载 Option 等其它求和类型。
- **负面**（必填）：
  - 新增 `match` 关键字与 `?` 运算符、扩展 `enum` 语义，双前端 lexer/parser/AST/irgen 均要动，是本轮成本最高的语言切片族。
  - `Result(T,E)` 从 `alloc.mtm` 迁到 `core` 层，存量 `tests/allocator/` 与 `src/lib/alloc.mtm` 需迁移，固定点需重做。
  - `?` 把 Ok/Err 变体名固化为语言约定，未来变更形状需新 ADR。
  - 全库迁移（S4）涉及多个 lib 模块与存量用例的批量改动，跨模块与跨单元单态化（BUG-031/032 同类边界）是已知高风险区。
- **中性 / 后续义务**：
  - 本 ADR `Accepted` 后须同步：新增/更新需求行（FR-33 补充、或新增 FR-34 错误处理）、`07-traceability.md`、`05-high-level-design.md`、`06-low-level-design.md`、`02-glossary.md`、`03-requirements.md`、ADR-README 索引与 `00-index`（各 +0.1）。
  - 每个切片（S1～S4）须各自任务卡 + 正例/负例 + 双前端 + 固定点验收；切片 ADR（如 S1 的具体 token 序列）按 ADR-0035 模式另开。
  - `panic` / `!` 类型、动态擦除复审、借用检查器为**本 ADR 范围外**的后续独立 ADR。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 是 | enum 布局、match 展开、`?` 降级限定在 `irgen`，不得引入 `backend → irgen` 反向依赖 |
| I-02 | 是 | tag 判别/变体选择/早退在 IR 中只表现为既有控制流，无寄存器名/助记符/方言文本 |
| I-03 | 是 | 变体判别、模式匹配、`?` 降级只在 irgen 发生一次 |
| I-04 | 否 | 不改变外部汇编器/链接器出口 |
| I-05 | 是 | 双前端同步实现，固定点 12 模块 SHA256 一致 |
| I-06 | 是 | 每个能力配正例 + `compile_error` 负例（断言诊断片段） |
| I-07 | 是 | 本 ADR 已 `Accepted` 前设计/追踪文档标注目标态，不得写成既有能力 |
| I-08 | 是 | 本文件新增即 0.1；索引与 00-index 同步升版 +0.1 |
| I-09 | 否 | 不涉及生成物 |
| I-10 | 是 | 本 ADR 即为 L3 变更的授权记录；具体语法/代码仍由切片 ADR + 任务卡授权 |
| I-11 | 是 | 可追到 FR-33（或新增 FR）/ 设计 / 本 ADR / 切片模块 / 测试 |
| I-12 | 否 | 平台代码边界不变 |

## 复审触发条件

- 带负载 enum 的布局与 sret / 泛型单态化实例符号冲突，且无法在 irgen 一致消解——停手复审 S1。
- `?` 早退与 `defer` 展开顺序无法在 irgen 一次性确定（双前端行为不一致）——暂停实施并复审 S3。
- 双前端固定点连续两次失败且定位到 `match`/`?`/enum payload 差异——暂停实施并复审对应切片。
- 出现需要跨模块泛型 `Result(T,E)` 作为公开接口、且单态化实例数超出容忍阈值——复审是否引入实例去重或动态擦除（后者须先复审 ADR-0028）。
- 出现需要 `panic`/`!` 类型或闭包式错误处理的消费方——另开独立 ADR，不在此扩权。

## 关联

- 需求：FR-33（显式分配器契约，`Result(T,E)` 推广为其未实现面）、FR-12（`enum`，本 ADR 扩展其语义）、FR-13（函数与调用约定）、FR-31（单态化泛型）
- 文档：`design/next-gen-architecture.md` §3.6（错误处理蓝图，Draft）、`05-high-level-design.md`、`06-low-level-design.md`、`02-glossary.md`、`03-requirements.md`
- ADR：ADR-0026（受限函数指针，组合子不可行依据）、ADR-0028（单态化泛型，语法基线）、ADR-0030（三层 stdlib，`core` 层落点）、ADR-0032（unsafe 边界）、ADR-0033（引用类型）、ADR-0034（本 ADR 的上位契约）、ADR-0035（第一刀，`i32` 占位来源）
- 追踪矩阵：`07-traceability.md` FR-33 行（`Result(T,E)` 推广由「未实现」转「部分/已覆盖」）
- 任务卡：S1～S4 各切片任务卡（本 ADR 批准后按依赖顺序逐项建立）
