---
card_id: TC-0023
title: 8086 ROM 目标的数据段预算守卫（镜像 + 栈同处 64KB，超限编译期拒绝）
level: L2
status: Done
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

- [x] 红阶段：`.\test.ps1 -Category rom8086` → 12/14，两条新用例均 FAIL（旧行为编译成功且写出 `.bin`）
- [x] 绿阶段：`.\test.ps1 -Category rom8086` → 14/14
- [x] `.\verify.ps1` 全量全绿 → 161/161（卡内写 158/158 是 TC-0022 入库前的旧基线；TC-0022 已先入库，故实际为 159 + 2 = 161）
- [x] `.\verify.ps1` 通过；文档门禁 `check_docs` 0/0、`doc_version` 0 error、`gen_docs_site` 0 error、`selftest` 9/9
- [x] 阈值 `0xE000` 已写进 ADR-0015（0.3）与 `06-low-level-design.md` §11（0.13），缺口条目改为已关闭
- [x] 固定点不受影响：`.\bootstrap.ps1 -NoClean` → `4E495AFA…7BBA6C`，与 TC-0022 后一致（未碰 `matumc.mtm`）
- [ ] 提示音：done（当前会话无音频通道，未发出）

## 实际改动

| 文件 | 改动 |
| --- | --- |
| `src/backend/backend_8086.c` | 新增 `DATA_BUDGET_LIMIT 0xE000`、NASM 16 位体积计算（指令/标签/跳转松弛/`times db/dw`）与 `size_data_layout()`；`emit8086_program` 在数据镜像收尾比较终点，超限报 `data segment budget exceeded` 并置 `c.failed`，不写 `.asm`/`.bin`、不调 nasm |
| `tests/rom8086/reject_data_budget.mtm` | 60000 字节全局数组负向用例；实测诊断 `image ends at 0xEA9E, limit 0xE000 ... data image occupies 60000 bytes from 0x003E` |
| `tests/rom8086/data_budget_boundary.mtm`、`data_budget_over_by_one.mtm` | 57274 / 57275 字节数组；前者终点恰好 `0xE000` 在 Bochs 输出 `1`，后者终点 `0xE001` 被拒绝且不产出 `.bin` |
| `tests/rom8086/test.py` | 新增 `case_data_budget_boundary()`（双向锁只报一条用例）与两条用例调用 |
| `tests/rom8086/meta.json` | 套件描述补数据段预算与 `0xE000` 门槛 |
| 受控文档 | `06-low-level-design.md` 0.12→0.13、`adr/0015` 0.2→0.3、`07-traceability.md` 0.14→0.15、`plan/status.md` 0.37→0.38 |
| 账目 | `.ai/task-cards/README.md`、本卡状态 Done、`.ai/sessions/SESSION-20261210-02.md` |

## 偏离项

- **边界双向验证合并为一条用例**：卡内测试计划写两条新用例（预期 14/14、158/158）；实际仍只新增两条用例，但把「0xE000 放行 + 0xE001 拒绝」合并在 `data_budget_boundary` 一个判定里，多出的 `data_budget_over_by_one.mtm` 只是它的镜像面，用例数不变。
- **全量数字**：卡内预期 158/158 基于 TC-0022 未入库时的 156 基线；TC-0022 已先入库为 159，故本卡绿阶段是 161/161。
- **体积计算的实现形态**：卡里写「发射收尾已知 `mtm_data_end` 绝对偏移」，实现为 C 侧对 NASM 布局的轻量镜像（含跳转松弛），而非调用 NASM；启用前已用 `nasm -l` 对 6 个可编译用例逐例比对一致。未识别助记符按 8 字节上界计，宁可早报不足也不静默放过。
