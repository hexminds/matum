---
title: 全源码可信自举策略（先路线 A stage0-posix/TinyCC，远期演进至路线 B）
adr_id: ADR-0070
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# ADR-0070 全源码可信自举策略（先路线 A，远期演进至路线 B）

## 状态

`Accepted`（2026-12-31 用户批准方向，L2 架构决策；本 ADR 仅冻结演进路线、信任边界与跨仓协同方式，**不改变**现有常规开发构建链路，具体实施切片另开任务卡并在通过评估后更新 `docs/04-tech-selection.md`）

## 背景与问题

1. **当前信任根依赖大型 C11 宿主编译器**：`matum` 现有自举链路为「C11 stage0（`src/`）→ L1（`matumc.mtm`）→ L2（`compiler/`，12 模块固定点）」，Linux x86-64 目标外部依赖 `tatum` / `tatum-link`（同样由 C11 实现，零第三方运行时依赖）。但两者目前都依赖 MSVC / GCC / Clang 等庞大的预编译宿主编译器二进制来构建 stage0，尚未消除 "Reflections on Trusting Trust" 信任困境。
2. **外部社区已有成熟的全源码自举种子**：`stage0-posix` / `live-bootstrap` 已实现从 ~300–500 字节、人类可逐字节审计的 `hex0` 出发，经 `hex1` → `hex2` → `M1` → `M2-Planet` → `GNU Mes` → `TinyCC (TCC)` 构建出可用的 C 编译器。
3. **Matum 与 Tatum 职责正交**：依据 [01-charter.md](../01-charter.md) 不变量 **I-04** 与 [ADR-0006](./0006-external-assembler-linker.md)，`matum` 不自研汇编器/链接器；目标代码落地由 `tatum` / `tatum-link`（或平台原生工具链）承担。这意味着 `tatum` + `matum` 天然可以在信任链终点取代 GCC / GNU binutils，但跨仓改造需要显式协调。

## 约束

- **I-04（外部汇编与链接）**：`matum` 不得因引入可信自举而自研汇编器或链接器；汇编与链接继续经 `tatum` / `tatum-link` 或平台工具链完成。
- **I-05（输出确定性）**：通过路线 A 构建出的 `matum` stage0 与既有宿主构建产物，在自举固定点验证中应产出逐字节一致的 L2 汇编（SHA256 一致）。
- **I-07（文档与实现一致）**：本 ADR 处于方向定案阶段，在 TinyCC / `stage0-posix` 验证切片落地前，不得在文档中宣称「已支持无 GCC 全源码自举」。
- **P-06（不引入不必要依赖）**：常规开发与现有 CI/本地验证门禁不强制要求安装 `TinyCC` 或 `stage0-posix`；可信自举作为独立的增量验证轨道。
- **跨仓边界（红线 11）**：`tatum` 仓库对本仓只读；涉及 `tatum` / `tatum-link` 的 TinyCC 兼容性验证与适配需求，通过 `tatum/.ai/inbox/` 交接单提出。

## 备选方案对比

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| **路线 A（近期采纳）**：接入 `stage0-posix` / `live-bootstrap`：`hex0` → … → `GNU Mes` → `TinyCC` → 编译 `tatum` / `tatum-link` / `matum` stage0 → 跑通 `matum` L2 固定点 | 直接复用社区已审计的极小 `hex0` 种子与底层链条；工程量可控；不推翻现有 C11 stage0 与 `tatum` 代码 | 短期内信任链仍包含 `M2-Planet` / `GNU Mes` / `TinyCC` 等外部阶段；Linux x86-64 可行性高，Windows 原生 PE 生态暂不具备同等成熟度 | **近期采纳** |
| **路线 B（远期演进）**：自建极简 `hex0` → `tatum0`（最小汇编器）→ `tatum1` + 最小链接器 → `matum` L1/L2 → 用 `matum` 构建/重写 `tatum` 与 `tatum-link` | 整条信任链完全闭环在 Hexminds 自己的工具与语言里，不依赖 GNU Mes 或 TinyCC | `tatum` 规模庞大（大量指令编码、宏预处理与多目标格式链接），现阶段全量重写或用极简子集自举成本过高 | **作为远期演进目标保留** |
| **方案 C（否决）**：维持现状，仅依赖 MSVC / GCC / Clang 作为唯一信任根 | 零额外投入 | 无法向可审计、低信任根方向演进，失去 `tatum` + `matum` 零第三方依赖的结构优势 | 否决 |

## 结论与取舍理由

1. **分阶段演进**：**近期先走路线 A**，以 Linux x86-64 为首个验证平台，验证 `TinyCC` 能否编译 `matum` stage0（`src/`）以及协同 `tatum` 仓验证 `tatum` / `tatum-link` 的可编译性，最终跑通 `matum` L2 12 模块固定点。**远期保留向路线 B 演进的能力**，待 `matum` 语言能力与自举稳定性进一步成熟后再评估用 `matum` 逐步承载 `tatum` 最小子集或核心组件。
2. **不破坏现有开发工作流**：MSVC / GCC / Clang 仍是日常开发、调试与默认构建的宿主编译器；`TinyCC` / `stage0-posix` 仅作为可信自举验证轨道存在，不取代现有 `tools/verify.py` 默认门禁。
3. **跨仓解耦推进**：
   - `matum` 仓负责：`src/` 的 C11 代码对 TinyCC 的兼容性排查（如避开少数编译器专有扩展）、以及可信自举验证脚本/任务卡；
   - `tatum` 仓负责（经 `.ai/inbox/` 交接单）：评估并验证 `TinyCC` 编译 `tatum` 与 `tatum-link`。
4. **后续依赖变更口径**：若后续需要将 `TinyCC` 或 `stage0-posix` 固化为正式构建/测试依赖，须按 `docs/04-tech-selection.md` 评估矩阵补齐记录并另行提交任务卡。

## 正/反示例

### 正例：路线 A 的分阶段验证方式

```sh
# 概念示意（当前尚未集成进仓库脚本，实施时由对应任务卡落地）：
# 1. 在 Linux x86-64 环境下使用 TinyCC 编译 matum stage0（不改现有 CMake 默认路径）
tcc -std=c11 -Isrc src/*.c src/ir/*.c src/backend/*.c src/platform/*.c -o build/tcc/matumc

# 2. 用 TinyCC 编出的 tatum / tatum-link 作为外部汇编与链接器（遵守 I-04）
#    驱动 matum L2 自举并比对 stage1 与 stage2 汇编 SHA256
python tools/bootstrap.py --mode l2
```

### 反例：违反本 ADR 边界的做法

```sh
# 反例 1（违反 I-04）：为了去掉外部工具依赖而在 matum 内部直接手写 ELF/PE 机器码发射器
#   应改由 tatum / tatum-link 承担，或先走 L3 ADR 修改不变量 I-04。

# 反例 2（违反 P-06 与渐进策略）：在未验证 TinyCC 兼容性的前提下，
#   直接把 tools/build.py 或默认 verify.py 的宿主编译器硬替换为 tcc。

# 反例 3（违反红线 11）：在 matum 会话中直接修改 ../tatum/src/ 以修复 TinyCC 编译报错。
#   正确做法是在 ../tatum/.ai/inbox/ 新建交接单，由 tatum 仓侧处理。
```

## 影响与后续动作

- **本仓文档影响**：登记至 [docs/adr/README.md](./README.md) 与 [docs/00-index.md](../00-index.md)；暂不改动 `docs/01-charter.md`（I-04 不变）与 `docs/04-tech-selection.md`（未引入正式依赖）。
- **跨仓协同**：向 `../tatum/.ai/inbox/` 发送交接单，请 `tatum` 仓评估/验证 TinyCC 编译 `tatum` 与 `tatum-link` 的兼容性。
- **后续切片（待单独开卡）**：
  1. **S1**：在 Linux x86-64 上执行 `matum` stage0（`src/`）的 TinyCC 编译可行性探针，记录报错与兼容性缺口；
  2. **S2**：待 `tatum` 侧反馈后，串联 `tcc` 版 `tatum` + `tatum-link` + `matumc`，跑通 L2 12 模块固定点并核对 SHA256。
  3. **S3（远期）**：评估向路线 B 演进的最小切入点（如 `hex0`/`tatum0` 最小子集原型）。
