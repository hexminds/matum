---
title: Result 推广 S2：match 模式匹配（变体解构、绑定与穷尽性检查）
adr_id: ADR-0038
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: false
---

# ADR-0038 Result 推广 S2：match 模式匹配（变体解构、绑定与穷尽性检查）

## 状态

`Accepted`（2026-12-23 用户选定 S2 切片并批准按 ADR-0036 决策 2 的既定形态落地，L3）

本 ADR 是 ADR-0036 切片分解中的 **S2 实现切片**：为带负载枚举（ADR-0037）增加 `match` 表达式，支持变体模式、可选负载绑定、通配符 `_` 与穷尽性检查。对应需求 FR-34 的 S2 部分，属 L3 变更（新增关键字 `match`、新运算符 `=>`、AST 新节点与双前端语义）。

**边界**：本 ADR **不含** `Result` 迁 `core`（S4）、**不含** `src/lib/alloc.mtm` 改动、**不含** `?`（S3）、**不含** 闭包/高阶函数/动态分派（ADR-0036 约束）。存量 tagless enum 与带负载枚举构造行为不变。

**扩展（ADR-0048，2026-12-25 批准）**：S2 中「`match` 聚合负载绑定与聚合臂结果仅限标量」的限制由 ADR-0048 解除（`TYPE_STRUCT` / `TYPE_ENUM` 可作为负载被绑定与作为臂结果）；语法、穷尽性、`defer` LIFO 与其余决策继续有效，本 ADR 不标 `Superseded`。

## 背景

- ADR-0037（S1）已落地带负载枚举：判别位 `i32` + 负载联合布局，`Enum::Variant(args)` 构造，泛型 enum 单态化；S1 **不提供负载读取语法**，负载必须经 S2 `match` 消费。
- ADR-0036 决策 2 已冻结 S2 语法骨架：`match <expr> { <Variant>(<bind>)? => <expr>, _ => <expr> }`，无 `_` 时缺变体必须 `compile_error`。
- 当前双前端均无 `match` 关键字、无 `=>` token、无 match AST 节点；L2 自举源码 `compiler/src/codegen_x64.mtm` 有局部变量名为 `match`，引入关键字前须改名。
- C11 与 L2 的 enum 运行时表示一致（判别位偏移 0，负载偏移/对齐规则一致）；`match` 可完全降级为既有 IR/汇编分支与标量读写，无需新 IR 指令，也不引入 RTTI/虚表/堆。

### 语言谱系与业界先例

`match` 表达式并非本语言独创，而是继承自 ML 家族的成熟机制，本切片的语法与语义选择有明确的业界参照：

- **起源**：模式匹配思想最早由 ML 奠定——ISWIM（Peter Landin，1966）的 `where` 子句已含构造子解构雏形；Hope（1978）首次系统化实现代数数据类型（ADT）的构造子模式匹配；Standard ML（SML，1984）以 `case … of` 定型，成为后续几乎所有语言中模式匹配的范本。
- **`match` 关键词**：直接来源是 Caml/OCaml 的 `match … with`（Caml 1985，OCaml 1996）。
- **现代生态**：OCaml/F#/Haskell/Scala/Rust/Python（3.10+）/Erlang/Elixir 将模式匹配作为一等公民并附带穷尽性检查；Swift/Zig/C#/Java/Kotlin（`when`）以增强版 `switch` 提供等价能力；JavaScript/TypeScript（提案尚在早期）/C/C++ 基本无原生支持。
- **本切片定位**：matum 的 `match`（`=>` 分隔臂、枚举穷尽性、标量负载绑定、臂结果类型一致检查）在形态上最接近 Rust/Swift 一线，属系统语言当前主流的模式匹配形态。S2 的「负载与臂结果仅限标量」约束，是为在零新增 IR 指令的前提下纯降级到既有分支与标量读写；待 S3 `?` 或 S4 `Result` 迁移需要聚合负载/聚合结果时再扩展（见「复审触发条件」）。

## 约束

- I-02：编译期确定分支与布局，无运行期类型信息。
- I-03：语义只解析一次；穷尽性、模式合法性、臂类型在 irgen/codegen 一次检查。
- I-05：C11 与 L2 实现相同语法、相同语义、相同诊断文案；固定点 12 模块 SHA256 一致。
- I-06：正例 + `compile_error` 负例（断言诊断文案）。
- 不新增 IR 指令；不引入堆分配；不改 tagless enum 行为；不改 `alloc.mtm`。
- 确定性：分支顺序、标签分配、诊断顺序仅依赖源码顺序。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| `match` 表达式 + 链式判别位比较 | 纯降级到既有分支 IR，零新指令，可直接复用 S1 布局 | 生成线性比较链（O(变体数)），S2 规模足够 | **采纳** |
| 跳转表 | 变体多时更快 | 需新 IR/数据表、8086 支持复杂、S2 不需要 | 拒绝 |
| `match` 仅作语句 | 实现简单 | `Result` 消费力弱（无法直接用于返回/赋值），ADR-0036 已冻结为表达式 | 拒绝 |
| 仅支持 `_` 通配不解构 | 更简单 | 负载不可读，S2 失去意义 | 拒绝 |

## 决策

1. **词法**：新增关键字 `match`；新增两字符运算符 token `=>`（`TOK_FATARROW` / `TK_FATARROW`）。`_` 仍为标识符，在模式位置识别为通配符。L2 自举源码中与原关键字冲突的局部变量改名。

2. **语法**：
   ```
   match_expr := 'match' IDENT '{' arm (',' arm)* [',']? '}'
   arm        := '_' [ '(' binding (',' binding)* ')' ] '=>' expr
               | IDENT [ '(' binding (',' binding)* ')' ] '=>' expr
   binding    := IDENT | '_'
   ```
   - `match` 是**表达式**，可用在 `let` 初始化、赋值右侧、`return`、调用实参、二元表达式等任意表达式位置。
   - 单独作语句时写 `match x { ... };`（后接分号），解析为表达式语句，结果丢弃。
   - 臂定量以表达式为体（无块表达式、无 guard、无嵌套模式、无字面量模式）。
   - 允许尾随逗号；`Variant()` 空括号等价于 `Variant`（0 绑定）。

3. ** scrutinee（被匹配表达式）**：S2 限定为**枚举类型的变量标识符**（局部变量、全局变量或枚举类型参数；非标识符表达式或非枚举变量报 `match requires an enum variable`）。tagless 枚举与带负载枚举均可匹配。

4. **模式与绑定**：
   - 变体模式必须属于 scrutinee 枚举类型；未知变体报 `enum '<E>' has no variant '<V>'`。
   - 同一变体不得出现两次：`duplicate match arm for variant '<E>::<V>'`。
   - 绑定个数必须等于该变体负载个数：`enum variant '<E>::<V>' expects <N> binding(s), got <M>`。
   - 同一模式内绑定名不得重复：`duplicate binding '<B>' in match arm`。
   - `_` 通配臂必须最后且无绑定：`wildcard arm must be last in match` / `wildcard arm cannot have bindings`。
   - 绑定名 `_` 表示忽略对应负载（仍计入绑定个数）。
   - S2 绑定负载/臂结果类型限定为**标量**（定宽整数、bool、char、f32/f64、指针/引用/函数指针）；聚合负载（struct/enum/String）绑定或聚合臂结果报 `match binding of aggregate payload is not supported` / `match arm result type must be scalar`。
   - 无 `_` 时必须覆盖全部变体：`non-exhaustive match: missing variant '<E>::<V>'`（报第一个缺失变体）。
   - 空 match 报 `match requires at least one arm`。

5. **类型规则**：
   - 所有臂结果类型必须一致；若全部为整数类（含 bool/char），取字节宽度最大的类型为结果类型，其余臂按既有整数转换规则扩宽/截断；否则类型不等报 `match arm type mismatch: expected '<T>', got '<T2>'`（`<T>` 为已对齐的结果类型名）。
   - `match` 表达式类型即臂结果类型；绑定类型即对应负载类型。

6. **降级**：在 irgen（C11）/ codegen（L2）内做纯降级，不新增 IR：
   - 取 scrutinee 变量地址，读偏移 0 的 `i32` 判别位到临时槽/寄存器；
   - 按源码臂顺序逐个比较判别值与变体判别值，不匹配跳到下一臂标签；匹配则按负载联合布局（`payload_offset` + 各负载按对齐递增）从 scrutinee 读取负载到隐藏绑定局部，求值臂表达式，写入隐藏结果槽，跳结束标签；
   - `_` 臂直接求值；结束后从结果槽载入结果（整数/指针在 `rax`，浮点在 `xmm0`）。
   - 绑定局部使用唯一隐藏名并仅在臂内可见，匹配结束后不可见；同名绑定跨臂按各自负载类型独立处理。
   - 控制流仅使用既有标签/条件跳转/存储/加载；不做 SSA 双发射（与 defer/asm 同类，`--ssa` 下不保证 match 子集的 SSA 形式）。

7. **诊断文案（双前端逐字一致）**：
   - `match requires an enum variable`
   - `match requires at least one arm`
   - `wildcard arm must be last in match`
   - `wildcard arm cannot have bindings`
   - `enum '<E>' has no variant '<V>'`
   - `duplicate match arm for variant '<E>::<V>'`
   - `enum variant '<E>::<V>' expects <N> binding(s), got <M>`
   - `duplicate binding '<B>' in match arm`
   - `match binding of aggregate payload is not supported`
   - `non-exhaustive match: missing variant '<E>::<V>'`
   - `match arm result type must be scalar`
   - `match arm type mismatch: expected '<T>', got '<T2>'`

8. **目标差异**：C11 后端由 IR 驱动，`match` 降级为既有 IR 操作，8086 IR 后端理论可用（不新增目标代码）；L2 自举前端的 8086-rom 直出后端（`backend_8086.mtm`）S2 不实现 `match`，遇到 `AST_MATCH` 报 `match is not supported on target 8086-rom`。

## 理由

`match` 是带负载枚举的唯一消费入口（S1 刻意不暴露裸负载读取）。链式判别位比较完全复用 S1 的布局与既有分支 IR，实现最小、可确定性验证，且不引入新 IR/新目标逻辑。表达式形态满足 ADR-0036 冻结骨架，并让 `Result` 可以作为值被直接消费。

## 后果

- 正：带负载枚举可安全解构；为 S3 `?` 与 S4 `Result` 迁移提供前置能力；tagless enum 也可受益于穷尽性检查。
- 负：臂体只能是表达式；绑定/结果不支持聚合类型；SSA 打印不覆盖 `match`；L2 8086 直出后端不支持 `match`；关键字段名 `match` 无法再作标识符。
- 中性：不改变既有枚举构造、布局与任何存量 API。

## 验收标准

- C11 与 L2 双前端新增 `tests/generics/` 正例：带负载枚举匹配标量绑定（含多负载变体）、通配符 `_`、tagless 枚举穷尽匹配、嵌套在表达式/返回值中使用、泛型 `Option(i32)` 匹配、忽略负载绑定 `_`、整数臂类型对齐。
- 新增 `compile_error` 负例覆盖：非穷尽、未知变体、重复变体臂、绑定个数不匹配、非枚举 scrutinee、通配臂不在最后、绑定重复、聚合负载绑定、臂类型不匹配、空 match。
- 存量 `generics`/`datatypes`（含 `allocator` 相关）零回归；L2 固定点 12 模块 SHA256 一致；`verify.ps1 -Bootstrap` 全绿。
- 文档门禁通过，本 ADR 初始版本 0.1。

## 复审触发条件

- S3 `?` 或 S4 `Result` 落地需要 `match` 绑定聚合负载/聚合结果类型时，新开 ADR 扩展本切片边界。
- 需要为 `match` 生成跳转表或纳入 SSA 双发射时，按 L2 新开 ADR。

## FR/NFR 关联

| 需求 | 关系 | 说明 |
| --- | --- | --- |
| FR-34 | 部分实现（S2 落地） | S1 带负载枚举已落地；S2 `match` 本切片交付；S3 `?`、S4 `Result` 迁 `core` 待后续 |
| FR-12 | 关联 | tagless enum 行为不变，仅新增 `match` 消费方式 |
| NFR-01 | 满足 | 分支/标签/诊断由源码顺序确定 |
