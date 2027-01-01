---
card_id: TC-0171
title: 修复 BUG-069：L2 跨调用暂存改为 16 字节相位槽
level: L2
status: Done
owner: funnyddq
created: 2026-12-26
related_fr: [FR-34]
related_adr: [ADR-0024]
related_bug: [BUG-069]
---

# TC-0171 修复 BUG-069：L2 跨调用暂存的 Win64 栈相位修复

## 目标

修复 L2 代码生成用 8 字节 `push` 暂存「跨嵌套调用仍存活的值」造成的 Win64 栈相位漂移：
调用实参逐个压栈时，后续实参求值若含函数调用，该调用点 `rsp` 相对 16 字节边界偏移 8 字节，
被调函数入口相位由 `8 (mod 16)` 漂到 `0`；调用 Win32 API 或 MSVC 编译代码时访问对齐栈槽即崩溃。
本卡把「跨调用存活的压栈」统一改为 **16 字节相位槽**（8 字节值 + 8 字节填充，填充置于值下方），
使求值期间 `rsp` 恒 ≡ 0 (mod 16)，嵌套调用点相位不漂移。

## 依据（原文引用）

- `compiler/src/codegen_x64.mtm` `emit_func` 序言：`push rbp; mov rbp, rsp; sub rsp, frame_sz`，
  其中 `frame_sz = cg.next_slot + 64` 向上取整到 16 的倍数 → 函数体内 `rsp ≡ 0 (mod 16)`，
  故「调用点 `rsp` 是否 16 字节对齐」完全取决于跨调用期间栈上残留字节数是否为 16 的倍数。
- `docs/06-low-level-design.md` §3（调用约定与 ABI 契约）：Win64 要求 `call` 前 `rsp` 16 字节对齐，
  被调入口 `rsp ≡ 8 (mod 16)`；`sub rsp, 32` 的 shadow space 是 16 的倍数，不改变相位。
- `.ai/bug-log.md` BUG-069 实测：`add2(probe_v(address(pa)), probe_v(address(pb)))` 在 L2 上
  第一个探针读到 `8`、第二个读到 `0`（C11 两个均为 `8`），输出 `2 / 8 / 0` vs `2 / 8 / 8`。
- C11 对照（`src/backend/x64_ir.c` Win64 调用路径）：实参先落 SSA 栈槽，调用点
  `sub rsp, align_to(need_bytes, 16)`，跨调用不改变 `rsp` → C11 无此缺陷，本卡不改 `src/**`。

## 变更级别与理由

**L2**：改动 L2 自举代码生成模块 `compiler/src/codegen_x64.mtm` 的调用与表达式发射路径，
影响全部 L2 产物的机器栈用法（实参区、临时活值）；不改语言语法、AST/IR 契约、公开 CLI、
不变量 `I-01`～`I-12`，无新 ADR 需求（沿用 ADR-0024 的 ABI 与双前端一致要求）。
生成物形态变化 → 必须重跑 L2 12 模块固定点与 L2 全量回归。

## 加载的上下文

- [x] AGENTS.md、`.ai/bug-log.md`（BUG-068/069）、`docs/plan/status.md`、`docs/plan/next-phase-plan.md`
- [x] `compiler/src/codegen_x64.mtm`（19 处跨调用 `push` 点、调用实参路径、类构造路径、
      `emit_func` 序言、`emit_enum_ctor_to` 的 `[rsp]` 约定）
- [x] `src/backend/x64_ir.c`（C11 Win64 调用路径与对齐做法对照）
- [x] `tests/defer/stack_align.mtm`（探针写法）、`tests/class/*`、`tests/os_primitives/*`（语法对照）

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `compiler/src/codegen_x64.mtm`：
     - 新增 `push_live_rax` / `push_live_rdx` 两个发射助手（`sub rsp, 8` + `push reg`，
       填充在值下方，`[rsp]` 读取与 `pop` 序列保持原样）；
     - 调用实参路径：sret 指针、方法接收者、普通实参、128 位实参一律改 16 字节槽；
       实参区槽 j（压栈序）的值位于 `[rsp + 16*(ac-1-j)]`；`ac ≤ 4` 改为按偏移装载
       `rcx/rdx/r8/r9` 后 `add rsp, 16*ac`；`ac > 4` 改为 `sub rsp, 32 + stack_area`
       （`stack_area = 8*(ac-4)` 向上取整到 16），栈参从 `[rsp + 32 + stack_area + 16*(ac-1-si)]`
       搬到 `[rsp + 32 + (si-4)*8]`，寄存器同偏移；
     - 类构造实参路径：同一套 16 字节槽与装载规则；
     - 其余跨调用活值点（枚举构造 5 处、指针算术 2 处、`volatile_write`、`atomic_store`、
       `atomic_fetch_add`、`atomic_exchange`、赋值族 4 处）：`push` 前补 `sub rsp, 8`，
       对应 `pop` 前补 `add rsp, 8`；丢弃型 `add rsp, 8` 改为 `add rsp, 16`。
   - `tests/stack_phase/stack_phase.mtm`（新增）+ `tests/stack_phase/test.ps1`（新增）：
     `#[naked]` 探针 `probe_rsp(slot)` 写回被调入口 `rsp & 15`，覆盖 9 条路径：
     普通调用实参、>4 实参栈参路径、结构体字段赋值右值、`volatile_write` 值表达式、
     `atomic_store` 值表达式、指针算术右操作数、类构造实参、方法调用实参、sret 函数实参。
   - `.ai/bug-log.md`（BUG-069 → Fixed）、`docs/plan/status.md`（+0.1）、
     `.ai/task-cards/INDEX.md` / `.ai/sessions/INDEX.md`（`gen_ai_index.py` 重建）、
     `.ai/sessions/SESSION-*.md`。
2. **技术取向**：以「跨调用期间栈上残留字节恒为 16 的倍数」为唯一不变量，
   由代码生成器在**每个**跨调用活值点显式保证；填充放在值下方，
   使 `emit_enum_ctor_to` 等既有的 `[rsp]` 读法与 `pop` 序列无需改动。
3. **兼容性与影响面**：
   - 实参区由 8 字节/槽变为 16 字节/槽 → 同一调用点多占 `8 * ac` 字节机器栈（≤ 256 字节），
     **函数帧（`frame_sz`）不变**；
   - `ac > 4` 路径多占 `stack_area`（≤ 8*(ac-4)+8 字节）机器栈；
   - 实参值传递语义、寄存器映射（rcx/rdx/r8/r9）、栈参顺序与 shadow space 位置均不变；
   - C11 前端不受影响（`src/**` 不改）；8086-rom 后端独立于本文件，不受影响；
   - L2 全部产物字节形态变化 → L2 12 模块固定点 SHA 改变（预期），但两阶段必须一致。
4. **被否决方案与理由**：
   - **否决 A：把跨调用活值改存函数帧槽（对齐 C11 的 SSA 槽做法）**。理由：
     实参槽需要在**实参求值期间**存在，嵌套调用会再分配帧槽，
     要做到「同层复用、跨层不互相覆盖」必须引入按嵌套深度分区的暂存区与深度计数，
     复杂度与出错面远大于「16 字节相位槽」，且每调用点都要付 8 字节/实参的帧开销
     （本仓关注帧膨胀，见 `docs/plan/roadmap.md` T-13 / RISK-16）。
   - **否决 B：在每个调用点按当前相位补 shadow space**。理由：修的是「最终 `call` 相位」，
     修不了**实参求值期间内层调用**的相位；且需全局跟踪压栈深度，
     19 处 `push`/`pop` 配对一旦漏记即静默错相。
   - **否决 C：仅修普通调用实参路径，其余点登记为新缺陷**。理由：
     其余各点与被修点是同一族缺陷（同机理、同触发条件），
     分批修会留下「看起来修了、实际仍错相」的半成品状态。
   - **已满足相位、无需改动的点（核对结论，不在本卡改）**：
     `atomic_compare_exchange`（两个 `push` 共 16 字节）、i128 二元运算（`push rax; push rdx`）、
     extern 全局赋值（`push` 与 `pop` 之间无调用）、Linux 运行时 helper（`push`/`pop` 之间是
     `syscall` 而非 `call`）。
5. **验证方式与期望值来源**：
   - TDD 红：`tests/stack_phase/stack_phase.mtm` 改前 C11 全绿（22 行输出全部为期望相位 `8`），
     L2 在多条路径上读到 `0` → L2 失败；
   - 绿：改后双前端输出逐字一致（22 行），`python tools/bootstrap.py --mode l2` 12 模块固定点一致，
     `python tools/test.py --compiler bootstrap/l2_stage3.exe` 0 Failed，
     `python tools/verify.py --bootstrap` 全绿；
   - 期望值来源：Win64 ABI「`call` 前 `rsp` 16 字节对齐」⇒ 被调入口恒为 `8 (mod 16)`，
     不写死运行数字。

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`
- `tests/stack_phase/stack_phase.mtm`、`tests/stack_phase/test.ps1`
- `.ai/bug-log.md`、`.ai/task-cards/TC-0171-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`
- `docs/plan/status.md`（+0.1）
- `docs/site/`（`gen_docs_site.py` 派生产物，不入库但门禁比对）

## 明确禁止

- 不改 C11 前端（`src/**`）与 `../tatum/` 等外部仓库。
- 不改 ABI 契约、IR 指令集、公开 CLI、不变量。
- 不弱化既有测试断言、不跳过门禁、不执行 `git add/commit/push`（除非用户另行授权）。

## 验收标准

1. [x] `tests/stack_phase` 在 C11 与 L2 双前端全绿（1/1），22 行输出逐字一致。
2. [x] `python tools/bootstrap.py --mode l2` 退出码 0，`l2_stage2.exe` 与 `l2_stage3.exe` SHA-256 一致。
3. [x] `python tools/test.py --compiler bootstrap/l2_stage3.exe` 0 Failed。
4. [x] `python tools/verify.py --bootstrap` 全绿（`VERIFY OK`）。
5. [x] `.ai/bug-log.md` BUG-069 标记 `Fixed` 并附实测证据；`docs/plan/status.md` 升版。
6. [x] `gen_ai_index.py` / `gen_docs_site.py` 重建后门禁全绿。

## 实际改动 / 偏离项（完成后填写）

- **改动文件**：`compiler/src/codegen_x64.mtm`（+82 / -52）、`tests/stack_phase/stack_phase.mtm`（新增）、
  `tests/stack_phase/test.ps1`（新增）、`.ai/bug-log.md`、`docs/plan/status.md`（0.159 → 0.160）、
  `.ai/task-cards/TC-0171-*.md`、`.ai/sessions/SESSION-20261226-44.md`、`.ai/*/INDEX.md`、`docs/site/`。
- **红阶段证据**：`python tools/test.py -c stack_phase` → C11 **1/1 PASS**；
  `python tools/test.py -c stack_phase --compiler bootstrap/l2_stage3.exe` → **0/1 FAIL**，
  L2 实测输出 `2 / 8 / 0 / 16 / 8 / 0 / 8 / 1 / 0 / 1 / 0 / 1 / 0 / 42 / 0 / 1 / 0 / 6 / 0 / 1 / 2 / 0`（9 条路径相位读到 `0`，
  其余功能值正确）。
- **绿阶段证据**：改后 C11 **1/1 PASS**、L2 **1/1 PASS**；L2 关键套件（stack_phase/defer/os_primitives/class）**46/46**；
  `python tools/bootstrap.py --mode l2` 12 模块固定点一致（SHA-256 `7BEC26A8…CA441F`）；
  L2 全量 **543/543 PASS, 0 Failed**（Wall 82.3s）；C11 全量 **731/731 PASS, 0 Failed**（Wall 77.9s）；
  `python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`。
- **偏离项**：无。方案中的「`ac > 4` 栈参区预留 `stack_area`」按设计落地（`stack_area = 8*(ac-4)` 向上取整到 16）；
  四个「本就满足 16 字节相位、无需改动」的点（`atomic_compare_exchange`、i128 二元运算、extern 全局赋值、
  Linux 运行时 helper）经逐点核对后确认，未改动。
- **未解决 / 剩余风险**：Linux SysV 后端与 8086-rom 路径未在本机复验（本卡只改 Win64 MASM 路径）；
  手写运行时 helper 的栈用法未纳入本次改动（其内部无 `call`，相位由调用方决定，现已对齐）。
- **提示音**：`done`。

## 提示音

`done`（收口时执行 `python tools/notify.py --type done`）
