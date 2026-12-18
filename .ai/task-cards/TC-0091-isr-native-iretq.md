---
card_id: TC-0091
title: 用 tatum TC-378 原生 iretq 替换 isr.asm 硬编码
level: L1
status: Completed
owner: funnyddq
created: 2026-12-17
closed: 2026-12-18
related_fr: [M6, T-18]
related_task: [T-18]
---

# TC-0091 原生 iretq 收口

## 目标
把 `tests/x64_os/kernel/isr.asm` 中 `isr_irq1_stub` 与 `isr_spurious_stub` 末尾的
`db 0x48, 0xCF` 替换为 `tatum` TC-378 提供的原生 `iretq` 助记符，保持目标字节逐字节一致。

## 依据
- tatum 回执（对话口径，见 `SESSION-20261217-01` Known Issues）：`iretq` 已由 TC-378 交付，
  提交 `73d92c4 feat(lang-asm): TC-378 add iretw, iretd, and iretq instruction forms`。
- tatum `.ai/task-cards/TC-378-iretq-iretd-iretw.md`：64 位模式下 `iretq` 编码 `48 CF`。
- matum 来单 `tatum/.ai/inbox/2026-12-16-matum-iretq-native.md` 请求事项 2/3 已满足。

## 变更级别
L1：单文件内实现等价替换，不改公开契约、不改行为；有字节等价证明与既有 x64_os 套件覆盖。

## 允许改动的文件
- `tests/x64_os/kernel/isr.asm`
- `.ai/task-cards/TC-0091-isr-native-iretq.md`（新建）
- `.ai/sessions/SESSION-2026*.md`（新建或续写）
- `documents/plan/roadmap.md`（version +0.1）、`documents/plan/status.md`（version +0.1）

## 明确禁止
- 不写 tatum 仓任何路径（含 inbox）；本轮为只读取证。
- 不改测试断言；不改编译器与自举链。

## 验收标准（可判定）
1. 字节等价：`tatum --syntax=nasm -f win64` 分别汇编 `db 0x48,0xCF` 与 `iretq` 版本，目标文件逐字节相同（已取证：598 字节，identical=True）。
2. `.\test.ps1 -Category x64_os -NoReport` 双前端 6/6（COM1 banner 与 Shell 命令匹配）。
3. `.\verify.ps1` 全量通过；三道文档门禁 0 error。
4. 自举固定点 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块一致（isr.asm 不在自举链，预期不变）。

## 实现要点
- 两处替换：`isr_irq1_stub`（原第 98 行）、`isr_spurious_stub`（原第 101 行）。
- 保留 `iretq` 裸写法，不用 `db`；注释随助记符不再需要。

## 风险与剩余项
- tatum 侧来单尚未删除：按跨仓零写入默认口径，本仓不替对方删除；由 tatum 会话自行处理。

## 收口（2026-12-18）
- 处理 tatum 回执 `.ai/inbox/2026-12-16-matum-iretq-native-reply.md`：确认 `isr.asm` 两处保持
  `iretq`，无 tatum 侧改动需求；`python tests/x64_os/test.py` 双前端 16/16、`.\verify.ps1`
  `VERIFY OK`（395/395）。按回执 §5 删除该回执单。
- `tatum/.ai/inbox/2026-12-16-matum-iretq-native.md`（tatum 侧来单）按红线 11 只读，不由本仓删除。
