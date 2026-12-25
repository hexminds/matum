---
title: 显式布局属性（packed、align(N)）、统一裸 struct 默认布局与存储地址对齐承诺
adr_id: ADR-0049
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: false
---

# ADR-0049 显式布局属性（packed、align(N)）、统一裸 struct 默认布局与存储地址对齐承诺

## 状态

`Accepted`（2026-12-25 用户确认批准，L2；由 TC-0161 实施）

本 ADR 是 `docs/plan/type-system-and-utf8-plan.md` **T0 ③** 的决策，同时修订 TC-0046 遗留的 C11/L2 裸 struct 默认布局分歧（登记为 BUG-061），并补齐「`align_of(T)` 只是类型元数据、变量真实地址未对齐」的缺口（登记为 BUG-062）。

## 背景

1. **既有布局模式**：`#[layout(auto)]`（按字段对齐降序稳定重排本 struct 自有字段）、`#[layout(C)]`（自然字段对齐）、`#[layout(packed)]`（字段对齐 1）已在 C11 与 L2 实现（TC-0046）。内核硬件描述符、页表项、DMA 描述符与 x86 段描述符等常写 `#[packed]`，且常要求结构体首地址满足 16 字节对齐。
2. **默认布局分歧（BUG-061）**：C11 的 `LAYOUT_DEFAULT` 沿用 TC-0046 之前的兼容规则（字段对齐最小 4、`total_align` 初值 8），而 L2 mode 0 走自然字段对齐路径（字段对齐 min 1、`total_align = max(字段对齐)`、`size_of` 最小 8）。同一裸 struct 在 C11 为 `size=16, align=8`，在 L2 为 `size=12, align=4`。
3. **类型对齐与存储地址脱节（BUG-062）**：类型 `total_align` 已存入布局表并供 `align_of` 读取，但 C11 栈槽分配（`slot_add`）与全局 `.data` 发射、L2 `add_local_ex` 与全局 `.data` 发射均未按 `total_align` 对齐。实测全局 `struct` 变量地址 `% 16` 可为 3 或 6，仅把 `size_of` 补齐到 16 的倍数不能保证数组元素或相邻变量地址对齐。
4. **工具链实测事实**：
   - C11 与 L2 的 x64 函数（main、普通函数、class 方法）在 `push rbp; mov rbp, rsp` 后 `rbp ≡ 0 (mod 16)`；帧内偏移若按 A（A ∈ {1,2,4,8,16}）对齐分配，局部变量地址即满足 `% A == 0`。
   - ml64 在默认 `.data` 段支持 `ALIGN 1/2/4/8/16`（`ALIGN 64` 报 `A2189: invalid combination with segment alignment`）；L2 汇编产物经 `tatum --syntax=masm` 汇编，同样接受 `ALIGN 16` 与 `ALIGN 8`。
   - Win64 `malloc` 返回 16 字节对齐指针，因此 v1 上限 N ≤ 16 对堆上 `new` 实例同样成立。

## 约束

- **I-02 平台无关 IR**：`src/ir/` 不新增任何汇编助记符、伪指令或寄存器名；布局与对齐属编译期类型/目标元数据。
- **I-03 语义只解析一次**：字段偏移、`size_of`、`align_of` 在 AST/类型注册或 L2 struct 注册阶段一次算定，后端只按结果放置栈槽/全局地址，不重算字段偏移。
- **I-05 双前端一致**：C11 与 L2 对 `#[packed]`、`#[align(N)]`、裸 struct 默认布局与诊断文案保持同口径。
- **I-08 确定性**：属性按源码出现顺序处理，布局排序沿用稳定排序，不引入哈希遍历顺序。
- **C6 向后兼容**：显式 `#[layout(auto/C/packed)]` 的字段排序/字段对齐规则不改；存量改动仅限用户已批准的裸 struct 默认布局统一。

## 备选方案

| 方案 | 说明 | 结论 |
| --- | --- | --- |
| 方案一：`#[packed]` 作 `#[layout(packed)]` 等价别名，`#[align(N)]` 只抬 `total_align` 不动字段偏移 | 与 C `__attribute__((packed, aligned(N)))` / Rust `repr(packed, align(N))` 心智一致；改动集中在类型对齐与存储放置 | **采纳**（用户 2026-12-25 拍板） |
| 方案二：`#[align(N)]` 同时把每个字段对齐抬到 N | 改变字段偏移且对 `packed` 产生矛盾语义（字段既紧凑又按 N 间隔） | 否决 |
| 方案三：v1 允许 N 到 4096 | ml64 默认段内 `ALIGN >16` 直接报 `A2189`；高对齐需自定义段/链接器脚本切片与跨平台段对齐契约，远超 T0③ 最小闭环 | 否决（列入复审触发） |
| 裸 struct 默认保持 C11/L2 分歧 | 内核结构体跨前端尺寸不一致，破坏 I-05 | 否决（用户拍板统一为自然字段对齐 + C11 保留 min size 8） |
| `#[packed]` 挂错目标时报独立文案 `packed attribute ...` | 与「等价别名」定义多一套分支；复用 `layout` 检查路径更一致 | 否决（统一报 `layout attribute must precede a struct or class`） |

## 决策

### D1 `#[packed]` 语法与语义

- 形式：`#[packed]`（不带括号，紧跟 `]` 结束）。
- 语义：完全等价于 `#[layout(packed)]`，写入同一个布局模式槽（`LAYOUT_PACKED`）：字段对齐均为 1，字段偏移从 0 连续累加，无 `#[align(N)]` 叠加时 `total_align = 1`、`size_of` 最小 1 且向上补齐到 `total_align` 整数倍（`total_align = 1` 即不变）。
- 目标限制：只能修饰 `struct` / `class`（含 `public`/`package`/`private` 可见性前缀）。挂在函数、`let`、`enum`、`type`、`module` 等其他目标上时报错并编译失败：
  `layout attribute must precede a struct or class`（与 `#[layout(packed)]` 完全一致，行号取 `#[packed]` 所在行）。
- 组合：同一声明上多个布局模式属性（`#[packed]` 与 `#[layout(...)]`）按源码顺序后写覆盖先写，结果确定；`#[align(N)]` 与布局模式属性相互独立、可叠加。

### D2 `#[align(N)]` 语法、取值域与布局公式

- 形式：`#[align(N)]`，其中 N 必须是单个整数 token（不接受正负号前缀表达式、浮点字面量、标识符、字符串或任意表达式；十进制或词法器已识别的整数字面量按数值解析后判定）。
- v1 合法取值域：**N ∈ {1, 2, 4, 8, 16}**。超出该集合（N=0、3、5、32、64 等）或不是整数字面量，统一报（行号取 N 或属性所在行，双前端同一文案）：
  `align attribute requires N to be a power of two between 1 and 16`
- 目标限制：只能修饰 `struct` / `class`（含可见性前缀），不能修饰 `enum`。挂错目标统一报（行号取 `#[align(N)]` 行）：
  `align attribute must precede a struct or class`
- 布局公式（`base_total_align` 为该布局模式在不考虑 `explicit_align` 时的总对齐）：
  - `base_total_align`：`packed` 为 1；其余模式为 `max(各字段字段对齐)`（`max_align` 下限 1，类继承时与基类 `total_align` 取 max）。
  - 字段字段对齐：标量/指针按自然宽度对齐（1/2/4/8，上限 8）；非 packed 模式下 `struct` 类型字段的字段对齐取子结构体最终 `total_align`（允许为 16，因此嵌套 `#[align(16)]` 字段偏移也是 16 的倍数）；`packed` 模式下所有字段字段对齐均为 1。`LAYOUT_AUTO` 的排序键保持既有规则，不额外扩展。
  - 字段偏移：`offset = align_up(offset, field_align)` 后加字段大小，**不因 `#[align(N)]` 的 N 改变字段偏移**（N 只通过嵌套 struct 的 `total_align` 影响外层字段的字段对齐）。
  - `total_align`：`max(base_total_align, N)`（未写 `#[align(N)]` 时 N 视为 0/1 等价，取 `base_total_align`）。
  - `size_of`：字段结束偏移向上补齐到 `total_align` 的整数倍；此外 C11 `LAYOUT_DEFAULT` 与 L2 mode 0 保留最小 `size_of = 8`（空 struct / 仅 `u8` 字段且无显式 align 时 `size_of = 8`、`align_of = 1`）；`packed` 无显式 align 时最小 `size_of = 1`。
  - 数组步长：`size_of(T[N]) = N × size_of(T)` 不变；由于 `size_of(T)` 是 `total_align` 的整数倍，数组元素间天然满足 `align_of(T)` 间距。

### D3 裸 struct 默认布局统一（BUG-061）

- C11 `LAYOUT_DEFAULT` 的字段对齐规则改为与 `LAYOUT_C` 完全一致（自然字段对齐、`min 1`，嵌套 struct 用 `sub->total_align`），仅保留最小 `size_of = 8`（与 L2 mode 0 现状一致）。
- L2 mode 0 不改（字段对齐与偏移规则现状已与上述目标一致）。L2 `#[layout(C)]` 既有 `size_of` 最小 8 分支属 TC-0046 既有行为，本卡不改，避免扩大行为变化面。
- 显式 `#[layout(auto)]`、`#[layout(C)]`、`#[layout(packed)]` 的既有偏移规则除「嵌套 `total_align > 8` 的子结构体现在可按真实 `total_align`（≤16）对齐」外不变。

### D4 变量真实存储地址对齐承诺（BUG-062）

对满足 `align_of(T) = A`（A ∈ {1,2,4,8,16}）的 `struct`/`class` 类型 T，在 **x86-64 目标（C11 与 L2）** 下保证：

1. 局部变量（含按值形参落槽、struct 数组的槽位）：`address(v) % A == 0`。
   - 实现约束：C11 在 `slot_add`/`slot_add_reusable` 分配栈槽前按 A 对齐 `stack_size`（A=16 时不复用仅按 8 对齐的 pool 槽位）；L2 在 `add_local_ex` 推进 `next_slot` 前按 A 向上补齐。依赖函数序言 `rbp ≡ 0 (mod 16)` 的既有事实。
2. 全局变量与全局 struct 数组：在符号标签之前发射数据段对齐伪指令（MASM/Tatum `ALIGN A`；GAS 后端对应数据对齐伪指令，仅当 A ≥ 2 时输出），使符号地址满足 `address(v) % A == 0`。
3. 数组元素与嵌套字段：`address(arr[i]) = address(arr) + i * size_of(T)`，由 1/2 与 `size_of` 整除 A 推出；非 packed 嵌套 struct 字段由 D2 的字段对齐规则保证字段偏移为 `sub->total_align` 倍数。
4. 堆对象（`new`）：依赖底层 `malloc` 的 16 字节对齐（v1 A ≤ 16），不新增额外分配器包装。
5. **范围外（本卡不承诺）**：`packed` 结构体内部未对齐标量字段的地址不要求按标量自然对齐（这正是 packed 语义，由编译器后端按字节/非对齐安全方式生成访问，既有路径不变）；8086-rom 目标只承诺 D1～D3 的布局元数据一致，不新增 16 位段/栈对齐发射承诺；N > 16 的高对齐不在 v1。

### D5 L2 内部编码与护栏（`06-low-level-design.md` §12）

- `AST_STRUCT_DECL` 的 `flags` 位分配扩展：bits 0..1 `layout_mode`、bit 2 `must_use`、bits 3..4 `vis`、bit 5/6 函数 `naked`/`interrupt`、bit 7 `is_cls` 保持不变；新增 **bits 8..10 `align_code`**（0 = 未指定，1..5 分别映射 N = 1, 2, 4, 8, 16）。
- 实现须 `grep` 所有读取 struct `flags` 的位置（含 `mono_inst_struct`、可见性、类继承、8086 后端），确认只按上述既有掩码/移位取位、不把 `flags` 整体当枚举值比较，模板克隆自然继承 `flags` 中的 `align_code`。

## 理由

1. `#[packed]` 复用 `LAYOUT_PACKED` 槽位让双前端解析器只需 3～5 行分支，行为零分歧，且天然继承 `layout` 的目标检查与诊断。
2. N 上限取 16 的直接依据是 ml64 默认 `.data` 段 `ALIGN` 上限实测（`ALIGN 64` 报 A2189）以及 `rbp` 16 字节对齐事实；N=16 已覆盖 SSE `xmm` 对齐与常见 16 字节硬件描述符。
3. 默认布局只统一「字段对齐规则」而保留 C11/L2 的 `size_of` 最小 8，既消除 BUG-061 的字段偏移与对齐分歧，又不改变小 struct 既有的栈槽/尺寸下限习惯。

## 后果

- **正面**：硬件描述符可直接用 `#[packed] #[align(16)]` 表达且首地址真实 16 对齐；裸 struct 在 C11 与 L2 的字段偏移与 `align_of` 一致；嵌套高对齐结构体的字段偏移与数组步长正确。
- **负面 / 兼容影响**：
  - C11 裸 struct 布局从「字段最小对齐 4、`total_align` 8」变为自然字段对齐：存量裸 struct 若依赖旧的隐式 padding 槽位大小或字段偏移（不应依赖，偏移应由字段访问器给出）会发生尺寸变化；需全量回归甄别并如实记录。
  - `#[packed]` 与 `#[layout(C)]` 连写时按后写覆盖先写，而不是报重复属性错误；文档明确此顺序语义。
  - 为保持 A 对齐，C11 栈槽与全局 `.data` 可能插入少量 padding 字节；确定性不受影响（同样输入仍逐字节同输出）。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 单向管线 | 否 | 解析在 parser/AST 或 L2 struct 注册，后端只读布局结果 |
| I-02 IR 平台无关 | 是（合规） | IR 不新增任何伪指令/寄存器；数据对齐伪指令只在 `src/backend/` 与 L2 后端发射 |
| I-03 语义一次 | 是（合规） | `total_size`/`total_align`/字段偏移在类型注册阶段算定，后端不重算字段偏移 |
| I-04 外部工具链 | 否 | 继续用 ml64 / tatum 汇编数据对齐伪指令，不自研汇编器 |
| I-05 双前端一致 | 是（正向修复） | 消除 BUG-061 默认布局分歧，`#[packed]`/`#[align(N)]` 双前端同契约同诊断 |
| I-06 测试覆盖 | 是（合规） | 正例、边界（N=1/16、packed 叠加、空 packed）、负例（N=0/3/64、非字面量、错目标）齐全 |
| I-07 状态如实 | 是（合规） | ADR 先 Accepted 契约、实现状态在代码落地后再标已交付 |
| I-08 确定性 | 否 | 源码顺序覆盖属性，输出完全确定 |
| I-09 String 布局 | 否 | 不改 `String` `{ptr, len}` 布局 |
| I-10 变更受控 | 是（合规） | L2 已立 TC-0161 并新建本 Accepted ADR |
| I-11 无新依赖 | 否 | 仅用既有标准库与外部汇编器 |
| I-12 自举闸门 | 否 | L2 12 模块源码自举，固定点复验 |

## 复审触发条件

1. 出现要求 N=32/64/4096 的页表/缓存行/页粒度结构体需求（触发高对齐段与链接器段对齐契约 ADR）。
2. `#[packed]` 结构体中的非对齐字段读写在某后端产生未对齐访问错误（x86 硬件不 trap，但若未来迁移严格对齐架构或跨 ABI 传值）时触发 packed 字段访问降级为逐字节拷贝评审。
3. L2 解析器在 `sp.flags` bits 8..10 之外新增 struct 属性编码冲突时，触发 `flags` 拆分为独立字段重构。

## 关联

- 需求：FR-36（本 ADR 主需求）、FR-30（x64 裸机内核能力）
- 关联 ADR：ADR-0047（`extern let`，内核外部符号配套）、ADR-0037（带负载枚举布局，不在本卡改布局）、ADR-0014（8086-rom 目标门禁）、ADR-0022（`x64-freestanding`）
- 缺陷：BUG-061（C11/L2 默认布局分歧）、BUG-062（struct 全局/局部变量地址未按对齐排放）
- 任务卡：TC-0161
- 文档：`docs/03-requirements.md`、`docs/05-high-level-design.md` §3、`docs/06-low-level-design.md` §4/§6/§12、`docs/design/keywords.md` §3、`docs/07-traceability.md`
