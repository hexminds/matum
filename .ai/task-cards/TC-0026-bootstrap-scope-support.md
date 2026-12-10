---
card_id: TC-0026
title: 自举前端同步支持 :: 词法与解析，双前端同口径并复验固定点
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-11
related_fr: [FR-01]
related_adr: [ADR-0017]
related_task: [T-16]
---

# TC-0026 自举前端同步 :: 并复验固定点

## 目标

让自举前端（根 `matumc.mtm`）与 C 前端同样识别并解析 `::`，保证双前端对同一份源码
给出一致结果；重新走 bootstrap 链并确认 stage1.asm == stage2.asm（I-05）。

依赖：TC-0024（词法）、TC-0025（C 前端解析）必须先 Done。本卡不改 C 前端。

## 依据（原文引用）

- ADR-0017 D4：「`matumc.mtm`（自举前端）必须同步支持 `::` token 与解析；在它支持之前，宿主前端不得单独切换语法（I-12/RISK-01）」。
- ADR-0017 D4：「固定点（I-05）比较的是 stage1/stage2 的 `.asm` SHA256，本 ADR 生效前不得改变任何现有用例的语义输出；迁移期间先以「双前端都能解析旧写法 + 新写法」过渡，再统一切换」。
- `01-charter.md` I-05 / I-12；`documents/plan/risks.md` RISK-01。

## 变更级别与理由

**L2**：改自举前端源码（编译器自身）与固定点产物，触及双前端一致性与 I-05 不变量。
ADR-0017 已 `Accepted`；本卡是 T-16 切片 S2，是后续存量迁移（TC-0027）的前置闸门。

## 加载的上下文

- [x] AGENTS.md
- [x] `documents/adr/0017-namespace-and-member-separators.md` D4
- [x] `matumc.mtm`（词法 `:413`、解析 `:1423` `:1619` `:1787` `:2565`、token 常量段 `:96` `:115`）
- [x] `bootstrap.ps1`（stage0→stage2 全链与固定点 SHA256 比对）
- [x] `tests/bootstrap/test.ps1`（stage1 侧同口径断言写法）
- [x] `bootstrap/stage1.mtm`、`bootstrap/stage2.mtm`（根 `matumc.mtm` 的再生产物）

## 允许改动的文件（白名单）

- `matumc.mtm`（根，唯一手写源：新增 `TOK_SCOPE` 常量、词法 `::` 优先、解析器静态链）
- `bootstrap/stage1.mtm`、`bootstrap/stage2.mtm`（由 `bootstrap.ps1` 从根 `matumc.mtm` 覆盖生成，不手改）
- `tests/bootstrap/`：新增 stage1 侧 `::` 断言与旧写法迁移提示断言（含 `test.ps1`/`meta.json` 若需登记）
- `documents/plan/status.md` §2（记录新固定点 SHA，一轮 +0.1）

## 明确禁止

- 不得改 `bootstrap/matumc.mtm`（65 KB 旧文件，token 编号与现链不同，不在固定点链路上）。
- 不得改 `src/` 下任何 C 前端文件（属 TC-0024/0025）。
- 不得让 stage1/stage2 的语义输出相对旧版发生非 `::` 相关的变化；不得改变退出码契约。
- 不得迁移存量 `.mtm` 源码（属 TC-0027）；不得删除兼容路径（属 TC-0028）。

## 实现要点

1. token 常量：根 `matumc.mtm` 与 `bootstrap/stage1.mtm` 是同一份文件（SHA256 `6e9388de…`），当前 `TOK_COLON=39`、`TOK_DOT=41`（`:99/:101/:125/:127`）。新增 `TOK_SCOPE` 时在该文件现有编号后追加，双份保持同源；`bootstrap/matumc.mtm`（旧 65 KB 文件，编号 38/无 DOT）不在链路上，不得照抄。
2. 词法：`ch == 58`（`:`）处先判下一字符是否也是 58，是则发 `TOK_SCOPE` 并吞两字符；否则维持原单冒号分支。
3. 解析：与 TC-0025 同样的五类静态位置改为接受 `TOK_SCOPE`，成员链保留 `TOK_DOT`；迁移提示文案与 C 前端**逐字一致**。
4. 固定点链：新 `matumc.mtm` 会改变编译器自身产物，stage1/stage2 由同一份新源码编译，预期仍收敛；若不等，说明双前端行为仍有差异，须先修差异再收口。
5. 新增 stage1 侧用例必须覆盖：`::` 别名调用、`::` 枚举变体、旧 `.` 写法迁移提示三条。

## 测试计划（先于实现填写）

- 新增用例：`tests/bootstrap/` stage1 侧 3 条同口径断言。
- 红阶段命令与预期失败：`.\test.ps1 -Category bootstrap` → 新 stage1 用例 FAIL（`::` 被当作意外 token）。

## 验收

- [ ] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [ ] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数）
- [ ] `.\verify.ps1` 通过（有代码改动，不得用 `-DocsOnly`）
- [ ] `.\bootstrap.ps1 -NoClean` 固定点一致，新 SHA 记入卡末与 `documents/plan/status.md` §2
- [ ] 受控文档 `documents/plan/status.md` 已 `--bump`，本卡只升一轮 +0.1
- [ ] 提示音：done / attention
- [ ] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `documents/plan/status.md` §2 固定点 SHA 与决策记录

## 实际改动 / 偏离项（完成后填写）

<待实现>
