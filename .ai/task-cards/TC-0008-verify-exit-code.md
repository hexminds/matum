---
card: TC-0008
title: 修 verify.ps1 假绿 —— build.ps1 吞掉测试退出码
level: L1
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-15T17:05:00+08:00
related_requirements: [NFR-04]
related_adr: []
related_risks: []
---

# TC-0008 修 verify.ps1 假绿

## 背景

提交落地后按 `plan/status.md` §7 的下一步跑了一次完整 `.\verify.ps1`，脚本最后打印：

```
FAILURE: 1 test(s) failed.
VERIFY OK
```

两者同时出现。退出码 0。也就是说：**测试红了，验证入口报绿**。

根因在调用链的中间一层，不在 `verify.ps1`：

| 层 | 行为 |
| --- | --- |
| `test.ps1` | 失败时 `Write-Host FAILURE` + `exit 1`（正确） |
| `build.ps1` | `& $TestScript` 之后**不看 `$LASTEXITCODE`**，末尾无条件 `exit 0` |
| `verify.ps1` | 只看 `build.ps1` 的退出码 → 得到 0 → `VERIFY OK` |

这条链是 `AGENTS.md`/`documents/process/ai-workflow.md` 里唯一的验证入口。它一旦假绿，前面所有「门禁全绿」的结论都失去意义——包括已经写进 `status.md` 的那些。

## 目标

1. `build.ps1` 在测试失败时把非零退出码冒泡出去。
2. 验证正反两个方向：测试通过 → 0；测试失败 → 非零。
3. 本轮那次 `129/130` 的失败用例要有交代，不能只归因成"偶发"就完事。

## 范围（白名单）

- `build.ps1`（仅测试调用段与退出码）
- `.ai/`：本卡、索引、`bug-log.md`、会话记录
- 文档：`plan/status.md` §3/§5/§7、`09-operations.md` §4

不允许改动：`src/`、`test.ps1`（它本来就是对的）、任何套件与用例。

## 验收标准

| # | 判据 | 检查方式 | 结果 |
| --- | --- | --- | --- |
| V1 | 测试失败时 `build.ps1` 返回非零 | 让测试必然失败（`MATUM_MASM_TIMEOUT_MS=1`）后跑 `-Test limits`，看 `$LASTEXITCODE` | **通过**：3 个用例 FAIL → 打印 `TEST FAILED (test.ps1 exit 1)` → 退出码 **1**（修复前是 0） |
| V2 | 测试通过时仍返回 0 | 正常 `-Test limits` | **通过**：3/3 通过，退出码 0 |
| V3 | `verify.ps1` 在测试红时报 `VERIFY FAILED` | 同上失败条件下跑全 `verify.ps1` | **部分取证**：该分支依赖的输入（`build.ps1` 返回 1）已端到端取证；全量失败跑在 1 ms 预算下每例还要等一轮清理超时，10 分钟只到 43/130，主动掐掉 |
| V4 | 全量真实运行 130/130 且 `VERIFY OK` | `.\verify.ps1` 完整跑一遍 | **通过**：130/130、`VERIFY OK`、退出码 0、45 s（Debug 产物） |
| V5 | 文档门禁全绿 | 四条命令 | **通过**（0/0/0/0） |

## 计划

1. 建卡（本文件）。
2. 改 `build.ps1`：测试调用后检查 `$LASTEXITCODE`，非零即带原码退出。
3. 用 `MATUM_RUN_TIMEOUT_SEC=1` 造必然失败，验证 V1/V3。
4. 恢复预算，跑全量 `verify.ps1` 验证 V4。
5. 把本轮 `limits/test_runaway` 编译超时的证据写进 `bug-log.md`。

## 实际结果

`build.ps1` 测试调用段（第 206–219 行）改为：

```powershell
if ($Test) { & $TestScript -Category $Test } else { & $TestScript }

if ($LASTEXITCODE -ne 0) {
    Write-Host "TEST FAILED (test.ps1 exit $LASTEXITCODE)" -ForegroundColor Red
    exit $LASTEXITCODE
}
```

`verify.ps1` 一行未改——它的 `$LASTEXITCODE` 判断本来就是对的，只是上游骗了它。

### 本轮 129/130 的归因

发现本缺陷的那次 `verify.ps1` 里，唯一失败的用例是 `limits/test_runaway`，失败在**编译**阶段：

```
error: ml64/link exceeded 60000 ms and was terminated (adjust with MATUM_MASM_TIMEOUT_MS)
error: compilation failed (exit code -1)
```

同一二进制单独重编同一文件 **2.2 s**，随后单跑 `limits` 套件 3/3 通过 → **间歇性环境问题**，不是代码回归。机理：`setup_env.ps1` 里 `cmd /c vcvars64.bat && set` 会调用被安全策略拉黑的 `reg.exe`；被拦时导出的环境可能缺 `LIB`/`PATH`，matumc 于是退回"每次编译都 `call vcvars64.bat`"，偶发拖满 60 s 上限。

这条正好说明两件事不能互相替代：**超时保护**（BUG-009/TC-0004）防僵死，**退出码正确**（本卡）防假绿。缺前者会挂 16 分钟，缺后者会把失败写成通过。

## 偏离项与边界

偏离 1（用例选择）：计划用 `MATUM_RUN_TIMEOUT_SEC=1` 制造失败，实测「先压死运行预算」容易被快速程序绕过（它们在 1 s 内就退出了）。改用 `MATUM_MASM_TIMEOUT_MS=1` 压编译预算，三个用例必然编译失败，确定性更好。

边界（V3 只做到部分）：`verify.ps1` 全量失败跑没有走完。理由是成本而非风险——1 ms 预算下每个失败用例仍要等一轮清理超时（约 14 s/例），10 分钟只跑到 43/130。

## 收口

- 状态：`Done`（2026-11-15T17:20:00+08:00）
- 验证：V1/V2/V4/V5 通过，V3 部分取证（输入侧已证）；修复后全量 130/130 + `VERIFY OK` + 退出码 0
- 未提交：`build.ps1` 与 `.ai/`、`documents/` 一起待提交
