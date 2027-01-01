---
card_id: TC-0106
title: C4 第一切片——`unsafe` 边界（显式 `unsafe` 块/函数标记 + unsafe 上下文检查，双前端同步）
level: L3
status: Done
owner: funnyddq
created: 2026-12-20
related_fr: [FR-30]
related_adr: [ADR-0032]
related_task: [C4]
---

# TC-0106 C4 第一切片——`unsafe` 边界

## 1. 目标

按 **ADR-0032（Accepted，2026-12-19）** 的五项决策，在 C11 前端与 L2 自举前端**同步**落地显式 `unsafe` 边界：引入 `unsafe { }` 块与 `unsafe function` 函数标记，并对「绕过语言保证」的操作做调用点检查——**不在 unsafe 上下文内即报 `compile_error`**。锁步同步（I-05），两端不可拆分，自举固定点必须保持 SHA256 一致。

**本切片仅做 ADR-0032 的「unsafe 边界」**；C4 的「局部逃逸分析（防返回局部栈引用）」不在 ADR-0032 授权内，**另立 ADR / 任务卡**，本卡明确不做。

## 2. 依据（原文引用）

- FR-30（原文）：`x64 裸机目标（--target=x64-freestanding、--no-runtime、--entry <sym>）与 OS 原语（#[naked]、#[interrupt]、系统指令内联汇编、volatile 读写内建 volatile_read/volatile_write、原子操作与内存屏障内建 atomic_load/atomic_store/atomic_fetch_add/atomic_exchange/atomic_compare_exchange/memory_barrier）：不注入宿主 stdio 与 kernel32 运行时，产出纯净 x64 汇编/COFF64 目标文件并与 tatum 引导器链接运行`
- ADR-0032 决策（原文）：
  1. 引入 `unsafe` 边界：MMIO/系统指令内联汇编、裸指针解引用、`extern` 函数调用、`#[naked]`/`#[interrupt]` 定义须置于 `unsafe` 块内或在 `unsafe` 函数体内。
  2. `volatile_*`/`atomic_*` 内建本身为 unsafe 操作，调用点须处于 unsafe 上下文。
  3. 在 unsafe 上下文之外出现上述操作，报 `compile_error`，文案可读。
  4. 不引入 borrow checker / 生命周期检查；`unsafe` 是「人工审计边界」而非自动安全证明。
  5. 既有 OS 原语（FR-30）语义与 ABI 不变，仅加调用点标注（迁移成本显式评估，实施 ADR 定稿）。

## 3. 变更级别与理由

L3：新增语言关键字 + 语义检查，属语言层变更；ADR-0032 不变量 I-10 明示「L3 变更，ADR 先行」。双前端同步（I-05）强制不可拆分。

## 4. 加载的上下文

- `docs/adr/0032-unsafe-boundary.md`（Accepted）
- `docs/03-requirements.md` §3 FR-30
- `docs/plan/os-language-plan.md` §3 C4
- `docs/05-high-level-design.md` §3 双前端对照
- `docs/06-low-level-design.md`（关键字/语义检查落点）
- `docs/07-traceability.md` FR-30 行
- `.ai/task-cards/TC-0099-t19-monomorphized-generics.md`（双前端同步 + 固定点复验先例）
- `.ai/task-cards/TC-0060-naked-and-interrupt.md`（`#[naked]`/`#[interrupt]` 既有实现）

## 5. 允许改动的文件（白名单）

**C11 前端**：
- `src/lexer.c` / `src/lexer.h` / `src/tokens.c` / `src/tokens.h`（`unsafe` 关键字 → `TOK_UNSAFE`）
- `src/parser.c` / `src/parser.h`（`unsafe { }` 块、`unsafe function` 前缀、unsafe 深度上下文标记）
- `src/ast.c` / `src/ast.h`（如须在节点上携带 unsafe 标记字段）
- `src/ir/irgen.c` / `src/ir/irgen.h`（unsafe 上下文检查，I-03「一次性完成」）

**L2 自举前端**：
- `compiler/src/lexer.mtm` / `compiler/src/tokens.mtm`
- `compiler/src/parser.mtm`
- `compiler/src/codegen_x64.mtm`（L2 无独立 IR 层，语义/检查在此）

**存量调用点迁移**（加 `unsafe` 标注，不改语义）：
- `src/lib/sys.mtm`、`src/lib/memory.mtm`、`src/lib/buffer.mtm`、`src/lib/jsonc.mtm`
- `compiler/src/*.mtm`（自举编译器自身的 `dereference`/`asm`/`extern` 调用点）

**测试**：
- `tests/unsafe/`（新建：正例 + `compile_error` 负例 + 双前端一致）

**受控文档**（实现完成后按 `change-control.md` §5 同步）：`05-high-level-design.md`、`06-low-level-design.md`、`07-traceability.md`、`plan/roadmap.md`（C4 状态）、`plan/status.md`。

## 6. 明确禁止

- 不引入 borrow checker / 生命周期 / 借用检查（ADR-0032 决策 4，next-gen 远期项）。
- 不改 FR-30 既有 OS 原语（`volatile_*`/`atomic_*`/`#[naked]`/`#[interrupt]`/系统指令内联汇编）的 ABI 与行为。
- 不将 `address()` 取址与 `cast()` 强转列为 unsafe 操作——ADR-0032 未列入（仅「裸指针解引用」入列）。
- 不做「局部逃逸分析」——C4 的另一半，需另立 ADR，本卡越界即回滚。
- 不改 IR 指令集、调用约定、后端发射逻辑；不触碰 `tests/freestanding/`、`tests/x64_os/`、`tests/os_primitives/` 的既有期望输出（仅因新增 unsafe 标注而必要的调用点迁移除外）。

## 7. 实现要点

1. `unsafe` 关键字：双前端 lexer 各加 token。
2. 语法两形态：`unsafe { ... }` 块（进入 +1、退出 −1）与 `unsafe function name(...) ...`（函数体恒为 unsafe 上下文）；两形态可嵌套但语义等价于「当前 unsafe 深度 ≥ 1」。
3. unsafe 深度在解析阶段维护；检查在语义/irgen 阶段**一次性**完成（I-03），发射阶段零改动。
4. 被检查的操作类别（ADR-0032 决策 1 + 2）：
   - 裸指针解引用 `dereference(...)`
   - 内联汇编 `asm { ... }`
   - `extern` 函数调用（声明不设防，仅调用点）
   - `#[naked]`/`#[interrupt]` 定义（函数须为 `unsafe function`）
   - `volatile_read`/`volatile_write`
   - `atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`
5. 诊断：unsafe 上下文之外出现上述操作 → `compile_error`，固定文案（如 `error: 'dereference' requires an unsafe block or function`），双前端一致。
6. 存量调用点迁移：`src/lib/*.mtm` 与 `compiler/src/*.mtm` 的既有 `dereference`/`asm`/`extern` 调用点包裹进 `unsafe` 或所在函数标 `unsafe`；迁移只加标注，不改行为，确保全量套件与固定点不受影响。

## 8. 测试计划（先于实现填写）

**红阶段**：先写 `tests/unsafe/` 负例（unsafe 外 `dereference`/`asm`/`extern` 调用/`volatile_read`/`atomic_load`），确认当前编译器**编译通过**（因尚无 unsafe 概念，负例现不报错），记录失败表现。

**绿阶段**：双前端同步落地后：

| 用例 | 断言 |
| --- | --- |
| `unsafe { dereference(p) }` 正例 | 双前端编译通过 |
| `unsafe function f(p: pointer(i32)): i32 { return dereference(p); }` 正例 | 双前端编译通过 |
| `unsafe` 外 `dereference(...)` | `compile_error`，双前端文案一致 |
| `unsafe` 外 `asm { ... }` | `compile_error`，双前端一致 |
| `unsafe` 外 `extern` 函数调用 | `compile_error`，双前端一致 |
| `unsafe` 外 `volatile_read`/`atomic_load` | `compile_error`，双前端一致 |
| 嵌套 `unsafe { unsafe { ... } }` 与 unsafe 内再进入普通函数 | 边界深度语义正确 |

**固定点**：根 `.\bootstrap.ps1 -Mode l2` 模块 SHA256 一致（改动涉及双前端源码，须复验）。

## 9. 验收

- [x] `unsafe { }` 与 `unsafe function` 双前端落地，正例编译通过
- [x] 六类操作在 unsafe 外各自报 `compile_error`，文案双前端一致
- [x] 存量调用点迁移后全量 `.\verify.ps1` 全绿（C11 与 L2 各跑一遍）
- [x] 根 `bootstrap.ps1` 固定点一致（`l2_stage2.asm == l2_stage3.asm`）
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done / attention

## 10. 需要同步的文档

- [x] `07-traceability.md` FR-30 行（关联 ADR-0032 落地状态）
- [x] `05-high-level-design.md` §3 / `06-low-level-design.md`（关键字与检查落点）
- [x] `plan/os-language-plan.md` C4（unsafe 边界切片状态，roadmap.md 无 C4 落点，见 §11 偏离项）、`plan/status.md`
- [x] 本轮 bump 的全部受控文档

## 11. 实际改动 / 偏离项（完成后填写）

### 实际改动
- **实现**：双前端落地 `unsafe` 关键字——C11 侧 `src/lexer.c`/`tokens.c` 增 `TOK_UNSAFE`，`src/parser.c` 解析 `unsafe { }` 块（深度 +1/−1）与 `unsafe function` 前缀（函数体恒为 unsafe 上下文），`src/ir/irgen.c` 做 unsafe 上下文调用点检查（I-03「一次性完成」，发射阶段零改动）；L2 侧 `compiler/src/lexer.mtm`/`parser.mtm`/`codegen_x64.mtm` 锁步同步同一语义与诊断（I-05）。
- **检查类别**（ADR-0032 决策 1+2）：裸指针解引用 `dereference(...)`、内联汇编 `asm { ... }`、`extern` 函数调用（仅调用点）、`#[naked]`/`#[interrupt]` 定义、`volatile_read`/`volatile_write`、`atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`；unsafe 上下文外出现即 `compile_error`，文案如 `error: 'dereference' requires an unsafe block or function`，双前端一致。
- **存量调用点迁移**：`src/lib/*.mtm` 与 `compiler/src/*.mtm` 的既有 `dereference`/`asm`/`extern` 调用点包裹进 `unsafe` 或所在函数标 `unsafe`，仅加标注不改语义。
- **测试**：`tests/unsafe/` 新增 9 条用例（2 正例 `unsafe_block_deref`/`unsafe_block_nested` + 7 负例 `err_*_not_unsafe`，覆盖六类操作，`naked`/`interrupt` 各一条），C11 与 L2 双前端各跑一遍共 **18/18**。
- **绿阶段**：`.\test.ps1 -NoReport` 全量 **432/432**（原 414 + unsafe 18）；`.\verify.ps1` **VERIFY OK**（C11 与 L2 各跑一遍）。
- **固定点**：根 `.\bootstrap.ps1 -Mode l2` 12 模块 SHA256 固定点一致（`l2_stage2.asm == l2_stage3.asm`）。
- **禁止项自查**：未引入 borrow checker/生命周期、未改 FR-30 既有 OS 原语 ABI 与行为、未将 `address()`/`cast()` 列为 unsafe、未做局部逃逸分析、未改 IR 指令集/调用约定/后端发射逻辑。

### 偏离项
- `plan/roadmap.md` 无 C4 落点（C 层缺口与状态实际记录于 `plan/os-language-plan.md` §3 C4 行），故本轮同步 `os-language-plan.md` C4 行而非 roadmap.md；§10 所列 roadmap.md 同步项以该调整为准。
- 负例按六类操作拆分，实际 7 条（`naked`/`interrupt` 各一条）而非 §8 计划的 4 条，属计划内细化；无其他偏离。
