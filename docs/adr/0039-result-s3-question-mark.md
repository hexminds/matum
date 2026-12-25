---
title: Result 推广 S3：? 错误传播（后缀 ? 运算符、Err 早退与 defer LIFO）
adr_id: ADR-0039
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: false
---

# ADR-0039 Result 推广 S3：? 错误传播（后缀 ? 运算符、Err 早退与 defer LIFO）

## 状态

`Accepted`（2026-12-23 用户确认 S3 切片并按 ADR-0036 决策 3 的既定形态落地，L3）

本 ADR 是 ADR-0036 切片分解中的 **S3 实现切片**：在带负载枚举（ADR-0037）与 `match`（ADR-0038）之上新增后缀 `?` 运算符，实现「`Ok` 取负载继续、`Err` 按 `defer` LIFO 早退返回」的错误传播。对应需求 FR-34 的 S3 部分，属 L3 变更（新增运算符 token、AST 节点与双前端语义）。

**边界**：本 ADR **不含** `Result` 迁 `core`（S4）、**不含** `src/lib/alloc.mtm` 改动、**不含** 错误码枚举化与全库迁移、**不含** 闭包/高阶函数/动态分派（ADR-0036 约束）、**不含** `panic`/`!` 类型。存量 tagless enum、带负载枚举构造与 `match` 行为不变。

**扩展（ADR-0048，2026-12-25 批准）**：S3 中「`?` 的 `Ok`/`Err` 负载仅限标量」的限制由 ADR-0048 解除（`TYPE_STRUCT` / `TYPE_ENUM` 负载可经 `?` 传播，`Ok` 取负载字段地址、`Err` 整块复制早退）；形状识别、`defer` LIFO、`#[must_use]` 与其余决策继续有效，本 ADR 不标 `Superseded`。

## 背景

以下为已核实事实，不含结论：

1. ADR-0036 决策 3 已冻结 S3 语义边界：新增后缀 `?` 运算符，仅作用于 `Result(T,E)`（按 `Ok`/`Err` 变体名约定识别）；`Ok(v)` 取 `v`；`Err(e)` 执行作用域内已注册 `defer`（LIFO）后早退返回 `Err(e)`；零成本降级为条件分支，无 unwinding、无 `.eh_frame`、无运行时 helper；`?` 与 `#[must_use]` 正交——`?` 消费 `Result` 不触发 `must_use` 丢弃诊断。
2. ADR-0037（S1）已落地带负载枚举：判别位 `i32` 偏移 0 + 负载联合布局（`payload_offset` + 各负载按对齐递增），变体判别值沿用默认递增（`Ok`=0、`Err`=1）或 `= int` 显式指定。
3. ADR-0038（S2）已落地 `match`：变体模式 + 标量负载绑定 + 穷尽性检查；S2 把「聚合负载绑定/聚合臂结果」排除在切片外。S3 的 `?` 消费负载与 S2 的绑定读取共用同一套判别位/负载布局读取规则。
4. `Result(T,E)` 当前仍为 `src/lib/alloc.mtm` 中的 **struct 别名**（`struct { ok: T; error: E; }`），升级为带负载枚举归 S4。S3 的 `?` 按**变体名约定**识别，不查找任何特定模块符号，因此 S3 **不依赖、不触碰** `alloc.mtm`；测试用本地定义的 `enum Result(T,E) { Ok(T), Err(E) }` 即可。
5. 现有 `defer`（TC-0045，已落地）：`defer <stmt>` / `defer { ... }`，在正常块退出与早退 `return` 时按 LIFO 执行；早退 `return` 先求值返回表达式、再运行 `defer`；`defer` 内禁止 `return`、禁止跳出的 `break`/`continue`。
6. 现有 `#[must_use]`（TC-0048，已落地）+ `let _ = expr;` 显式丢弃，承接「错误不可静默丢弃」；`?` 消费 `Result` 不触发 `must_use` 丢弃诊断（ADR-0036 决策 3）。
7. 双前端 tokens 均无 `?` 运算符；matum 无三元 `?:`，`?` 无词法歧义。C11 词法器按单字符 token 处理，L2 需在 `lexer.mtm` 新增识别。
8. `?` 早退返回的是 `Result(_, E)`，其中 `E` 为被传播错误类型；S4 错误码枚举化落地后 `E` 通常为小整数错误码枚举，S3 只约束 `?` 的形状识别与类型一致性，不依赖 S4 的 `core` 错误码。

## 约束

- I-02：`?` 的降级在语义/`irgen` 阶段一次完成，只表现为既有控制流（读判别位 → 比较 → 分支 → 读负载 → 早退返回），不引入新 IR 指令、无寄存器名/助记符/方言文本。
- I-03：`Result` 形状识别、类型一致性、判别位比较、`defer` 展开只在 irgen（C11）/ codegen（L2）发生一次，发射阶段不二次推断。
- I-05：C11 与 L2 实现相同语法、相同语义、相同诊断文案；固定点 12 模块 SHA256 一致。
- I-06：正例 + `compile_error` 负例（断言诊断文案片段）。
- 不新增 IR 指令；不引入堆分配/RTTI/虚表；不改 tagless enum 与 S1/S2 已落地行为；不改 `alloc.mtm`。
- `?` 的判别位比较用枚举注册表中的**实际判别值**（`Err` 变体的 `variant_values`），不硬编码为 1。
- 确定性：判别值比较、`defer` 执行顺序、诊断顺序仅依赖源码顺序与 `defer` 注册顺序。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| 后缀 `?` 作用于**任意表达式**（变量/调用/`match` 结果/嵌套） | 消除「调用即传播」的样板；与 next-gen §3.6 蓝图一致 | 需把 scrutinee 求值到隐藏临时槽再读判别位，比 S2 的「变量 scrutinee」多一步临时槽管理 | **采纳** |
| `?` 只作用于变量标识符（与 S2 `match` 一致） | 实现最简 | 无法直接写 `alloc_raw(...)?`，每个传播点都要先 `let r = ...;` 再 `r?`，样板代码爆炸，违背「Fallible by Default」 | 拒绝 |
| 硬编码 `Result` 模块符号识别（查 `core`/`alloc` 的 `Result`） | 识别精确 | 依赖 S4 迁移前置，S3 无法独立落地；与 ADR-0036「按 Ok/Err 变体名约定识别」冲突 | 拒绝 |
| 泛化到任意带负载枚举（不要求 Ok/Err 约定） | 表达力更大 | 无明确早退形状（哪个变体是错误？），与 ADR-0036 冻结语义冲突，`?` 语义失焦 | 拒绝 |

## 决策

1. **词法**：新增后缀单字符 token `?`（C11 `TOK_QUESTION` / L2 `TK_QUESTION`）。无 `?:`，无歧义。

2. **语法**：`postfix ?` 绑定到完整后缀表达式链（`f()?`、`x.field?` 分别按 `(f())?`、`(x.field)?` 解析），优先级高于所有二元运算符。`expr?` 是**表达式**，可用在 `let` 初始化、赋值右侧、`return`、调用实参、二元表达式等任意表达式位置；其类型为 `Ok` 负载类型 `T`。

3. **`Result` 形状识别（变体名约定，继承 ADR-0036 拍板点 3）**：`expr?` 要求 `expr` 的静态类型为「带负载枚举，且变体集恰为 `{Ok, Err}`（顺序无关），各变体恰好 1 个负载」。记 `T` 为 `Ok` 负载类型、`E` 为 `Err` 负载类型。不满足时报 `'?' operator requires a Result type`。

4. **函数返回类型约束**：`?` 只允许出现在返回类型为「同形状 `Result(_, E_fn)`」的函数体内（`E_fn` 为该函数 `Err` 变体负载类型）：
   - 当前函数返回类型非 `Result` 形状 → `'?' can only be used in a function returning a Result`
   - 返回类型为 `Result` 形状但 `E` ≠ `E_fn` → `'?' cannot propagate error '<E>' into function returning '<E_fn>'`

5. **标量约束（对齐 S2）**：S3 约束 `T` 与 `E` 均为标量（定宽整数、bool、char、f32/f64、指针/引用/函数指针）；任一为聚合（struct/enum/String）报 `'?' on aggregate payload is not supported`。聚合 `Result` 由后续 ADR 扩展（同 S2 复审触发）。

6. **降级（C11 irgen / L2 codegen，纯控制流，不新增 IR）**：
   - 求值 scrutinee 表达式 → 写入隐藏临时槽（`Result` 类型）。
   - 读偏移 0 的 `i32` 判别位；与 `Err` 变体的实际判别值比较：
     - **等于**：按负载联合布局读 `Err` 负载 `e`；构造返回 `Err(e)`（判别位 + 负载写函数返回槽）；按 LIFO 运行作用域内已注册 `defer`（复用 TC-0045 早退 `return` 路径：**先确定返回值，再跑 `defer`**）；跳函数 epilogue 返回。
     - **不等于（即 `Ok`）**：读 `Ok` 负载 `v`，作为 `?` 表达式的结果值，继续执行。
   - 形状校验已保证变体集恰为 `{Ok, Err}`，判别值只可能是二者之一，不生成额外兜底分支。

7. **`defer` 交互**：`?` 早退与 `return` 早退共用同一套 `defer` LIFO 展开；`?` 出现在 `defer` 块内报 `'?' is not allowed inside a defer block`（与 `return` 在 `defer` 内被禁止同理）。

8. **`#[must_use]` 正交（继承 ADR-0036）**：`expr?` 消费 `Result` 不触发 `must_use` 丢弃诊断；`?` 表达式的结果值 `v` 自身若被丢弃仍按既有 `must_use` 规则处理（与本 ADR 无关）。

9. **诊断文案（双前端逐字一致）**：
   - `'?' operator requires a Result type`
   - `'?' can only be used in a function returning a Result`
   - `'?' cannot propagate error '<E>' into function returning '<E_fn>'`
   - `'?' on aggregate payload is not supported`
   - `'?' is not allowed inside a defer block`

10. **目标差异**：C11 后端由 IR 驱动，`?` 降级为既有 IR 操作，8086 IR 后端理论可用（不新增目标代码）；L2 自举前端的 8086-rom 直出后端（`backend_8086.mtm`）S3 不实现 `?`，遇到 `AST_QUESTION` 报 `'?' is not supported on target 8086-rom`。

## 理由

`?` 是带负载枚举错误传播的唯一零样板入口：`match`（S2）可以手动传播，但每个调用点都要「判 tag → 绑负载 → 构造返回」，样板代码爆炸；`?` 把「`Ok` 继续、`Err` 早退」固化为一条后缀运算符，且复用已落地的 `defer` LIFO 与 `must_use`，不引入任何新运行时概念（无 unwinding、无 helper）。按变体名约定识别（而非硬编码符号）让 S3 独立于 S4 迁移、可独立落地验收。标量约束与 S2 对齐，把聚合 `Result` 的 sret/复制复杂度推迟到有真实消费方时再开 ADR，保持本切片最小、可确定性验证。

## 后果

- **正**：`Result` 的 `Err` 早退零样板、零成本；`defer` LIFO 与 `must_use` 正交复用；为 S4 全库迁移提供传播前置能力。
- **负**：`?` 把 `Ok`/`Err` 变体名固化为语言约定（未来改形状需新 ADR）；S3 仅支持标量 `Result` 与标量返回；`?` 只能在返回 `Result` 的函数体内使用；L2 8086 直出后端不支持 `?`。
- **中性**：不改变既有枚举构造、布局、`match` 语义与任何存量 API；`alloc.mtm` 的 `Result` 仍为 struct 别名直至 S4。

## 验收标准

- C11 与 L2 双前端新增 `tests/generics/` 正例：`Ok` 路径取负载继续、`Err` 路径早退返回 `Err(e)` 且 `defer` LIFO 执行、`?` 嵌套在调用/`return` 中、泛型 `Result(T,E)` 上 `?`、`?` 与 `match` 混用消费、`?` 结果继续参与运算。
- 新增 `compile_error` 负例覆盖：非 `Result` 形状表达式上 `?`、非 `Result` 返回函数内使用 `?`、`E` 类型不匹配、聚合负载 `?`、`defer` 块内 `?`。
- 存量 `generics`/`datatypes`（含 `allocator` 相关）零回归；L2 固定点 12 模块 SHA256 一致；`verify.ps1 -Bootstrap` 全绿。
- 文档门禁通过，本 ADR 初始版本 0.1。

## 复审触发条件

- S4 `Result` 迁 `core` 或全库迁移需要 `?` 支持聚合负载（如 `String`/结构体错误）时，新开 ADR 扩展本切片边界。
- 需要为 `?` 生成跳转表、纳入 SSA 双发射，或引入 `panic`/`!` 类型时，按 L2/L3 新开 ADR。
- `?` 早退与 `defer` 展开顺序无法在 irgen/codegen 一次性确定（双前端行为不一致）——暂停实施并复审 S3（ADR-0036 已点名的可证伪风险）。

## FR/NFR 关联

| 需求 | 关系 | 说明 |
| --- | --- | --- |
| FR-34 | 部分实现（S3 落地） | S1 带负载枚举、S2 `match` 已落地；S3 `?` 本切片交付；S4 `Result` 迁 `core` + 错误码枚举化待后续 |
| FR-12 | 关联 | tagless enum 行为不变；`?` 只消费带负载枚举的 Ok/Err 形状 |
| FR-13 | 关联 | `?` 早退改变函数控制流，复用既有函数返回与调用约定 |
| NFR-01 | 满足 | 判别值/分支/诊断由源码与枚举注册顺序确定 |