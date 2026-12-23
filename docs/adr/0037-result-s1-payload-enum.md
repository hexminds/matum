---
title: Result 推广 S1：带负载枚举（enum 泛型参数、变体负载与构造表达式）
adr_id: ADR-0037
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-23
source_of_truth: false
---

# ADR-0037 Result 推广 S1：带负载枚举（enum 泛型参数、变体负载与构造表达式）

## 状态

`Accepted`（2026-12-23 批准，L3；用户确认 S1 边界调整：S1 只做带负载枚举能力，`Result` 迁移并入 S4）

本 ADR 是 ADR-0036 切片分解中的 **S1 实现切片**：把 `enum` 从现有无负载整数枚举升级为「支持泛型参数 + `Variant(T)` 变体负载 + 判别位布局 + 变体构造表达式」的带负载枚举。对应需求 FR-34 的 S1 部分，属 L3 变更（扩展 `enum` 语义与 AST/IR 表示，不新增关键字）。

**边界（2026-12-23 用户确认调整）**：本 ADR 是**纯语言能力**切片，**不含** `Result(T,E)` 迁到 `core` 层、**不含** `alloc.mtm` 改动、**不含** `match` 模式匹配（S2）、**不含** `?` 运算符（S3）。存量 tagless enum（`enum Color { RED, GREEN, BLUE }` 及其 `Color::RED` 访问、整数判别值）语义与行为**完全不变**。

## 背景

以下为已核实事实：

- 现有 `enum` 为 tagless C 风格：仅支持整数变体值（`Variant` 或 `Variant = int`），不支持变体负载、不支持泛型参数。
- `src/ast.h` 的 `AST_ENUM_DECL` 仅存 `enum_variant_names`/`enum_variant_values`/`enum_variant_count`，无负载类型字段、无类型参数字段；`EnumDef` 注册表仅存 `variant_names`/`variant_values`/`variant_count`。
- `src/ast.c` 的 `enum_registry_register` 仅复制变体名与整数判别值，无负载字段处理。
- `src/parser.c` 的 `parse_enum_decl` 仅解析 `Variant` 或 `Variant = int` 形式；变体访问表达式写作 `Color::RED`（`::` 双冒号，`AST_ENUM_VARIANT`）。
- `src/ir/irgen.c` 把 enum 直接降为整数常量（判别值），无负载存储。
- ADR-0028 决策 2 明确：`type` 参数化别名 v1 仅覆盖别名；`enum`/`class` 的参数化（如 `enum Result(T,E)`）**留待后续切片**——本 ADR 承接该切片。
- ADR-0028 决策 4/5 已确立：类型实参用圆括号 `Vec(i32)`；单态化实例符号名 `__T<hash>`（类型实参规范串 FNV-1a 32 位、8 位小写十六进制，`generic_mangled_name`）。
- `src/lib/alloc.mtm` 的 `Result(T,E)` 现为 struct 别名 `struct { ok: T; error: E; }`，其消费方 `vec_push` 直接访问 `r.error`/`r.ok` 字段；一旦升级为带负载枚举，字段访问即消失，必须依赖 S2 的 `match` 解构。故 S1 **不触碰** `Result` 与 `alloc.mtm`。
- `matumc.mtm`（自举编译器入口）第 6 行声明 `module core;`，与三层标准库（ADR-0030）的 `core` 层模块名冲突，`Result` 迁 `core` 需先解决该冲突，**并入 S4**。

## 约束

- I-02：带负载 enum 必须在语义/`irgen` 阶段单态化展开，判别位与负载布局在编译期确定，不引入运行期类型信息（RTTI）或虚表。
- I-05：C11 前端与 L2 自举前端须同步实现同一套带负载 enum 语义，`bootstrap.ps1` 固定点保持一致。
- 不引入 GC / 隐式堆分配：带负载 enum 的存储为栈内联（按既有 struct 传值规则），负载类型必须编译期定大小。
- 存量 tagless enum 及其 `tests/datatypes/*enum*`、`tests/modules/ns_type_*`、`src/lib/jsonc.mtm` 等用例必须全绿、行为不变（向后兼容）。
- 单态化实例符号名须确定性（I-05/NFR-01），沿用 ADR-0028 的 `__T<hash>` 编码。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| 判别位 + 内联负载联合（union） | 零运行期开销、无堆、与既有 struct 传值规则一致 | 实例大小取各变体负载最大者；需对齐计算 | **采纳** |
| 指针装箱负载 | 大小统一 | 需要分配器/堆、间接访问、违反 freestanding 无堆约束 | 拒绝 |
| 只做 tagless、负载用 struct 包一层 | 复用现有 struct | 无法表达「同一类型不同形态」，`Result`/`Option` 语义丢失，无法承接 S2 `match` | 拒绝 |
| enum + match 一体交付 | 一次到位 | 变更面过大，S1 应最小化；`match` 独立成 S2 以便回滚定位 | 拒绝（并入后续切片） |

## 决策

1. **带负载 enum 声明语法**：`enum` 支持类型参数表与变体负载，语法骨架：
   ```
   enum Name(T1, T2, ...) {
       VariantA,
       VariantB(T1),
       VariantC(T1, T2),
       ...
   }
   ```
   - 类型参数表用圆括号，与 ADR-0028 的 `type Name(T) = ...` 及预留的 `enum Result(T,E)` 一致；无参时 `enum Name { ... }` 退化为现有 tagless 形式。
   - 变体负载为零个或多个类型表达式，沿用既有类型位置语法（定宽整数/浮点、`pointer(T)`、数组 `T[]`、别名实例 `Other(U)` 等）；负载类型须为编译期定大小的类型。
   - 变体判别值沿用现有规则：默认从 0 递增（`next_value`），可 `= int` 显式指定；带负载变体与 tagless 变体可混用。

2. **判别位布局**：带负载 enum 的内存布局为「判别位 + 负载联合」：
   - 判别位用 `i32`（与现有整数判别值宽度一致），存当前变体的判别值。
   - 负载区为各变体负载的 union：大小取所有负载类型 `sizeof` 的最大值，对齐取所有负载类型 `alignof` 的最大值；无负载变体（含纯 tagless enum）负载区大小为 0（沿用现有整数宽度行为）。
   - 仅当前判别位所指变体的负载有效；S1 不提供负载读取语法（负载经 S2 的 `match` 消费），避免绕过类型系统的裸访问。

3. **变体构造表达式**：沿用现有 `::` 访问，扩展为构造表达式：
   - tagless 变体：`Enum::Variant`（与现有 `Color::RED` 完全一致）。
   - 带负载变体：`Enum::Variant(arg, ...)`，实参个数与负载类型个数一致、类型逐个匹配。
   - 泛型 enum 的类型实参优先从构造实参类型推断（对齐 ADR-0028 决策 4「值位置不引入 turbofish」）；无法从实参推断（如无负载变体）时，须由接收位置类型标注确定实例化类型（`let x: Option(i32) = Option::None;`），仍无法确定时诊断报错。

4. **AST/IR 表示扩展**：`AST_ENUM_DECL` 与 `EnumDef` 注册表新增「变体负载类型列表、每变体负载个数、enum 类型参数名列表」；`enum_registry_register` 与 `parse_enum_decl` 同步扩展解析与存储；`irgen` 在单态化时按类型实参展开实例、计算判别位/负载布局，发射为具体实例（无类型参数残留）。

5. **不新增关键字**：复用 `enum`、`::`、圆括号类型实参；本 ADR 不引入 `match`/`?`/`Option`/`Result` 内建。

## 理由

带负载枚举是 `Result(T,E)`/`Option(T)` 的语义地基：无负载联合无法表达「同一类型携带不同形态数据」，后续 `match`（S2）与 `?`（S3）都建立在「判别位 + 负载」布局之上。判别位 + 内联联合是唯一同时满足「零开销」「无堆」「无 RTTI」「与既有 struct 传值规则一致」的布局，延续单态化（ADR-0028）与无 RTTI 既有约束。把 `Result` 迁移排除在 S1 之外，是因为其消费方（`alloc.mtm` 的 `vec_push`）直接访问 `r.ok`/`r.error` 字段、必须等 S2 `match` 落地后才能无损迁移，且 `matumc.mtm` 的 `core` 模块名冲突须在 S4 一并解决；S1 保持纯语言能力，变更面最小、可独立回滚、可独立验收。

## 后果

- 正：为 `Option(T)`/`Result(T,E)` 提供语义地基；存量 tagless enum 零回归；S1 可独立编译、测试、验收。
- 负：enum 从「整数常量」升级为「判别位 + 负载」后，irgen/codegen 的 enum 降级路径需分支处理；S1 阶段带负载 enum 只能构造、不能解构（负载不可读）。
- 中性：S1 不改变任何现有 API 签名；`alloc.mtm` 的 `Result` 仍为 struct 别名直至 S4。

## 验收标准

- C11 与 L2 双前端同步实现，`tests/datatypes/`、`tests/generics/` 相关用例双前端全绿。
- 存量 tagless enum 用例（`test_enum.mtm`、`test_enum2.mtm`、`test_enum_simple.mtm`、`test_enum_min.mtm`、`test_scope_enum.mtm`、`test_enum_to_number.mtm`、`test_enum_bad_arith.mtm`、`tests/modules/ns_type_*`、`src/lib/jsonc.mtm`）行为不变、全绿。
- 新增正例覆盖：泛型带负载 enum 声明与构造（`Option(i32)::Some(42)`、`Option::None` + 类型标注）、判别位布局正确（构造不同变体返回不同判别值）、多负载变体。
- 新增 `compile_error` 负例覆盖：构造实参个数不匹配、负载类型不匹配、无法推断泛型实例、对 tagless 变体带实参构造、非法负载类型等，断言诊断文案片段。
- L2 固定点 12 模块 SHA256 一致（`bootstrap.ps1`），单态化实例符号名确定性（`__T<hash>`）。
- 文档门禁：`python tools/doc_version.py --check` 通过，本 ADR 初始版本 0.1 合规。

## FR/NFR 关联

| 需求 | 关系 | 说明 |
| --- | --- | --- |
| FR-34 | 部分实现（S1 已落地） | S1 带负载枚举由 TC-0126 双前端交付；`Result` 迁 `core`（S4）、`match`（S2）、`?`（S3）待后续切片 |
| FR-33 | 关联 | 与 allocator trait v1 同属「泛型 + 类型安全抽象」路线 |
| NFR-01 | 满足 | 符号名确定性、无时间戳/路径 |

## 落地记录（TC-0126，2026-12-23）

- **C11 前端**：`src/ast.h` / `src/ast.c` 扩展 `AST_ENUM_DECL`、`EnumDef` 的泛型参数与变体负载字段，`enum_payload_layout` 统一计算负载 union 布局；`src/parser.c` 解析类型参数表、变体负载与 `Enum::Variant(args)`；`src/ir/irgen.c` 按 `resolve_payload_enum_variant` 推断实例并逐个校验实参，降级为判别位 `IR_STORE` + 负载 `IR_STORE_IND`，实例清空 `enum_type_params` 使 `param_count == 0`；`src/backend/x64_common.c` 与 `src/backend/x64_ir.c` 按 `enum_registry_lookup` 返回真实 `total_size`。
- **L2 自举前端**：`compiler/src/parser.mtm` 以 `gen_role=6` 标注泛型 enum 模板、以 `AST_ENUM_ITEM` 的 `AST_TYPE_PARAM` 子节点承载变体负载；`compiler/src/codegen_x64.mtm` 扩展 `register_enum` 布局、新增 `mono_inst_enum` 与实例实参反查表 `g_gn_*`，在 `AST_VAR_DECL` / `AST_ASSIGN` 先零化槽位再写判别位与负载；`to_number` 对枚举变量只读偏移 0 的 `i32` 判别位。
- **行为细节**：整数字面量负载允许窄到宽（如 `i32` 字面量传给 `i64` 负载）并做符号/零扩宽，拒绝窄化与整数/浮点混用；浮点负载按 `f32`/`f64` 转换写入。
- **验证**：C11 与 L2 `generics 16/16`、`datatypes 36/36`；`verify.ps1 -Bootstrap` 全量通过（C11 490/490、L2 `-SkipRom8086` 419/419，文档门禁 0 error）；`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致。
- **偏离项**：无（本切片未触及 `src/lib/alloc.mtm`，未实现 `match`/`?`，存量 tagless enum 行为不变）。
