---
title: 显式分配器 v1 第一刀：trait 声明、签名注册与静态单态化分派
adr_id: ADR-0035
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-22
source_of_truth: false
---

# ADR-0035 显式分配器 v1 第一刀：trait 声明、签名注册与静态单态化分派

## 状态

`Accepted`（2026-12-21 批准，L3；用户同日确认三项设计点并授权开工）

本 ADR 是 ADR-0034 决策 1/2/3 的**首个实现切片**：把 `Allocator` trait 从契约落到可编译、可测试的机制。对应需求 FR-33，属 L3 变更（新增语言关键字 + 类型系统契约）。实施范围以 TC-0116（Confirmed）为准；具体语法、注册/检查机制、诊断按本 ADR 决策 1～9 执行。

**实施状态（2026-12-21）**：TC-0116 第一刀已落地——C11 与 L2 双前端实现 trait 声明、`A: TraitName` 约束、签名族注册/一致性校验与静态单态化分派；`tests/allocator/` 6/6（C11 与 L2），L2 固定点 12 模块 SHA256 一致。本 ADR 范围限于第一刀；`Allocator` 完整签名族（`free_raw`/Sized Free 校验）、`alloc` 层容器显式分配器参数、未传分配器调用诊断、`Arena` 参考实现与 `Result(T,E)` 推广仍未实现。

**实施状态补充（2026-12-22，TC-0122 第二刀）**：补全决策 7 中的重复 trait 名诊断（C11 与 L2 均报 `duplicate trait '<Name>'`），补齐 `Allocator` 完整签名族（`alloc_raw` + `free_raw`/Sized Free）与多实现/多约束类型参数的校验用例，并交付纯用户态 `Arena` 单文件参考实现样例（`tests/allocator/test_trait_full_allocator_arena.mtm`，基于游标与共享状态，不依赖 OS/物理页）；同时修复 L2 泛型函数返回参数化 `Result(T,E)` 时模板标记被类型使用点覆盖的缺陷（BUG-033）。`alloc` 层标准库模块与容器显式分配器参数、未传分配器调用 `compile_error`、`Result(T,E)` 推广仍未实现；跨模块 trait 实现/导出泛型/结构体按值返回缺口已记账 BUG-031/032。

**实施状态补充（2026-12-22，TC-0125 第三刀）**：落地 `alloc` 层标准库模块 `src/lib/alloc.mtm`（`module alloc;`，导出 `Result(T,E)` 参数化别名、`Allocator` trait、纯用户态 `Arena`/`ArenaState` 参考实现与显式分配器容器 `VecCore` 及 `vec_init`/`vec_push`/`vec_deinit`），容器操作显式携带分配器参数；容器名 `VecCore` 规避 prelude 无模块声明 `class Vec` 的全局结构体注册表同名字段覆盖。新增正例 `test_alloc_layer_vec`（`import "alloc"` + `VecCore` 完整生命周期，输出 7/9/16/12/16/1/20）与负例 `err_missing_allocator_arg`（未显式传入分配器报 `cannot infer type arguments for generic function`）；`tests/allocator/` 扩至 14 条（6 正例 + 8 负例），C11 与 L2 双前端 14/14 通过，固定点 12 模块 SHA256 一致。同时修复 L2 裸库名导入（`import "alloc"`，`mod_idx=-1`）下结构体注册表模块归属标记未写入、导致字段偏移错误与栈越界的缺陷（BUG-037，`codegen_x64.mtm` 的 `struct_reg_collect_mod`）。`Result(T,E)` 推广仍未实现；跨模块 trait 实现/导出泛型/结构体按值返回缺口已记账 BUG-031/032。

**用户已确认的三项设计点**（2026-12-21）：决策 1 的「首参隐含实现类型、不引入 `Self` 关键字」、决策 3 的「`A: TraitName` 约束标注」、决策 6 的「本刀包含最小 Result 形状（type 参数化别名），错误码暂用 `i32`」。

## 背景

以下为已核实事实：

1. ADR-0034（Accepted，0.2）冻结 v1 契约：`Allocator` trait + 静态单态化分派；动态擦除不在 v1，须先复审 ADR-0028。决策 1 明确"最终语法细节由 LLD 定稿，本 ADR 只冻结语义边界，不冻结具体 token 序列"——**本 ADR 即该定稿处**。
2. ADR-0028（Accepted，0.5）的单态化泛型已落地：代码与 `tests/generics/` 实际语法为方括号泛型函数 `function probe[T](): i32`、参数化类型别名 `type Box(T) = struct { ... }`，实例符号 `__T<hash>`（FNV-1a 32 位）；`irgen` 阶段展开。
3. `trait` 在 `src/`、`compiler/src/`、`tests/` 全树无任何出现，**未被占用**，可作为新关键字引入而不破坏存量源码。
4. class 方法语法 `function name(args): ret { ... }` 已落地并有测试（`tests/class/test_class_basic.mtm`）；函数重载按参数模式消歧、歧义报 `compile_error`（FR-13）已落地。
5. ADR-0034 前置能力已修复并上线：TC-0111/0112/0113/0114 使函数指针可返回 `pointer(T)`、重载取址正确消歧、复合参数正确切分、C11 诊断缓冲区不再复用；BUG-022/023/024 均 Fixed。
6. ADR-0034 决策 3 规定 trait 方法返回参数化 `Result(T,E)`，采用 ADR-0028 决策 2 允许的 `type Result(T,E) = struct { ok: T; error: E; }` 形式（非 enum、无模式匹配）。该形状**可直接用已落地的 type 参数化别名表达**，不构成本刀阻断。
7. 2026-12-21 21:51 用户拍板：动态擦除不进 v1，等 ADR-0028 复审。

## 约束

- I-01：管线单向；trait 解析、签名注册、一致性校验、单态化全部在 `irgen` 完成，不得新增 `backend → irgen` 反向依赖。
- I-02：`src/ir/` 与平台无关；分派不得在 IR 中出现寄存器名、汇编助记符、方言文本；动态擦除的虚表相关 ABI 细节一律不进本刀。
- I-03：方法签名匹配、trait 一致性检查、单态化实例解析只在 `irgen` 发生一次，发射阶段不二次推断。
- I-05：C11 与 L2 双前端同步实现，根 `bootstrap.ps1` 固定点 12 模块 SHA256 一致。
- I-06：每个 trait 能力须有正例与 `compile_error` 负例，负例断言诊断文案片段。
- I-07：本刀实施前设计/追踪文档须标注目标态；第一刀落地后（2026-12-21，TC-0116）按实际实现范围更新为部分实现，未实现面仍须显式标注，不得写成既有能力。
- I-10：新增语言关键字属 L3，须本 ADR `Accepted` + 用户显式批准 + 任务卡后才可改代码。
- I-11：能力须可追到 FR-33 / 设计 / 本 ADR / 模块 / 测试。
- 语法骨架保持（ADR-0034 约束）：圆括号类型实参、`pointer(T)`、`dereference(p)`、`ref(T)`；不引入尖括号、`ptr`、`p.*`、`[]T`、`using allocator`、`Self` 关键字。
- v1 仅静态单态化分派：无虚表、无 RTTI、无运行期间接调用；不预留运行期分派路径（ADR-0034 决策 2）。
- 不引入全局可变分配器状态、不引入启动期函数指针注册（ADR-0027 否决理由继续有效）。
- 本刀范围有限：不落完整 `Result` 推广（错误码枚举化 / 全库迁移另开 ADR）、不落借用检查器、不落 `Box(T,A)` 自动 Drop、不落 `AllocFlags.Atomic`、不落完整 `Arena` 实现、不落容器参数化改造。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A（采纳）新增 `trait` 声明签名族；泛型函数的类型参数用 `A: TraitName` 标注约束；`irgen` 单态化时静态校验具体类型提供了匹配签名的实现，再展开为直接调用 | 与 ADR-0028 圆括号泛型同构；零运行期开销、无虚表/RTTI；一致性检查落在 irgen，符合 I-03；诊断可定位到具体缺失签名 | 新增 `trait` 关键字与约束标注语法；签名注册与一致性检查是 irgen 新机制；双前端与固定点需重做 | 采纳 |
| B：用已落地的函数指针表（struct 字段回调）模拟 trait，靠 TC-0111～0113 能力 | 零新语法；spike 已证可行 | 走运行期间接调用，实质是动态擦除，正面冲突 ADR-0028 与 ADR-0034 v1；无 trait 一致性静态检查 | 否决，理由：违反 v1「无运行期分派」硬约束 |
| C：不做 trait 声明，只给容器加显式 allocator 函数参数（结构式鸭子类型） | 改动最小 | 无命名契约、无签名族一致性检查；等价于 ADR-0034 备选 B 的否决理由 | 否决，理由：不形成契约 |
| D：显式 `impl Trait for Type { ... }` 块声明实现 | 实现关系显式、可审计 | 新增 `impl`/`for` 两个关键字与独立语法；对 v1 首个契约属过早设计，且 ADR-0034 限定 v1 唯一新增关键字为 `trait` | 否决，理由：超出 ADR-0034 的 v1 语法边界；实现关系可由「按名 + 签名匹配」直接判定 |

## 决策

采纳 A。本刀定稿以下语义边界与语法（**具体 token 序列在本 ADR 定稿，取代 ADR-0034 的"待 LLD 定稿"占位**）：

1. **新增 `trait` 关键字**（v1 唯一新增关键字）。声明形式为圆括号签名族，方法签名以分号结尾、无函数体；签名中的第一个参数隐含为"实现类型"，不写 `Self`：

   ```
   trait Allocator {
       function alloc_raw(size: usize, align: usize): Result(pointer(byte), i32);
       function free_raw(p: pointer(byte), size: usize, align: usize): void;
   }
   ```

   语义：`Allocator` 要求实现类型提供名为 `alloc_raw`/`free_raw` 的函数，其签名为「声明签名前面补一个实现类型参数」。错误码 `i32` 为最小占位，错误码枚举化由后续 ADR 处理。

2. **实现方**：以普通函数提供签名匹配的实现，靠第一参数类型区分不同 allocator（复用既有函数重载消歧，无需显式 impl 块）：

   ```
   struct Arena { cursor: usize; base: pointer(byte); cap: usize; }
   function alloc_raw(a: Arena, size: usize, align: usize): Result(pointer(byte), i32) { ... }
   function free_raw(a: Arena, p: pointer(byte), size: usize, align: usize): void { ... }
   ```

3. **约束标注**：泛型函数的类型参数用 `A: TraitName` 标注，写在类型参数表内（复用 ADR-0028 `function name[T]` 语法，仅给 `T` 追加 `: TraitName`）：

   ```
   function allocate[A: Allocator](a: A, n: usize): Result(pointer(byte), i32) {
       return alloc_raw(a, n, 8);
   }
   ```

   泛型函数体内对 trait 方法的调用 `alloc_raw(a, ...)` 在单态化前不解析重载；单态化后才按实参具体类型解析。

4. **签名注册与一致性检查**：`irgen` 建立 trait 签名族注册表。对每个 `A: TraitName` 约束，在单态化 A 为具体类型时，逐条检查该具体类型是否提供「声明签名前补实现类型参数」后完全匹配的函数（名字、参数类型序列、返回类型）；缺失或不匹配报 `compile_error`，文案含 trait 名、缺失方法名与期望签名片段。检查只做一次（I-03）。

5. **静态单态化分派**：`allocate(Arena)` 展开为具体实例（符号沿用 `__T<hash>` 规则），调用点解析到 `alloc_raw(a: Arena, ...)` 的具体重载，发射阶段只见直接调用 `call`。无虚表、无 `call.indirect`、无函数指针表。

6. **最小 Result 形状**：本刀允许用 ADR-0028 已落地的参数化 struct 别名声明 `type Result(T, E) = struct { ok: T; error: E; };`，供 trait 签名使用。这不是"Result 推广"——推广（错误码枚举化、全库迁移、`?`/模式匹配）仍由独立 ADR 处理。

7. **诊断**：未满足 trait 约束、签名不匹配、把 trait 名当类型用、重复 trait 名、trait 方法带函数体——均报 `compile_error`，文案含可断言片段与文件行号。

8. **8086-rom**：维持 FR-28 既有拒绝，不提供 16 位分配器；trait 声明在该目标上沿用既有拒绝路径，不新增行为。

9. **双前端**：C11 与 L2 同步实现；固定点 12 模块 SHA256 一致。

## 理由

- **对齐 ADR-0028 而非另起机制**：静态单态化分派本质就是"带类型参数的泛型函数 + 类型级约束"，复用已落地的圆括号泛型、实例符号 `__T<hash>` 与 irgen 展开点，改动面最小。
- **否决 B 的实测依据**：spike 证明函数指针表能承载签名族，但那是运行期间接调用（动态擦除），与用户 21:51 拍板及 ADR-0034 决策 2 正面冲突；本刀不采用。
- **否决 D 的范围依据**：ADR-0034 明确 v1 唯一新增关键字为 `trait`；显式 impl 块引入两个新关键字与独立语法，超出 v1 边界，且"按名 + 签名匹配"足以静态判定实现关系。
- **Result 依赖的处理依据**：ADR-0034 决策 3 指定参数化 struct 形状，而 ADR-0028 已落地该能力（type 参数化别名），故本刀可用它写出 trait 签名，不必等"Result 推广"ADR；这样既不阻断第一刀，也不违背 Accepted ADR。
- **可证伪**：若实测发现"单态化前无法延迟解析 trait 方法调用"或"签名匹配与现有重载消歧冲突"，本 ADR 的分派方案即失败，须回到备选方案复审。

## 后果

- **正面**：
  - trait 从契约变为可编译机制，Arena/Pool 等定制分配器有了静态校验的命名契约。
  - 零运行期开销、无虚表/RTTI，与 freestanding / 无堆目标兼容。
  - 一致性检查落在 irgen，诊断可定位到具体缺失签名。
- **负面**（必填）：
  - 新增 `trait` 关键字与 `A: Trait` 约束标注语法，双前端 lexer/parser/AST 均要动。
  - trait 签名注册表与单态化一致性检查是 irgen 新机制，实例数与编译时间增长（ADR-0028 已登记的负向后果）。
  - 错误码暂用 `i32` 占位，调用方需自行判 `ok`/`error`，推广前 ergonomics 差。
  - 动态擦除仍被推迟，跨模块通用容器接口无法统一（ADR-0034 已登记的负向后果）。
- **中性 / 后续义务**：
  - 本 ADR `Accepted` 后须同步 FR-33 追踪矩阵行状态、`05`/`06` 设计文档的 trait 语法与诊断条目、`02-glossary.md` 术语。
  - 独立 ADR：`Result(T,E)` 推广、借用检查器、`Box(T,A)` 自动 Drop、`AllocFlags.Atomic` 静态检查、动态擦除复审。
  - 任务卡：本刀实施卡（TC-0116）及后续切片（TC-0122、TC-0125），含正例/负例/双前端/固定点验收。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 是 | trait 解析/注册/一致性检查/单态化限定在 `irgen`，不得引入 `backend → irgen` 反向依赖 |
| I-02 | 是 | 静态分派在 irgen 消解，IR 只见具体实例；不得出现虚表相关 ABI |
| I-03 | 是 | 签名匹配与一致性检查只在 irgen 发生一次，发射阶段不复推 |
| I-04 | 否 | 不改变外部汇编器/链接器出口 |
| I-05 | 是 | 双前端同步实现，固定点 12 模块 SHA256 一致 |
| I-06 | 是 | trait 能力须配正例 + `compile_error` 负例（断言诊断片段） |
| I-07 | 是 | 本 ADR 已 `Accepted`，但本刀尚未实现；设计/追踪文档标注目标态 |
| I-08 | 是 | 本文件新增即 0.1；索引与 ADR-README 同步升版 +0.1 |
| I-09 | 否 | 不涉及生成物 |
| I-10 | 是 | 新增语言关键字属 L3；本 ADR `Accepted` + 用户批准 + 任务卡前不得改代码 |
| I-11 | 是 | 可追到 FR-33 / 05 / 06 / 本 ADR / 后续测试 |
| I-12 | 否 | 平台代码边界不变 |

## 复审触发条件

- 出现首个需要跨模块共享的通用容器接口（如 `Vec(T,A)` 作为跨模块参数）——复审是否启动动态擦除切片（须先复审 ADR-0028）。
- 单态化实例数导致编译时间或产物体积超过可容忍阈值——复审分派策略或引入实例去重。
- 签名匹配与现有函数重载消歧出现无法消解的冲突——停手复审方案 A。
- 双前端固定点连续两次失败且定位到 trait 一致性检查差异——暂停实施并复审。
- 错误码 `i32` 占位无法满足调用方的区分需求——启动 `Result(T,E)` 推广 ADR。

## 关联

- 需求：FR-33（显式分配器契约，目标态）、FR-13（函数重载与调用约定）、FR-31（单态化泛型）
- 文档：`05-high-level-design.md` §3、`06-low-level-design.md` §4/§5/§6、`02-glossary.md` §1
- ADR：ADR-0026（函数指针，已落地）、ADR-0027（堆钩子，Superseded）、ADR-0028（单态化泛型，语法基线）、ADR-0030（三层 stdlib）、ADR-0032（unsafe 边界）、ADR-0034（本刀的上位契约）
- 追踪矩阵：`07-traceability.md` FR-33 行（本刀落地后由"缺口"转"部分/已覆盖"）
- 任务卡：TC-0116（拟，本 ADR 批准后建）
