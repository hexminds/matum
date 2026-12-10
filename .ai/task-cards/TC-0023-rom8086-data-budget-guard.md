---
card_id: TC-0023
title: 8086 ROM 目标的数据段预算守卫（镜像 + 栈同处 64KB，超限编译期拒绝）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-10
related_fr: [FR-28]
related_adr: [ADR-0015]
related_task: [T-15]
---

# TC-0023 8086 数据段预算守卫

## 目标

`--target=8086-rom` 把代码与数据初值都放进同一个 64KB 镜像，运行时整块拷进 `DS=0x1000` 段，
栈从 `SP=0xFFFE` 向下长。现在**没有任何编译期检查**：全局数组稍大一点，数据镜像就会盖住栈区，
表现是"变量被莫名改掉"或栈帧被覆写——没有诊断，只有运行期乱象。
本卡在发射阶段算出镜像结束偏移，超出预算就报
`error: data segment budget exceeded: image ends at 0xXXXX, limit 0xE000 (stack reserve 8 KB)` 并**不产出 `.bin`**。

## 依据（原文引用）

- FR-28：「16 位 8086 实模式目标（`--target=8086-rom`）：整数子集发射为 16 位汇编，经外部 NASM `-f bin`
  产出 flat ROM（无链接步骤）；`f32/f64`、`String`、`new`/`delete` 在该目标上显式拒绝」，
  验收「不支持特性有 `compile_error` 用例，不静默降级」。
- `06-low-level-design.md` §11「数据段预算」行：**「数据镜像与栈共用 `0x1000` 段的 64KB：镜像结束位置
  必须低于栈底 `0xFFFE`，实际可用约 `0xF000 - 代码长度`。当前无编译期守卫，靠用例与文档约束
  （ADR-0015 已登记为已知缺口）」**。
- `documents/adr/0015-8086-writable-ram-data-segment.md`：「当轮只有文档与用例约束，没有编译期守卫——**这是已知缺口**，登记为后续卡」。
- NFR-05：容量不足显式终止而非静默截断。

## 变更级别与理由

**L2**：改 `src/backend/backend_8086.c` 的发射收尾与一条新的编译期门禁，触及 §11 契约的
"数据段预算"条目与 ADR-0015 的已知缺口。ADR-0015 已 `Accepted` 且明确把缺口留给后续卡，
**不需要新 ADR**；但阈值本身要回写进 ADR-0015 与 §11（同卡一轮升版）。

## 加载的上下文

- [x] AGENTS.md
- [x] `documents/06-low-level-design.md` §11（段模型 / 数据驻留 / 数据段预算）
- [x] `documents/adr/0014-8086-real-mode-target.md`、`0015-8086-writable-ram-data-segment.md`
- [x] `src/backend/backend_8086.c`（`mtm_data_start` / `mtm_data_end` 的发射点）
- [x] `src/platform/rom8086/rom8086.c`（`nasm` 之后的镜像定稿与校验和）
- [x] `tests/rom8086/test.py`（`meta.json` 的 `compile_error` 形态与 Bochs 判定方式）

## 允许改动的文件（白名单）

- `src/backend/backend_8086.c`、`src/backend/backend_8086.h`（守卫与诊断）
- `src/platform/rom8086/rom8086.c`（若判定需要镜像总长，则在此复核一次；两者只允许一处判定）
- `tests/rom8086/`：新增 `reject_data_budget.mtm` + `meta.json` 用例项；`test.py` 若需新断言类型则最小改动
- 受控文档：`documents/06-low-level-design.md` §11、`documents/adr/0015-8086-writable-ram-data-segment.md`
  （把"已知缺口"改为"已由编译期守卫关闭 + 阈值"）、`documents/07-traceability.md`（FR-28 用例列）
- `.ai/task-cards/README.md`、`.ai/sessions/` 新一篇

## 明确禁止

- 不得改 x64 后端、IR 指令集、调用约定、语言层语义。
- 不得把守卫做成运行期检查（本目标没有可靠的运行期诊断通道）。
- 不得顺手做 far `段:符号` 操作数、裸函数、ISR（那是 S3c，另开卡）。
- 不得改动既有 12 条 `rom8086` 用例的期望输出。

## 阈值（已确认，2026-12-10）

**`0xE000`**：给栈留 8KB（`0xE000..0xFFFF`），当前所有用例的数据镜像均远低于此。
用户 2026-12-10 在选项卡片中确认取此值；实现时必须把它写进 ADR-0015 与 §11 成为契约，
并同步 `test.py`/用例注释，**不得在实现时再改**。备选值（`0xD000` 12KB 栈 / `0xF000` 4KB 栈）已记录为当时被否决的方案。

## 实现要点

1. 发射收尾时已知 `mtm_data_end` 的绝对偏移（代码 + 数据镜像同布局，见 §11「数据驻留」）。
   在此处比较 `data_end > LIMIT` → `diag_error` 带目标与限制值，返回失败，**不写 `.bin`、不调 nasm**。
2. 诊断必须有可操作信息：报告实际结束偏移、阈值、当前数据段占用（`data_end - data_start`），
   让用户知道是"删几个全局"还是"拆镜像"。
3. `rom8086.c` 侧不重复判定；它只负责校验和定稿。若需要总长，从 backend 传出，不在平台层重算。
4. 边界：恰好等于 `LIMIT` 应放行（`<=`），超出 1 字节即拒绝——用一条边界用例锁住。

## 测试计划（先于实现填写）

- 新增用例：
  - `rom8086/reject_data_budget`（`compile_error`，一个 60 000 字节的全局数组，
    断言 `error: data segment budget exceeded` + 非零退出码 + **不产出 `.bin`**）
  - `rom8086/data_budget_boundary`（`run`，数据镜像逼近但不超过阈值的程序，Bochs 里跑通并输出正确值）
- 红阶段命令与预期失败：`.\test.ps1 -Category rom8086` → 新 `reject_data_budget` FAIL
  （现行为：编译成功、镜像被写出）；`data_budget_boundary` 可先绿（它锁的是"不误杀"）。
- 反例保护：`reject_local_array`、`reject_local_address`、`s3_ram`、`s3b_seg` 必须保持原判定。

## 验收

- [ ] 红阶段：`reject_data_budget` 先红（记录命令 + 实际输出）
- [ ] 绿阶段：`.\test.ps1 -Category rom8086` 全绿（记录通过数，预期 14/14）
- [ ] `.\test.ps1` 全量全绿（预期 158/158，与 TC-0022 若同批提交则合并计数）
- [ ] `.\verify.ps1` 通过；文档门禁 0/0/0
- [ ] 阈值已写进 ADR-0015 与 §11，缺口条目改为已关闭
- [ ] 固定点不受影响（本卡不碰 `matumc.mtm`；若实测有变必须解释）
- [ ] 提示音：done
