---
title: 显式分配器契约（Allocator trait 与静态单态化分派）
adr_id: ADR-0034
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-21
source_of_truth: false
---

# ADR-0034 显式分配器契约（`Allocator` trait 与静态单态化分派）

## 状态

`Accepted`（2026-12-21 批准，v1 范围具约束力；2026-12-21 起草为 `Proposed`）

本 ADR 是 ADR-0027「复审触发条件」第一条（"需要属性式/多实例分配器、`Allocator` trait 体系——出现首个需求方即复审本 ADR"）被触发后的正式提案，现已批准。按 ADR-README §2 的状态机处理：ADR-0027 标记为 `Superseded（由 ADR-0034 替代其静态分配契约部分）`；`malloc`/`realloc`/`free` 保留符号在 win64 宿主目标继续作为兼容实现（见本 ADR 决策 4）。

**ADR-0028 的「不引入 trait/接口对象 / 虚表 / RTTI」条款对本 ADR 的 v1（纯静态单态化分派）继续有效，不构成失效**——静态单态化在 `irgen` 消解为具体实例，不产生运行期分派。仅当未来启用动态擦除（决策 2 列为 v2）时，才须先复审 ADR-0028 并新开 ADR；在此之前不得实现或预留运行期分派路径。

**本 ADR 授权 v1 契约（决策 1～8）；具体语法与代码落地由独立 ADR + 任务卡按阶段实施，FR-33 为对应需求。**

## 背景

以下均为已核实事实，不含结论：

1. ADR-0027（起草本 ADR 时为 `Accepted`，2026-12-21 起为 `Superseded`）把 `malloc`/`realloc`/`free` 冻结为未 mangled 保留符号，`new T` → `call malloc`、`delete p` → `call free`、堆 `String` 扩容 → `realloc`；其约束明确写有"不引入 `Allocator` trait 体系"，复审触发条件明确写有"需要 `Allocator` trait 体系——出现首个需求方即复审"。其保留符号实现在 win64 宿主继续有效。
2. ADR-0028（Accepted）采纳单态化泛型、拒绝运行期动态分发（备选方案表第 3 行"运行期动态分发（trait 对象）→ 拒绝，理由：需要虚表 + RTTI，违反约束"），并规定类型实参用圆括号、泛型函数用两组圆括号。
3. `docs/design/next-gen-architecture.md`（Draft，目标态）§"Stdlib Tiers"已提出 `alloc` 层"**no hidden global `malloc`**"、容器形如 `Vec(T, A)` / `StringBuf(A)` 带显式 `Allocator`，并声明 `core` 层提供 `Allocator` 接口。该蓝图明确标注"未替代当前实现"。
4. 2026-12-21 的交互式方案评审形成八项决策，记录于 `.workbuddy/memory/2026-12-21.md`：第 1 题选择引入 `trait Allocator`（静态单态化默认 + 动态擦除按需）；第 4 题选择保持 matum 语法骨架并保留后续增量加语法糖的能力；第 5 题选择 Buddy/SLUB/TLSF 归 atalanta 内核、matum 只保留 trait 契约与纯用户态 Arena；第 8 题选择分阶段逐项 ADR。
5. 三项前置能力已实测落地：TC-0111（L2 函数指针可返回 `pointer(T)`）、TC-0112（重载取址返回 tag 比对）、TC-0113（复合参数按类型切分），双前端固定点 12 模块一致；BUG-024（诊断静态缓冲区复用）已修复。函数指针已具备承载静态分派表的类型能力，无需发明新机制。
6. 外部 RFC《Matum 内存管理与分配器规范（RFC）》提出 `trait Allocator` + `AllocFlags` + `Result(T,E)` + `Box(T,A)` + 完整借用检查器 + Arena/TLSF 四层映射。本 ADR 只处理其中的**分配器契约**，其余部分按第 8 题分阶段另开 ADR。

## 约束

- I-01：编译管线单向；trait 解析与单态化不得引入反向依赖。
- I-02：`src/ir/` 与平台无关；分派不得在 IR 中出现寄存器名、汇编助记符、方言文本。
- I-03：类型推断、方法选择、单态化实例解析只在 `irgen` 完成一次，发射阶段不得二次推断。
- I-05：C11 与 L2 自举前端同步，固定点 12 模块 SHA256 一致。
- I-06：每个能力须有正例与 `compile_error` 负例，负例断言诊断文案片段。
- I-07：本 ADR 已 `Accepted`，但 v1 能力尚未实现，设计/追踪文档中仍须标注目标态，不得写成既有能力。
- I-10：语言行为与跨模块契约变更必须先有 `Accepted` ADR；本 ADR 已批准，具体语法与代码仍由独立 ADR + 任务卡授权后实施。
- I-11：新能力须可追到 FR / 设计 / ADR / 模块 / 测试；本 ADR 已同步新增 FR-33 与追踪矩阵行，代码与测试行待后续切片补。
- 语法骨架保持（第 4 题）：圆括号类型实参、`pointer(T)`、`dereference(p)`、`ref(T)`；不引入尖括号、`ptr`、`p.*`、`[]T`、`using allocator`。后续语法糖只在独立 ADR 中增量添加。
- 不引入物理内存管理（第 5 题）：Buddy / SLUB / TLSF 归 atalanta 内核仓；matum 标准库只保留纯用户态 Arena（无 OS、无物理页依赖）。
- 本 ADR 不引入完整借用检查器、`Box(T,A)` 自动 `Drop`、`#[non_blocking]` 效果标记、`AllocFlags.Atomic` 的编译期拦截——分别属于第 2/3/6/7 题的独立切片。
- 不引入全局可变分配器状态；不引入启动期函数指针注册（ADR-0027 备选 C 已否决的理由继续有效：裸机早期无法分配、制造引导顺序问题）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳）新增 `Allocator` trait 契约，v1 只做静态单态化分派；动态擦除列为 v2 并以 ADR-0028 复审通过为前置 | 统一分配来源，可表达 Arena/Pool 而不改 alloc/free ABI；零运行期开销延续 ADR-0028 的裸机兼容；与 ADR-0027 复审触发条件对齐；可按切片回滚 | 双前端与固定点需重做；trait 语法与签名注册是新机制；`Result` 依赖尚未落地；动态擦除悬而未决 | 采纳 |
| B：维持 ADR-0027 静态保留符号，仅给容器加显式 allocator 参数（不引入 trait） | 改动最小，不碰 ADR-0028 | 无法统一 Arena/Pool 契约；每个容器各自定义参数类型，仍是"多套分配风格"；违背第 1 题决定 | 否决，理由：不形成契约，只把重复参数化 |
| C：按 RFC 全盘落地（trait + 静态单态化 + 动态擦除 v1 同步 + Rust 风格语法） | 一步到位，ergonomics 最好 | 正面推翻 ADR-0028 的"无虚表/RTTI"约束；尖括号/`ptr`/`p.*`/切片/模式匹配全部迁移；双前端 lexer/parser 与自举固定点同时翻修，门禁失败时定位困难 | 否决，理由：与第 4 题（保持语法骨架）和第 8 题（分阶段逐项 ADR）均冲突 |
| D：不引入 `trait` 关键字，用已落地的 `function(T...): R` 手写函数指针表模拟 | 零新语法，复用 TC-0111～0113 成果 | 无类型约束、无 trait 一致性检查；等价于把 `isr.asm` 的 `u64 + cast` hack 升级为带签名的表，无法作为语言级契约 | 否决，理由：ADR-0026 备选 B/D 的否决理由同样适用 |

## 决策

采纳 A。v1（本 ADR 授权的范围）可执行边界如下：

1. **新增 `trait` 关键字**（v1 唯一新增语言关键字），用于声明分配器必须提供的签名族。声明形式为 matum 风格的圆括号签名（最终语法细节由 LLD 定稿，本 ADR 只冻结语义边界，不冻结具体 token 序列）：
   - `alloc_raw(size: usize, align: usize)` 返回分配结果；
   - `free_raw(slice, align)` ——释放强制携带大小与对齐（Sized Free），省去元数据反查；
   - 参数中显式携带实现类型（对应 RFC 的 `self: ref mut A`），**不使用全局可变状态**。
2. **分派策略**：v1 只有静态单态化。`function f(A)(alloc: A, ...)` 形式在 `irgen` 展开为具体实例，无虚表、无 RTTI、无运行期间接调用。动态擦除（`ptr + vtable`）**不在 v1 范围**，其前置条件是 ADR-0028 就"运行期分派"复审通过并新开 ADR；在此之前不得实现或预留运行期分派路径。
3. **错误类型**：trait 方法返回参数化 `Result(T, E)`，采用 ADR-0028 决策 2 允许的 `type Result(T, E) = struct { ok: T; error: E; }` 形式（非 enum、无模式匹配）。本 ADR 只冻结签名形状；`Result` 的推广与错误码枚举化由独立 ADR 定义，不在本 ADR 重复定义。
4. **与 ADR-0027 的关系**：本 ADR `Accepted` 后，ADR-0027 标 `Superseded`；`malloc`/`realloc`/`free` 保留符号在 win64 宿主目标继续作为**兼容实现**存在，但不再是唯一合法分配契约。`new`/`delete` 语义是否切换为 trait/RAII 路径，由第 3 题（RAII）的迁移 ADR 决定，本 ADR 不改 `new`/`delete` 的现行 lowering。
5. **标准库落点**：trait 定义归 ADR-0030 的 `alloc` 层，`alloc` 层容器带显式 `Allocator` 参数；`core` 层保持无堆。纯用户态 `Arena` 是 v1 的首个参考实现（基于游标、整块重置，不依赖 OS/物理页）。Buddy / SLUB / TLSF 不在本仓实现。
6. **诊断**：未显式传入分配器却调用需要分配的 `alloc` 层 API 时报 `compile_error`；freestanding 目标下未定义/未 `extern` 声明分配器仍沿用 ADR-0027 的可读诊断文案（含 `malloc`/`free` 关键词），直到迁移 ADR 改变该语义。
7. **8086-rom**：维持 FR-28 既有拒绝，不提供 16 位分配器。
8. **双前端**：C11 与 L2 同步实现；固定点 12 模块 SHA256 一致。

## 理由

- **复审触发条件已满足**：ADR-0027 把"出现 `Allocator` trait 体系的首个需求方"写成了自己的复审条件；本提案不是从外部推翻它，而是执行它写明的自检路径。
- **前置能力已实测而非假设**：TC-0111/0112/0113 修复后，函数指针能返回 `pointer(T)`、能在重载取址时正确消歧、能按类型切分复合参数；`spike` 实测 IR 为平台无关的 `call.indirect`，说明静态分派不需要新机制。原第 1 题 spike 中"L2 不能返回 pointer"的阻断已清除。
- **静态单态化守住裸机约束**：选中 A 而非 C 的直接判据是 ADR-0028 的约束"不引入 RTTI、虚表、动态分发"——静态单态化与之兼容，动态擦除与之正面互斥。把后者拆成需复审的 v2，既尊重第 1 题的方向，又守住第 8 题的分阶段原则。
- **否决 B 的证据**：容器各自带 allocator 参数而不统一为 trait，等于把"多套分配风格"制度化；第 6 题已确认错误风格不统一会在交界处反复漏掉 OOM。
- **否决 C 的成本证据**：第 4 题已确认 matum 语法是"圆括号 + 函数名式内建"，RFC 是 Rust 风格；全盘迁移要同时翻修 lexer/parser、双前端、自举固定点和全部存量测试，门禁失败时无法定位。
- ** Sized Free 的依据**：省去元数据反查并支持调试期校验；ADR-0027 否决三参数 `realloc` 包装的原因是 MASM mangle 冲突，本 ADR 通过 trait 方法签名表达 size/align，不改保留符号签名，因此不重蹈该冲突。

## 后果

- **正面**：
  - 分配来源显式化，Arena/Pool 等定制分配器有了统一契约，接住 next-gen 蓝图与 OS/Shell 需求。
  - 静态单态化保持零运行期开销，与 freestanding / 无堆目标兼容。
  - 释放带 size/align，为后续调试期校验留出落点。
- **负面**（必填）：
  - ADR-0027 从唯一契约降为兼容实现，维护两套分配路径直到迁移完成；`new`/`delete` 的最终语义仍悬而未决。
  - 双前端类型系统、签名注册、`irgen` 单态化、mangling、自举固定点全部要动，是本轮成本最高的一刀。
  - `Result(T,E)` 只能表现为参数化 struct（无 ADT、无模式匹配、无 `?`）；调用方忘记检查 tag 仍会读到未初始化字段，"Fallible by Default"在阶段二语法糖落地前只停留在结构层。
  - 静态单态化带来实例数与编译时间增长（ADR-0028 已登记的负向后果）。
  - 动态擦除被推迟，若 ADR-0028 长期不复审，跨模块通用容器接口无法统一。
- **中性 / 后续义务**：
  - 批准时已同步（TC-0115）：新增 FR-33、`07-traceability.md` FR-33 行、`03-requirements.md` 需求表、`05-high-level-design.md` 双前端对照、`06-low-level-design.md` 类型与诊断契约、`02-glossary.md` 术语。
  - ADR-0027 已改 `Superseded` 并在正文顶部写明替代者；ADR-0028 条款**未失效**（v1 纯静态单态化不触发运行期分派），动态擦除启用时另开复审 ADR。
  - 独立 ADR（待开）：`Result(T,E)` 阶段一、借用检查器、`Box(T,A)` 自动 Drop、`AllocFlags.Atomic` 静态检查、动态擦除复审；trait 语法与双前端实现任务卡。
  - 独立任务卡与测试：trait 正例、未传分配器负例、双前端固定点复验。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 是 | trait 解析与单态化限定在 `irgen`，不得引入 `backend → irgen` 反向依赖；实现时须审查 |
| I-02 | 是 | 静态分派在 irgen 消解，IR 只见具体实例；不得出现虚表相关的平台 ABI 细节 |
| I-03 | 是 | 方法选择与单态化实例解析只在 `irgen` 发生一次，发射阶段不复推 |
| I-04 | 否 | 不改变外部汇编器/链接器出口 |
| I-05 | 是 | 双前端同步实现，固定点 12 模块 SHA256 一致 |
| I-06 | 是 | trait 能力须配正例 + `compile_error` 负例（断言诊断片段） |
| I-07 | 是 | 本 ADR 已 `Accepted`，但 v1 尚未实现；设计/追踪文档须标注目标态，不写成既有能力 |
| I-08 | 是 | 本文件新增 0.1、批准升 0.2；索引与 ADR-README 同批升版 +0.1 |
| I-09 | 否 | 不涉及生成物 |
| I-10 | 是 | 本 ADR 是 L3 变更的授权记录；具体语法/代码仍由独立 ADR + 任务卡授权 |
| I-11 | 是 | 已新增 FR-33 并同步追踪矩阵行；代码/测试行待后续切片补 |
| I-12 | 否 | 平台代码边界不变 |

## 复审触发条件

- ADR-0028 就"运行期动态分发"复审通过，或出现首个跨模块通用容器接口需求方——启动动态擦除切片。
- 出现第二个需要分配的容器类型而仍无法共享 trait 契约——复审 v1 的签名族是否过窄。
- 双前端固定点连续两次失败且定位到 trait 单态化差异——暂停实施并复审分派策略。
- `Result(T,E)` 阶段一 ADR 未通过且已有三个以上 trait 消费方——复审是否允许阶段一改用现有 null + 错误码桥接。
- atalanta 仓的分配器实现需要不同的契约形状（如必须传 `flags`）——本 ADR 与跨仓边界一并复审。

## 关联

- 决策来源：`.workbuddy/memory/2026-12-21.md`（2026-12-21 八题交互式方案评审）
- 外部输入：《Matum 内存管理与分配器规范（RFC）》（用户提供，非本仓受控文档）
- 需求：FR-11（`new`/`delete`）、FR-13（函数与调用约定）、FR-31（单态化泛型）、FR-28（8086-rom 拒绝）、NFR-01（确定性）、NFR-05（诊断可定位）
- 文档：`design/next-gen-architecture.md`（蓝图标注 Draft）、`design/memory.md`、`implementation/memory-implementation.md`、`06-low-level-design.md`
- ADR：ADR-0026（函数指针，已落地）、ADR-0027（堆钩子，触发本复审）、ADR-0028（单态化泛型）、ADR-0030（三层 stdlib）、ADR-0032（unsafe 边界）
- 追踪矩阵：`07-traceability.md`（已新增 FR-33 分配器契约对应行，实现/测试证据待后续切片补）
