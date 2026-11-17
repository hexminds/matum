---
card_id: TC-0018
title: S1 探针：matum 产出可启动 16 位 ROM，并在 Bochs 里留下可比对证据
level: L3
status: Confirmed
owner: funnyddq
created: 2026-11-18
related_fr: [FR-28]
related_adr: [ADR-0014]
related_task: [T-15]
---

# TC-0018 S1 探针：可启动 16 位 ROM

## 目标

用最小的代价回答一个问题：**matum 能不能产出一块真正的、能在模拟器里执行的 16 位 ROM？**

只做这一件事。8086 指令集全覆盖、BIOS 中断实现、clean-room BIOS 源码都不在本卡范围内。

## 前置

- **ADR-0014 已 Accepted（2026-11-18，使用者批准）**，宪章 §3.1/§3.2/§8 平台条款同步修订（0.2 → 0.3）。本卡据此转入 `Confirmed`。
- Roadmap 已登记 T-15。

## 开工前的事实（2026-11-18T01:15–01:30 实测）

| 项 | 结论 | 证据 |
| --- | --- | --- |
| NASM 能否出 16 位 flat 镜像 | **能** | `NASM 3.02`；`BITS 16` + `ORG 0F000h` + `-f bin` → 32 字节镜像，opcode `B8 00 B8 / 8E D8 / C6 06 00 00 4D / EB F4` 与源一一对应 |
| 是否需要链接器 | **不需要** | `-f bin` 直出 flat 二进制；ROM 校验和与长度填充由汇编期 `times` + 一个字节修正完成 |
| 16 位 MASM（`ml.exe`） | **没有** | `command -v ml` 为空；MASM 侧只有 64 位 `ml64` |
| Bochs | **已安装，但执行链未打通** | `C:\Program Files\Bochs-3.1`（另有 `C:\Users\marcv\src\bochs-3.1` 一份）。两种装法都在 POST 后停在同一句 `prefetch: EIP [00010000] > CS.limit [0000ffff]`，既无 `0xE9` 输出也无后续日志 |
| 已排除的 Bochs 假设 | ①`romimage` 缺 `address=` / 镜像不是 64KB 整（报 `System BIOS must end at 0xfffff`，已修）②选项 ROM 校验和不为 0（主板 BIOS 会跳过，已修）③复位向量写成 2 字节近跳导致跳到 `FFF3`（已改 `EA` 远跳） | 三次都是真实错误并已改正，但都没换来执行证据 |

### 追加判定（2026-11-18T01:32，决定性）

用「原厂 BIOS + 标准引导扇区」做对照，把"是不是我们镜像的问题"彻底排除：

| 对照实验 | 结果 |
| --- | --- |
| `BIOS-bochs-latest`（SeaBIOS 128KB @E0000）+ 软盘引导扇区（`mov al,'B'; out 0xE9,al` … `55AA`） | 无 `BOOT!` 输出；日志同样停在 `prefetch: EIP [00010000] > CS.limit [0000ffff]` |
| `BIOS-bochs-legacy`（64KB @F0000）+ 同一引导扇区 | 同上，**连报错的 tick 都相同（229368）** |
| 自有 64KB BIOS（复位向量在 `FFF0`、`EA` 远跳、`ORG 0F000h`）+ 同一套件 | 同上 |
| `cpu: model=pentium` / 默认模型 | 无差异 |

两种完全不同的 BIOS 镜像、CPU 模型、启动介质都停在同一处、同一 tick —— 说明失败发生在 **Bochs 自己的启动路径**上，我们产的镜像连"被执行的机会"都还没有。

**结论：Bochs 这一关是本卡的主要未知，且已确认与 matum、与我们的镜像都无关。** 先把 Bochs 跑通（或换模拟器），再加 matum 的发射，否则会把两边的失败混在一起。

探针产物（临时目录，可复现）：`%TEMP%\rom8086\`，含 `optrom.asm`（选项 ROM）、`bios64k.asm`（自有 BIOS）、`bootsect.asm`（引导扇区）、`bochsrc*.txt` 五份配置。

## 验收（S1 的口径）

- [ ] `bochs` 能以我们产的镜像启动，并在**不改配置**的前提下稳定复现"执行到我们自己的代码"的证据：
  端口 `0xE9` 输出出现 `MATUM`，或 `B8000` 显存首字符变成预期值
- [ ] 证据可从日志/内存 dump 自动比对，不依赖人眼看屏幕（NFR-05 同源：判定必须是可复现的机器结论）
- [ ] 同一个 `.mtm` 源经 `matumc --target=8086-rom` 走到 `nasm -f bin`，中间产物（`.asm`）与最终 `.bin` 都可复现
- [ ] 新增用例进测试套件，且失败时有明确诊断（不是"ROM 没反应"这种无法定位的输出）

## 允许改动的文件（白名单，S1 阶段）

- `src/backend/inline_asm.c` / `.h`（新增 `nasm` 方言渲染；16 位操作数形状）
- `src/backend/backend_8086.c` / `.h`（新增，指令选择的最小骨架）
- `src/platform/rom8086/`（新增：写 `.asm`、调 `nasm -f bin`、长度填充与校验和）
- `src/main.c`（新增 `--target=8086-rom` 选项与分派）
- `tests/rom8086/`（新增套件 + `test.ps1` + `bochsrc` 模板）
- `documents/06-low-level-design.md`（新增目标契约）、`documents/04-tech-selection.md`（NASM/Bochs 进工具链表）
- `documents/plan/roadmap.md`、`status.md`、`.ai/**`

## 明确禁止

- 不得改 `src/ir/`（I-02）；需要改 IR 才能完成 16 位发射，说明 ADR-0014 应作废，而不是绕过。
- 不得引入自研汇编器/链接器（宪章 §3.2、ADR-0006）。
- 不得把 IBM 5150 BIOS 原始列表写入仓库（版权）。
- 不得为了让用例过而放宽断言或跳过执行证据。
- 通用禁止项见 `AGENTS.md` 红区。

## 测试计划（先于实现填写）

1. **环境用例**：`tests/rom8086/bochs_smoke` —— 用手写的 `.asm` 产 ROM，断言 Bochs 日志里出现标记字符。**它先红**，
   证明判定通道本身可用；这条不依赖 matum。
2. **发射用例**：`tests/rom8086/emit_hello` —— 同一个源文件由 `matumc --target=8086-rom` 发射，断言 `.asm` 含
   预期指令、`.bin` 长度与校验和正确、Bochs 里出现同一标记。
3. **负向用例**：源里用 `f64` / `String` 时，编译期报 `<文件>:<行>: error: <特性> is not supported on target 8086-rom`
   并以非零退出，**不产出 `.bin`**。

## 实际改动 / 偏离项（完成后填写）

待填。
