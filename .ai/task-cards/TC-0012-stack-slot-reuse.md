---
card: TC-0012
title: 栈槽复用：按活跃区间分配临时值槽位，消除帧线性膨胀
level: L1
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-16T02:15:00+08:00
related_requirements: [FR-27, NFR-03]
related_adr: []
related_risks: [RISK-16]
---

# TC-0012 栈槽复用

## 背景

TC-0010 修掉了「大帧会崩」（Windows guard page），但帧本身仍随语句数线性增长：每个 `##tN` 临时值在 `layout_function` 里分到一个 8 字节槽位（`src/backend/x64_ir.c:1429-1442`），整个函数期间从不释放。6000 条语句的 `main` 因此有 48 KB 帧，5000+5000 字面量的 `main` 有 80 KB 帧。RISK-16 只被「缓解一半」，剩下一半就是这个。

## 可行性评估（开卡前实测，2026-11-16T02:00）

用 `--ir` dump 逐函数统计「当前槽位数」与「按 [定义, 最后使用] 区间线性扫描分配后的槽位数」：

| 用例 | 最坏函数 | 当前槽 | 复用后 | 帧估算（8 B/槽） |
| --- | --- | --- | --- | --- |
| `limits/test_many_statements` | `main` | 6 004 | **2** | 48 032 B → 16 B |
| `limits/test_many_literals` | `main` | 10 006 | **3** | 80 048 B → 24 B |
| `jsonc/test_print` | `parse_object` | 171 | **9** | 1 368 B → 72 B |
| `datatypes/test_struct_by_value` | `main` | 116 | **13** | 928 B → 104 B |
| `control_flow/test_control_flow` | `main` | 68 | **8** | 544 B → 64 B |

结论：收益普遍 10–20 倍，不是只对合成用例成立。估算按 8 B/槽计，String（16 B）与 struct 值槽实际更大，真实帧会偏大，量级不变。

三条支撑可行性的判据：

1. **temp 单定义且单调递增**：`ir_new_temp()` 用 `f->next_temp++` 生成 `##tN`（`src/ir/ir.c:97-99`），所以每个名字只在一条指令里被定义，区间分配的前提成立。
2. **内联汇编不依赖栈槽**：`documents/design/keywords.md:197` 明确「局部变量位于栈帧中，偏移由编译器分配，当前不提供稳定的引用方式」；现有 `asm/inline_asm.mtm` 只访问全局符号。因此偏移变化不破坏已承诺的契约。
3. **循环回边不破坏区间法**：循环体内的 temp 每条迭代重走同一条定义指令，[定义, 最后使用] 区间把跨迭代、跨分支的用法一并包住；跨迭代存活只会让区间变大（保守），不会漏判。

## 目标

1. 临时值槽位按活跃区间复用；参数、`local_decl`、sret 保持全函数存活（不复用）。
2. 复用只在**同 size** 之间发生（String 的 16 B 两槽语义、struct 值槽不得混用）。
3. 不改 IR 指令集、`Backend` 契约、调用约定、命名规则与语言行为。
4. 保住 BUG-011 探测分支的回归覆盖（见「必须一起做的事」）。

## 必须一起做的事（否则修复本身会削弱既有回归）

帧降到 16 B 后，`limits/test_many_statements` 不再走 `emit_stack_alloc()` 的大帧分支，BUG-011 的回归证明就失效了。实测可行的替代构造：局部变量不参与复用，600 个 `let` 能撑出 **9 648 B** 帧（产物里有 `mov eax, 9648` + `matum_sp1` 探测循环，编译 1.9 s，输出 `99` 正确）。因此新增 `limits/test_big_frame_locals` 承接这条覆盖，`test_many_statements` 则转为「长函数不再膨胀」的回归。

## 范围（白名单）

- `src/backend/x64_ir.c`（`Slot` 池化 + `layout_function` 两遍 + `slot_add` 拆分）
- `tests/limits/test_big_frame_locals.mtm`（新增）、`tests/limits/test.ps1`、`tests/limits/meta.json`
- 文档：`plan/status.md`、`plan/risks.md`（RISK-16 收口）、`07-traceability.md`、`06-low-level-design.md`（栈帧布局说明，若涉及）
- `.ai/`：本卡、索引、会话记录

不允许改动：`src/ir/*`（IR 不动）、`backend.h`、`backend_masm.c`、`backend_gas.c`、`matumc.mtm`、其他套件。

## 验收标准（口径：以行为不变为准）

| # | 判据 | 检查方式 | 结果 |
| --- | --- | --- | --- |
| R1 | 全量行为不变 | `.\test.ps1` 全绿，逐用例期望输出不变 | **通过**：132/132、15 套件、退出码 0 |
| R2 | 帧不再随语句数线性增长 | `test_many_statements`（6000 语句）与 `test_many_literals`（10006 语句）的帧 | **通过**：48 032 B → **16 B**；80 048 B → **32 B**；`jsonc` 的 `parse_object` 1 368 B → 72 B |
| R3 | 大帧路径仍被覆盖 | 新增 `limits/test_big_frame_locals`（600 local） | **通过**：帧 4 832 B，产物里有 `mov eax, 4832` + `matum_sp1` 探测循环，用例 PASS |
| R4 | 固定点仍自洽 | `.\bootstrap.ps1 -NoClean` | **通过，且比预期更强**：stage1/stage2 仍为 `7300B963E6AF5F384B52DD7F83BB5F67B51ADC6513C1C24198C4A6E914ADA944`——**未变**。原因是自举链（`matumc.mtm`）用自己的发射逻辑，不经过 `x64_ir.c` |
| R5 | 文档门禁全绿 | 四条命令 | 通过（见收口记录） |
| R6 | 语义等价的人工核对 | 抽查运行输出 | **通过**：`control_flow` `1/1/1/10/1/1`、`functions` `10/720/55`、`jsonc/test_print`、`struct_by_value`、`class_basic`、两个 5000 规模用例输出与期望一致 |

不要求与历史汇编逐字节一致（生成物的偏移必然变化）。

## 已知边界

- 局部变量、参数、sret 不参与复用，所以帧仍有下限：由「变量数 × 各自大小」决定。这是有意的——变量可在循环内反复读写，生命周期无法用位置区间刻画。
- 复用只在同 size 池内进行，size 不匹配时仍追加新槽，因此帧大小等于「各 size 桶的峰值活跃数 × 该 size」之和，不是单一峰值。
- 本卡不改栈探测逻辑，探测阈值（4096）与探测循环保持原样。

## 实际做法

`src/backend/x64_ir.c`：

- `EmitCtx` 增两个池：`SlotPoolEntry`（槽位、大小、持有者死亡位置）与 `TempLive`（按 `##tN` 的 N 索引的活跃区间）。
- `slot_add()` 拆成 `slot_record()`（建记录）+ 原逻辑（帧顶追加，供参数/`local_decl`/sret 使用）。
- 新增 `slot_add_reusable()`：先在同 size 池里找 `free_at < def_pos` 的槽位接管，否则帧顶新开一条并登记进池。
- `layout_function()` 改成三遍：① 参数/sret/`local_decl` 建固定槽；② 扫指令登记每个 temp 的 `def_pos` / `last_use`（`dst` 是定义，`a`/`b`/`c`/`args` 是使用）；③ 按编号顺序分配。
- 名字不符合 `##tN` 约定时退化为固定槽（保守但正确）；只定义未使用的 temp 区间退化为 `[def, def]`，立刻可回收。

## 收口

- 状态：`Done`（2026-11-16T02:22:00+08:00）
- 验证：R1–R6 全过；RISK-16 关闭；`plan/roadmap.md` T-13 记完成
- 附注：`tests/limits/test_big_frame_locals.mtm` 由 `gen_scale.py` 生成（固定 600 local），改规模会同时改 `test.ps1` 的 `ExpectOutput`
