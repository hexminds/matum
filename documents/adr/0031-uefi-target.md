---
title: UEFI 目标（--target=uefi）
adr_id: ADR-0031
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-19
source_of_truth: false
---

# ADR-0031 UEFI 目标（`--target=uefi`）

## 状态

`Accepted`（2026-12-19 批准：评审确认 `--target=uefi` 产出 PE32+ `.efi` 属语言级编译器后端能力，仍在 matum 范围内；Boot Services 接线与 PE/COFF 输出器实施细节在实施任务卡定稿，不阻塞本 ADR。补充记录——OS 内核应用层已转 atalanta（2026-12-19 范围冻结），本目标服务于 atalanta 内核/引导组件的编译）

## 背景

`documents/plan/os-language-plan.md` §3 C3 记录「UEFI 目标」为语言层未完成项：当前目标仅 `win64`（宿主）与 `x64-freestanding`、`8086-rom`。OS 开发需要产出 UEFI 引导程序/固件组件（PE32+ `.efi` 镜像），以替代/补充现有 16 位 `tatum` 引导路径，让内核（atalanta）直接以 UEFI 入口启动。

## 约束

- UEFI 使用 Microsoft x64 调用约定（与 Win64 一致），复用现有 ABI 事实（FR-13）。
- I-02：不引入汇编文本；UEFI 入口/ABI 常量在 `src/backend/**` 处理。
- 产出格式为 PE32+（COFF），需在无宿主链接器下自产目标文件（对齐 FR-30「纯净 COFF64」路径）或明确外部链接方案（实施 ADR 定稿）。
- I-05：双前端同步；I-06：UEFI 目标正例 + 不支持特性负例。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| 新增 --target=uefi，产 PE32+ .efi | 内核/引导一体、现代固件直接加载 | 需 PE/COFF 输出器与 UEFI 调用约定表 | **采纳** |
| 维持 8086-rom/tatum 引导链 | 已有验证 | 不能直接产出 UEFI 组件 | 保留为既有目标，不替代 |
| 依赖外部链接器生成 .efi | 快速 | 引入外部依赖、违反自产目标文件方向 | 暂缓/拒绝 |

## 决策

1. 新增目标 `--target=uefi`，产出 PE32+（COFF/EFI 子系统）可加载 `.efi`。
2. 入口约定 `EfiMain(handle, system_table)`，调用约定 Microsoft x64。
3. 复用 `x64-freestanding` 的 `--no-runtime` 精神：不注入宿主运行时，堆/内存经 UEFI Boot Services（实施 ADR 定稿接线方式）。
4. PE/COFF 输出器优先自产（无外部链接器）；若暂缓，则显式登记外部方案为已知缺口，不静默。
5. `8086-rom`/`x64-freestanding` 目标行为不变。

## 理由

UEFI 是现代 x86-64 固件的标准引导接口，是内核直接启动的必经路径；PE32+ 输出与现有 COFF64 目标文件产出一脉相承。

## 后果

- 正：内核可经 UEFI 直接引导，摆脱 BIOS/16 位引导链约束。
- 负：需要 PE/COFF 输出器、UEFI 引导服务表接线，工作量较大。
- 中性：与 8086-rom/tatum 引导链并存，不替代。

## 不变量合规检查

| 不变量 | 影响 | 说明 |
| --- | --- | --- |
| I-02 | 是 | ABI/入口在后端，IR 不含汇编文本 |
| I-05 | 是 | 双前端同步 |
| I-06 | 是 | UEFI 正例 + 不支持特性负例 |
| I-10 | 是 | L3 变更，ADR 先行（本 ADR） |

## 复审触发条件

- 若决定引入外部链接器生成 .efi，复审自产目标文件方向。
- 引入 UEFI Boot Services 内存管理接线时，与 ADR-0027 堆钩子复审对齐。

## 关联

- `documents/plan/os-language-plan.md` §3 C3
- `documents/03-requirements.md` FR-30（x64 裸机目标）
- ADR-0027（堆钩子）、ADR-0030（三层 stdlib）
