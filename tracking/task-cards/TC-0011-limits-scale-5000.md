---
card: TC-0011
title: limits 规模用例提升到 5000 并关闭 G2「5000 符号 / 5000 字面量」
level: L1
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-16T01:44:00+08:00
related_requirements: [FR-27, NFR-05]
related_adr: []
related_risks: [RISK-09]
---

# TC-0011 limits 规模用例提升到 5000

## 背景

`plan/roadmap.md` G2 的第三条要求「`limits` 套件覆盖到 5000 符号 / 5000 字面量」，长期停在「部分」：仓库里的 `limits/test_many_symbols`、`limits/test_many_literals` 只有 300 符号 / 1100+300 字面量。这个规模只证明「刚越过旧上限（256 / 1024）」，不能说明表是按需增长——换一个有 5000 天花板的实现同样能通过。

真正做 5000 规模的探针时先撞上的是 BUG-011（大栈帧缺少栈探测，Windows 上随机 `0xC0000005`），该崩溃已由 TC-0010 修复。修完之后 5000 规模才有条件落成常驻用例。

## 目标

1. 把两个规模用例提升到 5000：5000 结构体 / 5000 枚举常量 / 5000 全局变量 / 5000 函数，以及 5000 字符串字面量 + 5000 浮点字面量。
2. 用例可复现：规模由脚本参数给定，不靠手写 2 万行。
3. 不改编译器：本卡只补测试资产，代码零改动。
4. 全量套件不得因此变慢到不可接受；如变慢，量化后写进 `plan/status.md`。

## 范围（白名单）

- `tests/limits/gen_scale.py`（新增，规模生成器）
- `tests/limits/test_many_symbols.mtm`、`tests/limits/test_many_literals.mtm`（重新生成）
- `tests/limits/test.ps1`（`ExpectOutput` 随规模改）、`tests/limits/meta.json`（描述）
- 文档：`plan/status.md`、`plan/roadmap.md`、`07-traceability.md`
- `.ai/`：本卡、索引、会话记录

不允许改动：`src/` 任何文件、其他套件、`tests/scripts/test_runner.ps1`。

## 验收标准

| # | 判据 | 检查方式 | 结果 |
| --- | --- | --- | --- |
| R1 | 5000 符号用例编译并输出正确值 | `build\matumc.exe` 编译后运行，期望 `7 / 4999 / 4999 / 4999` | **通过**：编译 2.5 s，运行 0.1 s |
| R2 | 5000 字面量用例编译并输出正确值 | 同上，期望 `lit4999` / `4999.5` | **通过**：编译 2.6 s，运行 0.1 s |
| R3 | 生成器可复现同规模文件 | `python tests/limits/gen_scale.py 5000` 重跑，内容不变 | **通过**（幂等，行尾统一 CRLF） |
| R4 | 套件内全部通过 | `.\tests\limits\test.ps1` | **通过**：4/4 |
| R5 | 全量无回归 | `.\verify.ps1` | **通过**：131/131、`VERIFY OK`、退出码 0、53 s |
| R6 | 文档门禁全绿 | 四条命令 | **通过**：0/0/0 + selftest 9/9 |

## 实际做法

`tests/limits/gen_scale.py` 按规模参数生成两个 `.mtm`，行尾显式写 `\r\n`、末尾恰好一个换行，与既有用例一致；两个被生成文件头部标注「由 gen_scale.py 生成，勿手工编辑」。

`limits` 套件耗时（单次）从约 8 秒升到约 15 秒，增量来自两处：5000 规模文件的编译（各约 2.5 s）和测试运行器为报告采集中间表示时再编译一次（`--tokens --ast --ir`，输出 6.2 MB / 2.6 MB，PowerShell 管道捕获占大头）。全量 `verify.ps1` 因此从 45 s 升到 53 s。

## 边界与未做

- **边界 1：不改 `test_runner.ps1`。** 若给超大规模用例加一个「跳过中间表示采集」的开关，`limits` 套件可回到约 8 秒。但那是共享基础设施改动，影响全部 15 个套件，本卡不做；要做得另立卡并给出报告功能不回归的证据。
- **边界 2：自举前端跑不了 5000 规模。** 实测 `bootstrap/stage1.exe` 对 5000 符号文件（474 KB）直接报 `error: input file exceeds 131071 bytes`；900 符号（81 KB）能完整编译（`g899`/`fn899` 均在产物里），300 符号同样完整。也就是说**自举前端当前的规模门槛是输入文件 131071 字节，不是符号条目数**，且超限是显式报错而非静默截断（符合 NFR-05）。GAP-02 里「`glob_*`/`fn_*` 256」的实际约束力据此需要重估——已在本卡同期更新 `07-traceability.md` 的 GAP-02 备注。
- **未做**：5000 规模只在 C 版编译器上取证。自举前端要支持同规模，得先解决输入文件上限（GAP-02 的另一面），不在本卡范围。

## 收口

- 状态：`Done`（2026-11-16T01:48:00+08:00）
- 验证：R1–R6 全过；`plan/roadmap.md` G2 第三条据此打勾。
