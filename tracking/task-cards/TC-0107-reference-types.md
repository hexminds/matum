---
card_id: TC-0107
title: 引用类型 ref(T)/mut ref(T)、只读原始指针 pointer(immut T) 与 const 限定符 第一切片（双前端同步）
level: L3
status: Done
owner: funnyddq
created: 2026-12-21
related_fr: [FR-32]
related_adr: [ADR-0033]
related_task: [C5]
---

# TC-0107 引用类型 `ref(T)`/`mut ref(T)`、只读原始指针 `pointer(immut T)` 与 `const` 限定符 第一切片

## 1. 目标

按 **ADR-0033（Proposed）** 的**已决策**部分，在 C11 前端与 L2 自举前端**同步**落地引用类型构造器、写透语义与 `const` 限定符：`ref(T)`（只读，不可写透）、`mut ref(T)`（可变，可写透）、`pointer(immut T)`（只读原始指针，不可写透），与 `pointer(T)`（可变原始指针）并存；通用 `const` 限定符（不可重赋值绑定：`const i32`、`const pointer(T)`、`const pointer(immut T)`）；写透禁止是纯类型检查（等价 C `const T*`），无需借用检查器；复用指针降级链路，后端零改动；锁步同步（I-05），固定点 SHA256 一致。

ADR-0033 的**三个开放项**（重绑定 / 解引用语法 / 创建语法）裁定前，本卡**只落地已决策部分**，开放项对应能力一律不做、登记为缺口；`pointer` 只读变体（`pointer(immut T)`，决策 6）与 `const` 限定符（决策 7）已裁定。

**本切片仅做 ADR-0033 的「引用类型 + 写透语义」**；「独占性（借用检查器）」「局部逃逸分析」不在 ADR-0033 授权内，**另立 ADR / 任务卡**，本卡明确不做。

## 2. 依据（原文引用）

- ADR-0033 决策（原文）：
  1. 新增 `ref(T)`（只读）与 `mut ref(T)`（可变）两个引用类型构造器，与 `pointer(T)` 同用括号语法；只读引用叫 `ref(T)`，不引入 C++ 式 `const T&` 命名。
  2. **立即强制**：`ref(T)` 禁止写透（`dereference(r) = x` 编译期报错）、`mut ref(T)` 允许写透；纯类型检查，等价 C `const T*`。
  3. **暂不强制**（本卡不做）：`mut ref(T)` 独占性——留给后续借用检查器。
  4. 术语：写透 = `dereference(r) = x`；重绑定 = `r = other`（是否允许待裁定）。
  5. 新增只读原始指针 `pointer(immut T)`（对应 `*const T` / C `const T*`）：`immut` 只出现在 `pointer(...)` 实参内，不单独成类型；cast 纪律——`pointer(T)` → `pointer(immut T)` 免费宽化、反向显式 `cast`。
  6. 新增通用 `const` 限定符（不可重赋值绑定，C `const`）：`const i32`、`const pointer(T)`（`T* const`）、`const pointer(immut T)`（`const T* const`）均允许；`const` 关绑定、`immut` 关 pointee，正交；`const const T` 报错。
- ADR-0033 开放项（原文，本卡**阻塞/不做**）：
  1. 引用是否可重绑定（reseatable）。
  2. 引用解引用是显式 `dereference(r)` 还是自动解引用。
  3. 引用如何创建（复用 `address(x)`，还是新增 `ref x` 语法）。

## 3. 变更级别与理由

L3：新增语言关键字 + 类型构造器 + 语义检查，属语言层变更；ADR-0033 不变量 I-10 明示「L3 变更，ADR 先行」。双前端同步（I-05）强制不可拆分。

## 4. 加载的上下文

- `docs/adr/0033-reference-types.md`：本次设计决策 + 三个开放项（`pointer` 只读变体已裁定为 `pointer(immut T)`）。
- `docs/design/architecture.md` §6.2.1：现有「只有指针、没有引用」结论（待改写）。
- `docs/design/matum-指针与引用类型设计规范.md`：DESIGN-PTRREF（Draft），本 ADR 取其「安全引用」方向。
- `src/ast.h` 类型位编码（`TYPE_POINTER_FLAG`）与 `src/parser.c` `pointer(` 解析分支：引用类型解析的参考实现。
- I-03（irgen 一次性语义检查）、I-05（双前端同步）、I-12（后端平台无关）。

## 5. 允许改动的文件（白名单）

**C11 前端**：
- `src/lexer.c` / `src/lexer.h` / `src/tokens.c` / `src/tokens.h`（`ref`/`mut`/`immut`/`const` 关键字 → `TOK_REF`/`TOK_MUT`/`TOK_IMMUT`/`TOK_CONST`）
- `src/parser.c` / `src/parser.h`（类型位置 `ref(T)`/`mut ref(T)`/`pointer(immut T)`/`const T` 前缀）
- `src/ast.c` / `src/ast.h`（引用类型标志 `TYPE_REF_FLAG`/`TYPE_MREF_FLAG`、只读指针标志 `TYPE_PIMMUT_FLAG`、const 标志 `TYPE_CONST_FLAG`，仿 `TYPE_POINTER_FLAG` 位编码）
- `src/ir/irgen.c` / `src/ir/irgen.h`（`ref(T)`/`pointer(immut T)` 写透禁止检查 + `const` 绑定重赋值禁止检查 + cast 宽化/窄化；I-03 一次性完成）

**L2 自举前端**：
- `compiler/src/lexer.mtm` / `compiler/src/tokens.mtm`
- `compiler/src/parser.mtm`
- `compiler/src/ast.mtm`
- `compiler/src/codegen_x64.mtm`（L2 无独立 IR 层，语义/检查/降级在此）

**测试**：
- `tests/refs/`（新建：正例 + `compile_error` 负例 + 双前端一致）

**受控文档**（实现完成后按 `change-control.md` §5 同步）：见 §10。

## 6. 明确禁止

- 不引入 borrow checker / 生命周期 / 借用检查；不做「独占性」检查（ADR-0033 暂不强制）。
- 不做「局部逃逸分析」——需另立 ADR，本卡越界即回滚。
- **三个开放项未裁定前，不实现**：重绑定、解引用语法（显式/自动）、引用创建语法。
- 不重命名 `pointer`、不引入切片 `[]T`、不引入后缀解引用 `.*`。
- 不改 FR-08 既有 `pointer(T)`/`address`/`dereference` 的行为与 ABI。
- 不改 IR 指令集、调用约定、后端发射逻辑；不触碰 `backend/`、`platform/` 既有期望输出。

## 7. 实现要点

1. `ref`/`mut`/`immut`/`const` 关键字：双前端 lexer 各加 token。
2. 类型位置：`parse_type` 识别 `ref(` 与 `mut ref(`，仿 `pointer(` 分支；`ref(T)` 编码为 `TYPE_REF_FLAG | base`、`mut ref(T)` 为 `TYPE_MREF_FLAG | base`，`base` 复用 8 位域。
3. 写透禁止检查（irgen）：`ref(T)` / `pointer(immut T)` 的 `dereference` 结果是只读左值，作为赋值目标报 `compile_error`；`mut ref(T)` / `pointer(T)` 可写透。诊断固定文案，双前端一致。
4. `pointer(immut T)` 解析：类型位置识别 `pointer(immut `，编码 `TYPE_PIMMUT_FLAG | base`；`immut` 只允许出现在 `pointer(...)` 实参内，`immut i32`、`mut ref(immut T)`、`pointer(immut immut T)` 报错。
5. cast 纪律：`pointer(T)` → `pointer(immut T)` 隐式宽化；反向需显式 `cast(pointer(T), p)`。双前端一致。
6. `const` 限定符：类型位置识别 `const` 前缀，编码 `TYPE_CONST_FLAG | base`；irgen 对 `const` 限定变量的重赋值（`x = ...`）报 `compile_error`；`const pointer(T)` 仍可写透、`pointer(immut T)` 仍可重绑定（正交）；`const const T` 报错。双前端一致。
6. 泛型交互（ADR-0028）：`ref(T[k])`/`mut ref(T[k])` 若本轮范围内出现，仿 `pointer(T[k])` 处理；否则评审时排除并登记缺口。

**阻塞项（开放项）**：引用创建语法、重绑定、解引用语法（显式/自动）未裁定，本卡不实现相关能力，测试与验收也不覆盖。

## 8. 测试计划（先于实现填写）

**红阶段**：先写 `tests/refs/` 正例与负例，确认当前编译器**不识别** `ref`/`mut`/`immut`（词法/语法报错），记录失败表现。

**绿阶段**（仅覆盖已决策部分）：

| 用例 | 断言 |
| --- | --- |
| `ref(T)`/`mut ref(T)`/`pointer(immut T)` 类型解析 | 双前端编译通过 |
| `mut ref(T)`/`pointer(T)` 写透（`dereference(r) = x`） | 双前端编译通过，被引用对象被改写 |
| 对 `ref(T)`/`pointer(immut T)` 写透（`dereference(r) = x`） | `compile_error`，双前端文案一致 |
| `pointer(T)` → `pointer(immut T)` 隐式宽化 | 双前端编译通过 |
| `pointer(immut T)` → `pointer(T)` 显式 `cast` | 双前端编译通过 |
| `const i32` / `const pointer(T)` / `const pointer(immut T)` 声明 | 双前端编译通过 |
| 对 `const` 限定变量重赋值（`x = ...`） | `compile_error`，双前端文案一致 |
| `const pointer(T)` 写透（`dereference(p) = x`）仍合法 | 双前端编译通过 |

**固定点**：根 `.\bootstrap.ps1 -Mode l2` 模块 SHA256 一致。

## 9. 验收

- [x] `ref(T)`/`mut ref(T)`/`pointer(immut T)` 类型双前端落地，正例编译通过
- [x] 对 `ref(T)`/`pointer(immut T)` 写透报 `compile_error`、`mut ref(T)`/`pointer(T)` 写透通过，文案双前端一致
- [x] `pointer(T)` → `pointer(immut T)` 隐式宽化、反向显式 `cast` 双前端一致
- [x] `const i32`/`const pointer(T)`/`const pointer(immut T)` 双前端落地，正例编译通过
- [x] 对 `const` 限定变量重赋值报 `compile_error`，文案双前端一致
- [x] `pointer(T)`/`address`/`dereference` 既有用例全量不回归
- [x] 根 `bootstrap.ps1` 固定点一致
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done

## 10. 需要同步的文档

- [x] `03-requirements.md` 新增 FR-32（引用类型、只读原始指针与 const 限定符）
- [x] `02-glossary.md` 新增「引用 / 可变引用 / 只读原始指针 / 写透 / 重绑定 / const 限定符」
- [x] `07-traceability.md` 新增 FR-32 行
- [x] `design/keywords.md` / `design/design.md` 增补 `ref`/`mut`/`immut` 语法语义
- [x] `design/architecture.md` §6.2.1 改写（推翻「只有指针、没有引用」）
- [x] `design/matum-指针与引用类型设计规范.md` 标注与本 ADR 的子集关系
- [x] `plan/roadmap.md` / `plan/status.md` 记录进度

## 11. 实际改动 / 偏离项（完成后填写）

### 实际改动

- C11 前端：`src/lexer.c`/`src/tokens.c` 新增 `ref`/`mut`/`immut`/`const` 关键字；`src/parser.c` 类型位置识别 `ref(T)`/`mut ref(T)`/`pointer(immut T)`/`const T` 前缀；`src/ast.h` 新增 `TYPE_REF_FLAG`/`TYPE_MREF_FLAG`/`TYPE_PIMMUT_FLAG`/`TYPE_CONST_FLAG` 位编码；`src/ir/irgen.c` 落地写透禁止与 `const` 重赋值禁止检查、`pointer(T)`→`pointer(immut T)` 隐式宽化与反向显式 `cast`。
- L2 自举前端：`compiler/src/lexer.mtm`/`tokens.mtm`/`parser.mtm`/`ast.mtm`/`codegen_x64.mtm` 同步落地（无独立 IR 层，语义检查/降级在 `codegen_x64.mtm`）。
- 测试：`tests/refs/` 8 条（1 正例 + 7 `compile_error` 负例）双前端各 8/8；全量 `.\test.ps1 -NoReport` 440/440；根 `bootstrap.ps1` 固定点 SHA256 一致。
- 受控文档升版（`--bump`，各 +0.1）：`03-requirements.md` 0.20→0.21、`07-traceability.md` 0.44→0.45、`design/architecture.md` 0.3→0.4、`design/design.md` 0.1→0.2、`design/keywords.md` 0.3→0.4、`design/matum-指针与引用类型设计规范.md` 0.1→0.2、`plan/os-language-plan.md` 0.5→0.6、`plan/status.md` 0.120→0.121。

### 偏离项

- ADR-0033 三个开放项（重绑定 / 解引用语法 / 引用创建语法）未裁定，本卡不实现相关能力，已按 §1/§7 登记为缺口（计划内）。
- `plan/roadmap.md` 无 C 层（C1～C5）任务组条目，C 层计划与进度记录在 `plan/os-language-plan.md`（已新增 C5 行）与 `plan/status.md`；roadmap.md 无需改动。
