---
title: panic 与 #[panic_handler]
adr_id: ADR-0051
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-26
source_of_truth: true
---

# ADR-0051：panic 与 `#[panic_handler]`

## 状态

`Accepted`（2026-12-26 用户批准：按「条件式」freestanding 处理器要求定稿——仅当程序使用 `panic` 内建时才强制要求唯一处理器；
`panic` 取「编译器内建」形态，hosted 默认行为为 stderr 打印 `panic: <msg>` + 退出码 101）。
对应 `docs/plan/next-phase-plan.md` NP-05（Wave 2 B1 收口）；实施见 `.ai/task-cards/TC-0172-panic-and-panic-handler.md`。

## 背景

`docs/plan/next-phase-plan.md` 的 Wave 2 把「`panic` 与 `#[panic_handler]`」列为 NP-05。语言至今没有统一的
「不可恢复错误」入口：`Result(T,E)` + `?`（ADR-0036 / ADR-0039）只覆盖**可恢复**的错误传播；
裸机目标（`--target=x64-freestanding`，FR-30）更缺一个可移植的终止原语。`docs/06-low-level-design.md` §8
的三层标准库（ADR-0030）里，`core` 层无堆无 OS、`std` 层依赖宿主，而「程序不可恢复地终止」这件事在两层之间
没有落点——UEFI（ADR-0031）与 atalanta 内核都需要它。

当前缺口具体表现为三条：

1. hosted（默认 win64）程序遇到不可恢复错误只能 `return` 一个整数或直接退出，**没有统一诊断**，
   也没有统一退出码，跨项目比对困难。
2. freestanding 程序没有「用户提供的终止处理器」概念，无法在无 OS 环境下自定义终止行为
   （写 MMIO、停机、切页表）。
3. 语言面没有 `panic` 概念，内建名 `panic` 目前只是自由标识符。

## 约束

- 与 ADR-0030 三层标准库一致：`panic` 不得依赖堆或 OS 服务，否则 freestanding 无法裁剪。
- 与 ADR-0030 决策 2「一律显式 import，编译器不隐式注入」方向一致：`panic` 的实现不得靠编译器
  向用户程序隐式注入符号。
- 与 ADR-0022（`--target=x64-freestanding` 无运行时契约）一致：freestanding 目标不注入宿主胶水，
  终止行为由用户程序自己给。
- I-05 双前端同步；I-06 能力正例 + 负例诊断；I-10 ADR 先行（本 ADR）。
- 当前语言无宏系统、无 `never` 类型（`!` 属 NP-14 / T4），本 ADR 的设计不得依赖二者。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A：`panic` 为**编译器内建**，`#[panic_handler]` 标用户函数 | 免跨模块符号注入；freestanding 裁剪干净；调用点即诊断点 | 内建名进入语言面；未来升格宏需再设计 | **采纳** |
| B：`panic` 为 `core` 层标准库函数 | 与三层库形态一致 | 库函数要调到用户程序里的处理器，编译器必须隐式注入符号（违 ADR-0030 决策 2 方向）；freestanding 另需机制传递处理器 | 拒绝 |
| C：`panic!` 宏 | 可携带调用点位置，形态贴近 Rust | 当前无宏系统（属 NP-14 / T4）；宏展开点难以双前端一致；诊断契约需另立 | 拒绝（推迟到 NP-14 复审） |
| D：freestanding 处理器**无条件**必需 | 与 Rust 语义一致；保证每个裸机程序都有终止路径 | 每个不 panic 的裸机程序都要写处理器；缺失诊断无处挂位置；既有 freestanding 用例需全量改写 | 拒绝（见决策 4） |
| E：freestanding 处理器**仅在使用 `panic` 时**必需 | 负担最小；缺失诊断可挂在 `panic` 调用点 | 不用 `panic` 的程序没有终止入口（由用户自选 `ud2`/`hlt`，现状不变） | **采纳** |

## 决策

1. **`panic` 是编译器内建**：语法 `panic(msg: String): void`，与 `volatile_read` / `atomic_load` 同族
   （编译器识别的名字，不占用标准库命名空间）。`String` 是 `{ptr,len}` 胖指针（ADR-0008），在 `core` 层无堆，
   因此 freestanding 可用。
2. **处理器形态**：`#[panic_handler] unsafe function handler(msg: String): void`。
   - 必须 `unsafe`（与 `#[interrupt]` 一致：处理器通常要碰 MMIO 或停机）；
   - 签名固定为 1 个 `String` 参数（按 LLD §3 传 2 个整数槽）；
   - 处理器可定义在任意模块，但**全程序至多一个**；
   - 语言暂无 `never` 类型，「处理器不得返回」靠编译器在其返回点追加目标相关的终止序列兜底
     （hosted：`ExitProcess`；freestanding：`ud2`），因此处理器提前返回也不会让程序继续跑。
3. **hosted 默认行为**：未提供处理器时，`panic(msg)` 向 stderr 打印 `panic: <msg>` 并以**退出码 101** 终止
   （退出码写死为 101，便于跨项目比对；不用宿主 `abort()`，以免退出码随 CRT 变化而漂移）。
   hosted 下用户提供的处理器**优先于**默认行为。
4. **freestanding 要求**：程序**使用 `panic` 内建时**，必须提供恰好一个处理器：
   - 缺失 → 编译期诊断 `error: freestanding target requires a #[panic_handler] function`，
     挂在 `panic` 调用点（带 `文件:行:`）；
   - 重复 → 编译期诊断 `error: duplicate #[panic_handler] function`，挂在第二个处理器声明处（带 `文件:行:`）；
   - hosted 目标下处理器可缺省（走默认行为），但同样禁止重复。
5. **8086-rom**：显式拒绝 `panic` 内建与 `#[panic_handler]`（沿用 FR-28 的显式拒绝范式，不静默降级）。
6. **落地切片**（实施另开任务卡）：S1 语言面与诊断（内建识别 + 属性解析 + 缺失/重复诊断）、
   S2 hosted 默认行为与退出码、S3 freestanding 处理器接线与终止序列；
   C11（`src/`）与 L2（`compiler/src/`）双前端锁步。
7. **需求同步**：实施时在 FR-19 增补 `panic` 入口，在 FR-30 增补 freestanding 处理器要求，
   并同步 `docs/07-traceability.md`。

## 理由

`panic` 要同时满足两个相反方向：hosted 要有开箱即用的诊断，freestanding 要能完全自定义。
把它做成「编译器内建 + 用户可选处理器」，就让「终止行为」成为**目标契约**而不是「库实现」：
编译器知道当前目标，据此选择默认实现或用户实现；用户处理器用属性声明，编译器在调用点直接发射对其符号的调用，
既不需要跨模块符号注入，也不破坏 freestanding 的裁剪边界。

## 后果

- 正：hosted 有统一诊断与退出码；freestanding 有可移植的终止原语入口；为 UEFI（ADR-0031）与 atalanta 内核留出落点。
- 负：内建名 `panic` 进入语言面，未来若升格为 `panic!` 宏需处理同名共存（复审触发条件已列）。
- 负：暂无 `never` 类型，「处理器不得返回」只能靠追加终止序列兜底，静态强度弱于 Rust。
- 负：hosted 退出码 101 是新约定，与 Windows 惯例（`abort()` → 3）不同，需在诊断契约与用例中写死。
- 中性：诊断文案与退出码成为公开契约的一部分（LLD §6 诊断契约、§3 调用约定需同步）。

## 不变量合规检查

| 不变量 | 影响 | 说明 |
| --- | --- | --- |
| I-02 | 是 | `src/ir/` 不引入任何方言文本；终止序列由后端按目标发射 |
| I-03 | 是 | `panic` 是编译期内建识别，语义只在前端 / IR 阶段判定一次 |
| I-05 | 是 | 双前端同步实施 |
| I-06 | 是 | 缺处理器 / 重复处理器负例 + 自定义处理器正例，均带诊断文本断言 |
| I-10 | 是 | L2 变更，ADR 先行（本 ADR） |

## 复审触发条件

- 引入 `never` 类型（NP-14 / T4）后复审处理器签名（可否改为 `-> !`）。
- 引入宏系统后复审 `panic` 是否升格为 `panic!` 宏，以及同名共存规则。
- UEFI（ADR-0031）或 atalanta 内核落地时，复审 freestanding 终止序列（`ud2` vs `hlt` vs 页表切换）。
- 出现第四层标准库（如 `proc_macro`）需求时，复审 `panic` 的层次归属。

## 关联

- `docs/plan/next-phase-plan.md` NP-05（Wave 2 B1 收口）
- ADR-0008（`String` 胖指针）、ADR-0022（freestanding 无运行时契约）、ADR-0030（三层标准库）、
  ADR-0031（UEFI）、ADR-0036 / ADR-0039（`Result` 与 `?`，可恢复路径）
- `docs/06-low-level-design.md` §3（调用约定）、§6（诊断契约）、§8（预置库契约）
- FR-19、FR-30；I-03、I-05、I-06、I-10
