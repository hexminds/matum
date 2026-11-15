---
card_id: TC-0003
title: 修通自举固定点验证（bootstrap 三处缺陷）并关闭 GAP-05
level: L2
status: Done
owner: funnyddq
created: 2026-11-15
related_fr: [FR-23, NFR-01]
related_adr: [ADR-0004]
related_task: [T-04]
---

# TC-0003 修通自举固定点验证并关闭 GAP-05

## 目标

让 `.\bootstrap.ps1` 能真正跑完并给出固定点结论，从而把 `I-05`（自举确定性）从「文档声称」变成「现场证据」：

1. 修 `bootstrap.ps1` 产物预清理的丢参缺陷（BUG-005）。
2. 让 stage0 只构建、不连带跑测试（BUG-007）。
3. 让 `build.ps1 -Clean` 的逐项删除可容错（BUG-008），避免单项被拦导致整体中断。
4. 取得 `stage1.asm` / `stage2.asm` 的 SHA256，写进 `plan/status.md`，关闭 GAP-05，把 FR-23 / NFR-01 升回「已覆盖」。

## 依据（原文引用）

- `01-charter.md` §5 I-05：「输出确定性：自举 stage1 与 stage2 的汇编 SHA256 一致」
- `03-requirements.md` FR-23：「固定点由根 `bootstrap.ps1` 比对 `stage1.asm` / `stage2.asm` 的 SHA256」
- `03-requirements.md` NFR-01：「根 `bootstrap.ps1` 的 stage1/stage2 SHA256 比对通过；无时间戳、无绝对路径写入输出」
- `07-traceability.md` GAP-05（原缺口：本环境未能现场复跑）
- ADR-0004：「固定点不一致即视为缺陷，不得通过"放宽比对范围"绕过」

## 变更级别与理由

**L2**。理由：`bootstrap.ps1` 是固定点验收的唯一入口，其行为等同于验收契约；`build.ps1 -Clean` 的行为契约在 TC-0002 已定为白名单，本卡只加容错，不扩范围。

**无需新 ADR**：这三处都是实现与既有契约（I-05、ADR-0004、BUG-001 的白名单决定）的偏离修复。

## 加载的上下文

- [x] `AGENTS.md`
- [x] `01-charter.md` §5、`03-requirements.md` FR-23 / NFR-01、`07-traceability.md`
- [x] `adr/0004-bootstrap-stdin-stdout-fixed-point.md`
- [x] `bootstrap.ps1`、`build.ps1` 全文
- [x] `.ai/bug-log.md` BUG-004 / BUG-005

## 允许改动的文件（白名单）

- `bootstrap.ps1`（预清理段、stage0 调用参数、`-Clean` 返回码处理）
- `build.ps1`（仅 `if ($Clean) { ... }` 段的容错）
- `documents/plan/status.md`（固定点实测结果、未验证面、复现命令、变更记录）
- `documents/07-traceability.md`（FR-23 / NFR-01 状态、GAP-05 关闭）
- `documents/plan/roadmap.md`（Gate G1 勾选）
- `documents/09-operations.md`（坑表两条、命令表一行）
- `.ai/bug-log.md`（BUG-005 / 007 / 008 置 `Fixed`）
- `.ai/task-cards/TC-0003-*.md`（本卡）、`.ai/task-cards/README.md`（索引）
- `.ai/sessions/SESSION-20261115-03.md`（本轮交接）

## 明确禁止

- 不得放宽固定点判据（不得改成"比较前 N 行"、"忽略空白"、改为比较 exe）。
- 不得修改 `matumc.mtm`、`src/**`、`tests/**`。
- 不得为了让比对通过而删掉 `stage1.asm` / `stage2.asm` 的比对步骤。
- 不得 `git commit`（未获授权）。

## 实现要点

### 1. BUG-005：预清理丢参

```powershell
foreach ($p in @($Stage1Exe, $Stage1Asm, $Stage1Obj, $Stage2Exe, $Stage2Asm, $Stage1Input, $Stage2Input)) {
    if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force }
}
```

### 2. BUG-007：stage0 只构建

`& build.ps1 @BuildArgs -SkipTest`。

### 3. BUG-008：`-Clean` 容错

每项 `try/catch` 独立处理；失败项收集后汇总，打印清单并 `exit 1`（不静默）；`bootstrap.ps1` 收到非零返回码时打印 `[warn] clean incomplete; continuing` 后继续（产物会覆盖写）。

## 测试计划（先于实现填写）

- **红阶段**：`.\bootstrap.ps1` → 现状在预清理抛 `Remove-Item: missing path operand`（BUG-005，已实测 2026-11-15T14:02）。
- **红阶段**：去掉 `-SkipTest` 时 `.\bootstrap.ps1` 会先跑全量测试并在 `tests/_test_tmp` 删除处被拦（BUG-007，已实测 14:24:58）。
- **绿阶段**：`.\bootstrap.ps1 -NoClean` → `native bootstrap OK`，两份汇编 SHA256 相等。
- **容错验证**：`.\bootstrap.ps1`（默认路径）→ `Clean INCOMPLETE: tests\_test_tmp` + `[warn] clean incomplete` 后仍继续到 stage0 构建成功。

## 验收

- [x] `.\bootstrap.ps1 -NoClean` 输出 `native bootstrap OK`，退出码 0
- [x] `stage1.asm` 与 `stage2.asm` SHA256 相等：`7300B963E6AF5F384B52DD7F83BB5F67B51ADC6513C1C24198C4A6E914ADA944`（各 1 422 142 字节）
- [x] 默认路径的 `-Clean` 失败不再中断自举（打印失败项 + 警告后继续）
- [x] `plan/status.md` §2 增「自举固定点」行、§5 未验证面按事实改写、§6 增自举命令、§7 追加记录
- [x] `07-traceability.md` FR-23 / NFR-01 → 「已覆盖」；GAP-05 移入 §3.1 已关闭缺口
- [x] BUG-005 / BUG-007 / BUG-008 → `Fixed`
- [ ] 受控文档升版：本轮**不做** +0.1——全部受控文档尚未入库，`doc_version.py` 要求新增文档保持 `0.1`
- [x] DoD 任务级清单勾选

## 需要同步的文档

- [x] `plan/status.md`：§1 测量时间与产物、§2 自举行、§5 未验证面、§6 复现命令、§7 变更记录
- [x] `07-traceability.md`：FR-23 / NFR-01 状态与证据；GAP-05 关闭
- [x] `plan/roadmap.md`：Gate G1 五项勾选，`verify -DocsOnly` 保留未勾并注明受阻原因
- [x] `09-operations.md`：命令表 `.\bootstrap.ps1` 补 `-NoClean` 说明；坑表增两条
- [x] `.ai/bug-log.md`：BUG-005 / 007 / 008 与汇总表

## 实际改动 / 偏离项（完成后填写）

### 实际改动

| 文件 | 改动 |
| --- | --- |
| `bootstrap.ps1` | ① 预清理由逗号列表改为 `foreach` + `Test-Path -LiteralPath` + 逐条删除；② stage0 调用 `build.ps1` 加 `-SkipTest`；③ `-Clean` 返回非零时打印 `[warn] clean incomplete; continuing` 而不中断 |
| `build.ps1` | `-Clean` 白名单循环改为逐项 `try/catch`：失败项收集、汇总打印 `Clean INCOMPLETE`、给出原因提示并 `exit 1`；新增项全清时仍打印 `Clean done.` |
| `documents/07-traceability.md` | FR-23 / NFR-01 → 已覆盖（附 SHA256 实测）；GAP-05 从缺口表移入 §3.1 已关闭缺口 |
| `documents/plan/status.md` | §1 产物改 Release 175 616 字节；§2 增自举固定点行；§5 未验证面按事实改写（新增"产物不留存"一行）；§6 增自举命令；§7 追加 14:26 记录 |
| `documents/plan/roadmap.md` | Gate G1 五项勾选并补证据时间；`verify -DocsOnly` 保留未勾、注明受 T-05 阻塞 |
| `documents/09-operations.md` | 命令表自举行补 `-NoClean`；坑表增 `Clean INCOMPLETE`（预期行为）与 `missing path operand`（已修）两条 |
| `.ai/bug-log.md` | BUG-004 补"配额按 turn 累计"观察；BUG-005 → `Fixed` 并记 SHA 证据；新增 BUG-007 / BUG-008 → `Fixed`；汇总表更新 |

### 验证证据

```
.\bootstrap.ps1 -NoClean   (2026-11-15T14:25:11+08:00)

[stage1] matumc.exe compiles matumc.mtm -> stage1.exe
[stage1] stage1.exe compiles matumc.mtm -> stage1.asm
[stage2] ml64 assembles stage1.asm
[stage2] link -> stage2.exe
[stage2] stage2.exe compiles matumc.mtm -> stage2.asm

stage1.asm SHA256: 7300B963E6AF5F384B52DD7F83BB5F67B51ADC6513C1C24198C4A6E914ADA944
stage2.asm SHA256: 7300B963E6AF5F384B52DD7F83BB5F67B51ADC6513C1C24198C4A6E914ADA944

 native bootstrap OK
exit=0
```

默认路径的容错验证（same turn，删除配额已耗尽）：

```
Cleaning (whitelist)...
  remove: tests\_test_tmp
  FAILED: tests\_test_tmp
  remove: documents\site
Clean INCOMPLETE: tests\_test_tmp
[warn] clean incomplete; continuing (artifacts will be regenerated)
Build succeeded: build\matumc.exe
```

### 偏离项

1. **默认路径（不带 `-NoClean`）在本轮未跑到固定点比对**：宿主的删除配额按 turn 累计（BUG-004），删完 `tests/_test_tmp` 后配额耗尽，随后删 `bootstrap/stage1.obj` 被拦。固定点证据来自 `-NoClean` 路径；两条路径除"是否先清理"外完全同构，判据相同。**待下一 turn 补一次默认路径的完整记录**。
2. **`bootstrap/stage1.*` 在本轮末被部分删除**（`bootstrap/` 是 gitignore 的可再生产物，不影响结论；证据是 SHA256 文本而非产物文件）。
3. **无 `--bump`**：全部受控文档仍未入库，`doc_version.py` 要求新增文档保持 `0.1`，升版留到首次提交之后。
4. **Release 产物未跑全量测试**：`bootstrap.ps1` 的 stage0 默认 `-Release`，所以当前 `build/matumc.exe` 是 175 616 字节的 Release 产物；用它复跑 `.\test.ps1` 时本 turn 删除配额已耗尽（BUG-004），在第一个套件前中断。`plan/status.md` §3 的 129/129 仍只对 Debug 产物成立，已在 §3 与 §5 显式标注。下一 turn 补跑。
