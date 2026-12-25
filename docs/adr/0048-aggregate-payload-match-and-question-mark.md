---
title: Result 推广扩展：聚合负载的绑定、聚合臂结果与 ? 传播
adr_id: ADR-0048
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: false
---

# ADR-0048 Result 推广扩展：聚合负载的绑定、聚合臂结果与 ? 传播

## 状态

`Accepted`（2026-12-25 用户确认批准，L2；由 TC-0153 实施）

**扩展关系**：本 ADR 批准后按决策 1～8 实施（TC-0153）；ADR-0038 / ADR-0039 中「负载与臂结果
仅限标量」的限制由本 ADR 扩展，其状态段已补注并保持 `Accepted`，不整份标 `Superseded`。

本 ADR 是 `docs/plan/type-system-and-utf8-plan.md` **T0 ①** 的决策：放开带负载枚举的
`match` / `?` 对聚合负载（`struct`、`Str`/`Slice`/`CStr`、tagless 与带负载 `enum`）的
绑定与传播，并补齐聚合负载构造/复制的正确性。它扩展 ADR-0038（S2）与 ADR-0039（S3）
中的「负载与臂结果仅限标量」限制；两份 ADR 的其余决策（语法、穷尽性、`defer` LIFO、
Result 形状识别、诊断出口等）继续有效。批准后在两份 ADR 的状态段与索引注明本扩展，
不将整份 ADR 标 `Superseded`。

## 背景

以下为已核实事实（源码阅读与 2026-12-25 探针）：

1. **需求缺口**：计划 T1b 的 `str_slice_checked(s, start, end): Result(Str, StringError)`
   需要一个成功时携带 `Str`（`TYPE_STRUCT`，16 字节）的 `Result`；T0 的验收目标还包括
   `Result(Slice(u8), AllocError)` 与 `Result(CStr, StringError)`。当前 `tests/generics`
   把聚合负载绑定、聚合臂结果与聚合 `?` 固定为 `compile_error`。
2. **C11 前端现状**（`src/ir/irgen.c`）：
   - `match` 绑定（`lower_match_expr` 校验循环）对 `!match_type_is_scalar(pt)` 报
     `match binding of aggregate payload is not supported`；绑定预览
     `match_push_preview_bindings` 只写 `VarType`，不写 `struct_name`。
   - `match` 臂结果对 `!match_type_is_scalar(at)` 报 `match arm result type must be scalar`；
     `match_unify_pair` 只比较 `VarType` 位型，不比较结构体/枚举名；结果槽为标量隐藏局部。
   - `?`（`lower_question_expr`）对非标量 `Ok`/`Err` 负载报
     `'?' on aggregate payload is not supported`；`Err` 传播只比较 `VarType` 位型（两个
     不同结构体同为 `TYPE_STRUCT` 会被误判相等），并用 `IR_LOAD_IND`/`IR_STORE_IND` 复制
     标量负载。
   - `expr_struct_name_cx` 对 `AST_MATCH` 与 `AST_QUESTION` 返回 `NULL`，聚合结果无法获得
     结构体名。
   - 枚举构造 `emit_enum_payload_writes_at` 对每个实参统一发射 `IR_STORE_IND`，类型为负载
     的 `VarType`；而 `src/backend/x64_ir.c` 的 `IR_STORE_IND` 仅对 `TYPE_STRING` 双字存储、
     浮点与标量宽度分支，`TYPE_STRUCT`/`TYPE_ENUM` 会落入标量单次存储，**不会整块复制**
     结构体/枚举负载。该路径目前无读取负载的正例覆盖，因此是未暴露的构造缺陷。
3. **L2 自举前端现状**（`compiler/src/codegen_x64.mtm`）：
   - `enum_payload_node_size` / `register_enum` 已能按结构体/枚举名计算负载尺寸、对齐与
     union 布局（与 C11 `enum_payload_layout` 对齐，ADR-0037 布局不变）。
   - `enum_payload_arg_ok` 只比较标量类型标签，不比较聚合负载的结构体/枚举名；
     `emit_enum_payload_arg` 用 `emit_expr` 取标量后按 1/2/4/8 字节单次存储，同样不能复制
     多字段结构体/枚举负载。
   - `match` 绑定校验（`match binding of aggregate payload is not supported`）、臂结果
     （`match arm result type must be scalar`）、`?`（`'?' on aggregate payload is not
     supported`）与 C11 同为标量限制；`emit_question` 的负载读取/写入也是标量 `RAX` 通路。
4. **已可用部分**：带负载枚举的声明、泛型枚举单态化、构造表达式绑定、按值返回（C11
   `payload_enum_lookup` + sret、L2 `en_total_size` 复制）、整枚举变量传递/赋值已由
   ADR-0037 / TC-0126 落地；`Str`/`Slice`/`CStr` 是 `src/lib/memory.mtm` 中的普通
   `struct`（`TYPE_STRUCT` + 结构体注册名）。
5. **计划口径偏差**：`docs/plan/type-system-and-utf8-plan.md` 曾写「`struct` 作 payload
   当前报 `err_payload_illegal_type`」；实测解析器仅拒绝 `void` 负载（负例
   `tests/generics/err_payload_illegal_type.mtm` 断言 `payload type cannot be 'void'`），
   真正的拒绝点是上面的 `match` / `?` 诊断与构造复制缺失（已记 BUG-052，本轮修正文档）。

## 约束

- **I-02**：降级只使用既有 IR（`IR_STRUCT_COPY`、`IR_LOAD_IND`、`IR_STORE_IND`、
  `IR_ADD_IMM` 等），不得在 `src/ir/` 引入寄存器名、汇编方言或平台常量；不新增 IR 指令。
- **I-03**：类型名解析、聚合名义相等校验、负载偏移计算只在 `irgen`（C11）/ `codegen`
  （L2）一侧一次完成；发射阶段不二次推断。
- **I-05**：C11 与 L2 双前端同步实现同一语法/语义/诊断文案；`bootstrap.ps1` 固定点
  12 模块 SHA256 一致。
- **I-06**：正例与 `compile_error` 负例都要有，负例断言诊断片段。
- **零堆与无运行时**（ADR-0030 / ADR-0032 / ADR-0022）：聚合负载复制只做栈内联复制，
  不分配堆、不调用 `malloc`/`realloc`/`free`，不引入新的运行时 helper 符号；freestanding
  目标必须保持可链接。
- **布局与 ABI 不变**（ADR-0037）：判别位 `i32` 偏移 0 + 按对齐放置的负载联合；不改变
  已有 enum 的 `total_size`/`payload_offset`/sret 约定，不改变标量负载行为。
- **语义边界**：聚合类型按名义比较（结构体名/枚举名必须相同）；`Str` 与布局相同的用户
  struct 不视为同一类型；不得引入隐式转换或跨结构体拷贝。
- **确定性**：诊断顺序、复制顺序、偏移计算只依赖源码顺序与注册表顺序。
- **不改** `src/lib/alloc.mtm` 的 `Result` 别名（S4 迁移另行切片）；不实现嵌套模式、
  OR 模式、guard、数组负载、`String`（`TYPE_STRING`）负载，也不扩 8086 直出后端。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳）放开聚合负载：修复构造/复制 + `match` 聚合绑定与聚合臂结果 + `?` 聚合传播，双前端同步 | 一次解锁 `Result(Str, StringError)`、`Result(Slice(u8), AllocError)`、`Result(CStr, StringError)` 等全部 T0/T1b/T2 目标；沿用既有布局、sret 与 IR，无堆无新 ABI | 改动集中在两个前端，需补构造复制缺陷、类型名统一与负例迁移；隐藏局部增加栈槽 | **采纳** |
| B 只改 API 形状：`str_slice_checked(s, start, end, out: pointer(Str)): Result(usize, StringError)` 等输出参数式 | 不动编译器语言层，T1b 立即可做 | 偏离计划 API；无法表达 `Result(Str, ...)`/`Result(CStr, ...)`；调用方需裸指针 `unsafe`，错误码丢失枚举载荷；后续仍要改回 | 否决：牺牲公共契约换短期绕路 |
| C 负载存指针（装箱到栈/堆） | 复用标量负载通路，改动小 | 需堆或延长生命周期/所有权规则；改变 ADR-0037 布局与大小；违背零堆/离堆 freestanding 约束 | 否决 |
| D 为 `Str`/`CStr` 专门加内建函数（`str_slice_checked_builtin` 等） | 不动枚举/match | 内建爆炸，每个类型/操作一套特殊通道；不解决通用 `Result(聚合)` 表达，无法验收 T0 ① | 否决 |
| E 一并做嵌套模式、OR 模式、guard、数组与 `String` 负载、8086 后端 | 语言表面对齐高级语言 | 变更面失控、需更多 IR/ABI 决策，推迟 T0/T1b/T2 解锁 | 否决：范围外 |

## 决策

1. **聚合类型范围**：可作为枚举负载并被 `match` 绑定、臂结果、`?` 传播的「聚合」=：
   - `TYPE_STRUCT`（用户 `struct`/`class` 值类型，含 `Str`、`Slice(T)`、`CStr` 等结构体视图）；
   - `TYPE_ENUM`（tagless 与带负载 enum，按注册名取 `total_size`/对齐）。
   「标量」维持现有集合（定宽整数、`bool`、`char`、`f32`/`f64`、指针/引用/函数指针、类型参数位等）；
   `void` 负载仍由解析器拒绝；`TYPE_STRING` 与数组**不在本切片范围**（保持现状的拒绝路径，
   如有需求另开 ADR）。
2. **聚合负载构造与复制正确性（双前端）**：
   - 枚举变体构造实参为聚合时，按 `enum_payload_layout`（C11）/ `enum_payload_node_size`
     （L2）给出的尺寸与对齐，将实参值的整块内存复制到负载联合对应偏移（C11 使用
     `IR_STRUCT_COPY`，L2 使用内联字节/字复制序列，无运行时 helper、无堆）。
   - 构造实参校验必须同时匹配类型类别与名义名：结构体负载要求实参为同一结构体名，枚举
     负载要求同一枚举名；不匹配沿用既有
     `payload type mismatch in argument N of enum variant 'E::V'` 诊断（双前端一致）。
   - 布局、对齐、`total_size`、sret 返回与枚举整体复制规则不变（ADR-0037）。
3. **`match` 聚合负载绑定**：
   - 绑定局部存放**按值复制**的聚合：进入臂时把负载区对应字段的 `size` 字节复制到隐藏
     局部（`IR_STRUCT_COPY`；标量保持现有 load→store），`_` 绑定与省略仍不复制。
   - 绑定局部携带负载注册的 `struct_name`/枚举名，预览绑定（类型推断）同步提供该名，
     使臂内字段访问、方法调用、按值传参、再次传入 `Result`/结构体构造都能解析类型与布局。
   - 绑定名仍只在臂作用域可见、仍禁止重复绑定；错误绑定个数、未知变体、非穷尽等诊断不变。
4. **`match` 聚合臂结果**：
   - 臂结果类型统一规则：标量整数按现有宽度规则统一；聚合结果要求臂间
     `(VarType, 结构体/枚举名)` 完全一致；标量与聚合混用或不同结构体/枚举名报既有格式
     `match arm type mismatch: expected '<T1>', got '<T2>'`（聚合类型显示名取结构体/枚举名）。
   - 结果槽按统一后的 `(VarType, 名)` 分配隐藏局部；聚合臂把结果值整块复制到结果槽，标量
     臂维持 store；`match` 表达式本身求值为该结果槽的地址（与结构体值表达式/函数调用返回
     结构体的地址形态一致），可在变量初始化/赋值、按值传参、`return`、字段访问等位置组合。
   - 臂结果若仍为 `TYPE_STRING`/数组/`void`，继续以 `match arm result type must be scalar`
     拒绝（不扩大范围）。
   - 选择变更：原 `match binding of aggregate payload is not supported` 与聚合结果的
     `match arm result type must be scalar` 不再对 `TYPE_STRUCT`/`TYPE_ENUM` 发射。
5. **`?` 聚合负载传播**：
   - 前置校验：`src` 为 Result 形状、所在函数返回 Result 形状（沿用 ADR-0039）；`Ok`
     载荷类型 `T` 与 `Err` 载荷类型 `E`、函数返回的 `Err` 载荷类型 `E_fn` 可以是标量或聚合。
     `E` 与 `E_fn` 必须同为相同标量类型，或同为相同 `(VarType, 结构体/枚举名)` 聚合；否则沿用
     `'?' cannot propagate error '<E>' into function returning '<E_fn>'`（聚合显示名取注册名）。
   - `Ok` 路径：标量保持读取负载继续；聚合返回隐藏 scrutinee 副本中 `Ok` 负载字段的地址
     （与字段访问/结构体值表达式同形态，仅在该表达式求值期间有效，不得把地址保存到生存期
     更长的变量——与现有临时结构体地址规则一致）。`?` 表达式类型为 `T` 且 `expr_struct_name_cx`
     返回对应结构体/枚举名。
   - `Err` 路径：按函数返回枚举布局写 Err 判别位，并把 `E` 载荷整块复制到返回枚举的 Err
     负载偏移（标量保持 load→store）；随后按既有 LIFO 执行作用域内 `defer`，再经 `__sret`
     返回。`defer` 块内禁止 `?` 不变；`#[must_use]` 关系不变。
   - 删除对 `TYPE_STRUCT`/`TYPE_ENUM` 的 `'?' on aggregate payload is not supported`
     拒绝；`TYPE_STRING`/数组仍保持该拒绝。
6. **诊断名显示**：`match_type_display_into`（C11）与 `ty_tag_name`（L2）在聚合类型上输出
   结构体/枚举名而不是泛化的 `struct`/`enum`；相关既有文案模板（`match arm type mismatch`、
   `'?' cannot propagate error ...`）只替换类型显示部分。
7. **双前端与验证口径**：
   - C11：`src/ir/irgen.c`（必要时含 `src/ast.h`/`src/ast.c`/`src/parser.c` 的辅助字段）；
     L2：`compiler/src/codegen_x64.mtm`（必要时 `compiler/src/{ast,parser}.mtm`）。
   - 只使用既有 IR 指令与既有后端能力，不新增 IR opcode；C11 SSA 双发射如遇到新增的未标注
     聚合指令，按既有规则让相关函数退出 SSA 或补齐标注，不得改变非 SSA 语言语义。
   - 8086 直出后端维持既有对 `match`/`?` 的拒绝，不扩大目标范围。
8. **既有负例迁移**：`tests/generics/err_match_aggregate_payload.mtm` 与
   `tests/generics/err_qmark_aggregate_payload.mtm` 固定的是被本 ADR 取消的限制，实现时
   迁移为等价正例（同一源码断言运行结果/输出），并在 `tests/generics/test.ps1` 调整条目；
   新增不同结构体名臂结果、不同结构体名 `?` 错误等 `compile_error` 负例，不得删减覆盖。

## 理由

聚合负载是 `Result(Str, StringError)`、`Result(Slice(u8), AllocError)`、
`Result(CStr, StringError)` 等内核 API 的共同前提（计划 T0/T1b/T2）。ADR-0037 已经把布局、构造与整体 sret 做完，剩余
缺口恰是「构造/复制的整块复制」「`match` 绑定与聚合臂结果」「`?` 聚合传播」三处，加上
第二行提到的名义类型比较缺失。方案 A 不新增 IR 或 ABI、不引入堆和运行时 helper，全部沿用
既有 `IR_STRUCT_COPY` 与栈内联值语义，因此与零堆红线、确定性固定点和 8086 隔离都不冲突。
方案 B/D 把复杂度转嫁给每个调用点的特殊 API，无法支撑 `Result(聚合)` 这一通用语言能力；
方案 C 破坏 ADR-0037 的布局与大小约束；方案 E 与 T0 ① 的验收目标无关。先修构造复制再开放
绑定/结果/传播，可让正例真正读回聚合字段，避免「能编译但负载是垃圾」的伪绿。

## 后果

- **正面**：`Result` 可承载 `Str`/`Slice`/`CStr`/结构体/嵌套枚举；T1b `str_slice_checked`
  与 T2 CStr 双向 API 不再被语言层阻塞；补齐聚合负载构造的静默错误路径。
- **负面**：
  - 两个前端均需改动，且 `match` 绑定、聚合臂结果、`?` 会引入按载荷大小的隐藏局部与
    `IR_STRUCT_COPY`，栈帧随聚合大小增长；需在 limits/规模用例上观察。
  - 聚合结果与 `?` 传播按名义类型严格比较，布局相同但名字不同的结构体会被拒绝（符合既有
    struct 传参规则，但比只看 `VarType` 更严）。
  - `TYPE_STRING` 与数组负载仍不支持，形成暂时的能力不对称；需要时另行开 ADR。
  - 负例 `err_match_aggregate_payload` / `err_qmark_aggregate_payload` 迁移为正例，属于
    预期的行为变更，必须同步测试与文档追踪。
  - `?` 聚合 `Ok` 结果是隐藏副本内负载字段的地址；若未来允许对聚合表达式取地址或保存到
    更长生命周期，需要重新审视生命周期规则。
- **中性 / 后续义务**：
  - 不改 ADR-0037 布局与既有标量路径；`alloc.mtm` 的 `Result` struct 别名迁移仍属 S4；
  - 需同步 `docs/06-low-level-design.md`（如类型/诊断契约有引用）、追踪矩阵 FR-34、
    `docs/09-operations.md` 无需变；`tests/generics` 套件与双前端固定点复验；
  - ADR-0038/0039 的状态段与索引补注「聚合负载限制由 ADR-0048 扩展」。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 管线方向不变；解析/类型名判定仍在 `irgen`/codegen 语义侧 |
| I-02 | 否 | 只用既有 IR 指令，不新增 opcode、寄存器名或方言文本 |
| I-03 | 否 | 类型名与名义相等只在语义/降级阶段判定一次 |
| I-04 | 否 | 仍经外部汇编器/链接器，不写目标文件 |
| I-05 | 是 | 双前端同步实现并由 L2 固定点复验；变更由本 ADR 授权 |
| I-06 | 是 | 正负例迁移与新增用例在任务卡测试计划中列明 |
| I-07 | 否 | 实现与文档同步升版 |
| I-08 | 是 | 新增/修改受控文档按 +0.1 升版 |
| I-09 | 否 | 生成物只是派生产物 |
| I-10 | 是 | 本 ADR 即语言行为变更的授权记录（需 `Accepted` 后方可实施） |
| I-11 | 是 | 更新 `07-traceability.md` 的 FR-34 行与任务卡 |
| I-12 | 否 | 无平台相关代码进入 `ir/`/非平台目录 |

## 复审触发条件

- 需要 `TYPE_STRING`、定宽数组或元组作为枚举负载/`match` 结果/`?` 载荷时，另开 ADR。
- 需要嵌套模式、OR 模式、guard、绑定按引用/可变借用时，另开 ADR。
- 聚合隐藏局部导致 `tests/limits` 规模用例或既有栈槽布局失败/溢出时，先复审本决策的
  槽位策略，再改限额。
- 8086 直出后端需要支持 `match`/`?` 或 `Result` 聚合负载时，另开 ADR。
- C11 SSA 双发射与非 SSA 语义在聚合 `match`/`?` 上出现不一致（固定点或 `--ssa` 检查
  失败）时，暂停扩展并复审 SSA 指令标注方案。

## 验收标准

- C11 与 L2 双前端新增 `tests/generics/` 正例：
  - 聚合负载构造后经 `match` 绑定读回字段（`struct`、`Str`、`Slice(u8)`、带负载嵌套 enum、
    tagless enum 负载），包括多字段结构体与多负载变体；
  - `match` 臂结果为聚合（`Str`/结构体）并用于变量初始化、赋值、按值传参、返回、字段访问；
  - `?` 在 `Ok(Str)` 路径取回 `Str` 字段继续使用、`Err(聚合)` 路径早退并按值复制错误
    载荷且 `defer` LIFO 仍执行；
  - `str_slice_checked` 目标签名可在内存/泛型测试中编译（作为 T1b 的前置验收位）。
- 新增 `compile_error` 负例覆盖：不同结构体名的 `match` 臂结果、不同结构体/枚举名的 `?`
  Err 类型不匹配、聚合构造实参结构体名不匹配、聚合 `match` 绑定个数不匹配；
  `err_match_aggregate_payload` / `err_qmark_aggregate_payload` 迁移为等价正例。
- 存量 `generics`、`datatypes`、`memory`、`freestanding` 套件零回归；L2 全量套件与
  `bootstrap.ps1 -NoClean -Mode all` 固定点一致；`.\verify.ps1` 全绿。
- 文档门禁 `check_docs.py` / `doc_version.py --check` 通过，受控文档同步升版。

## 落地记录

- **实施**：TC-0153（2026-12-25，Done）。C11 前端（`src/ast.h`、`src/ast.c`、`src/ir/irgen.c`）与
  L2 自举前端（`compiler/src/codegen_x64.mtm`）同步落地决策 1～8；复用既有
  `IR_STRUCT_COPY` / `__matum_mem_copy`，零新增 IR 指令与运行时 helper，未改判别联合布局与
  sret 约定（ADR-0037 不变）。
- **测试**：迁移两条既有聚合负例为等价正例（`test_match_aggregate_payload`、
  `test_qmark_aggregate_box`），新增 5 条正例 + 4 条 `compile_error` 负例 + T1b 前置位
  `tests/memory/test_str_slice_checked.mtm`。C11 `generics` 47/47、`memory` 10/10、
  `verify.ps1` 656/656；L2 `bootstrap.ps1 -NoClean -Mode all` 固定点 12 模块一致（L1
  `14553AE1…8DD047` 未变），L2 定向 `generics` 47/47 / `datatypes` 36/36 / `memory` 10/10；
  L2 全量 460/502（42 条失败与基线 `3d25acb` 同集，均为 L2 驱动层不支持 C11 驱动专属
  CLI 选项的历史缺口）。
- **偏离/发现**：L2 保持「结构体/枚举标识符按值 load、调用方取地址」的既有约定（统一改
  `lea` 会破坏自举固定点）；L2 对 `str_eq(Str, Str)` 增加不按旧 string 内建发射的特判；
  探针发现 C11 前端对「带负载枚举按值作函数参数」丢负载（L2 正确），登记 **BUG-054
  （Open）**，不在本 ADR 范围。
- **关联任务卡**：`.ai/task-cards/TC-0153-aggregate-payload-match-and-qmark.md`

## 关联

- 需求：FR-34（错误处理与 `Result(T,E)` 推广）、FR-33（`core` 标准库；T1b 消费方）、
  NFR-01（确定性）
- 计划：`docs/plan/type-system-and-utf8-plan.md` §5 T0 ①、§8 T1b
- ADR：ADR-0030（三层标准库）、ADR-0032（`unsafe` 边界）、ADR-0036（`Result` 推广总契约）、
  ADR-0037（带负载枚举布局与构造）、ADR-0038（S2 `match`）、ADR-0039（S3 `?`）
- 追踪矩阵：`docs/07-traceability.md` FR-34 行
