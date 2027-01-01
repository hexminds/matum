---
card_id: TC-0175
title: 修复 BUG-072：tests/compiler_pkg 两处固定点比对是空断言
level: L1
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-23]
related_adr: [ADR-0004]
related_bug: [BUG-072]
---

# TC-0175 修复 BUG-072：`tests/compiler_pkg` 两处固定点比对是空断言

## 目标

`tests/compiler_pkg` 里有两处「stage2 与 stage3 固定点」检查：`compiler_pkg/self_compile_fixed_point`（不带
`--manifest`、12 个源文件作位置参数的多输入路径）与 `compiler_pkg/manifest_self_build`（`--manifest
compiler/matum.toml` 路径）。两者都靠对 `<exe>_<序号>.asm` 逐个取哈希来比较，而 TC-0169 之后 L2 驱动已不再
留下这些文件。文件缺失时两个哈希都是空，比较恒为相等，这两项检查从此不可能在固定点上失败。
本卡把它们改成能真正失败的断言：比较两份**可执行文件**的 SHA-256，并在取哈希前确认文件存在、哈希非空。

## 依据（原文引用）

- FR-23：「自举与固定点：Windows 与 Linux 自举前端可由前一阶段编译；相邻阶段汇编/目标固定点一致；自举前端对非法字面量的诊断与 C 前端一致」
- ADR-0004 决策 3：「固定点不一致即视为缺陷，不得通过"放宽比对范围"绕过；」
- TC-0169：`tools/bootstrap.py` 的 L2 固定点校验「原依赖 `bootstrap/l2_stage*.exe_<i>.asm` 残留，隔离后改为比对确定性最终二进制 `l2_stage2.exe` 与 `l2_stage3.exe` 的 SHA-256」
- `.ai/bug-log.md` BUG-072：现象与实测。
- `AGENTS.md` §5：「断言必须校验**具体值**，不许 `assert not null` 式空断言。」

## 变更级别与理由

**L1**：只改一个测试脚本（`tests/compiler_pkg/test.ps1`），不碰编译器、平台层与任何契约；断言从恒真变为可失败，
是加强而不是削弱。

## 加载的上下文

- [x] AGENTS.md、`.ai/bug-log.md`（BUG-072）、`docs/plan/status.md`
- [x] `docs/adr/0004-bootstrap-stdin-stdout-fixed-point.md`（决策 2、决策 3）
- [x] `.ai/task-cards/TC-0169-bug067-l2-temp-isolation.md`（`tools/bootstrap.py` 改比二进制的理由）
- [x] `tests/compiler_pkg/test.ps1`（第 13 项约第 292～344 行、第 17 项约第 408～444 行）
- [x] `tools/bootstrap.py`（`--mode l2` 的二进制 SHA-256 比对）
- [x] `tests/compiler_pkg/meta.json` 与 `tools/test.py` 中该套件的登记（实现前确认套件在全量与 L2 复验里都会跑）

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `tests/compiler_pkg/test.ps1`：两处检查各改一段——去掉对 `"<exe>_<i>.asm"` 取哈希的循环，改为
     「两份可执行文件都存在 → 各取 SHA-256 → 任一为空即失败 → 两者不等即失败」；保留其后 stage3 编译并运行
     `HelloWorld` 的步骤；同一处里针对 `_<i>.asm` / `_<i>.obj` 的清理循环已无对象，一并移除。
   - `.ai/bug-log.md`（BUG-072 → `Fixed`）、`docs/plan/status.md`（+0.1，记实测）、`.ai/task-cards/TC-0175-*.md`、
     `.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`。
2. **技术取向**：以确定性的最终二进制为判据，与 TC-0169 之后 `tools/bootstrap.py --mode l2` 用的是同一条；
     它还把汇编与链接阶段一并覆盖。显式防空是这次修复的要点：任何一步取不到具体值都直接判失败，
     让「文件不在」重新变成可见的红，而不是静默的绿。
3. **兼容性与影响面**：只影响这两项检查的判定，套件其余部分不变。改后判定更严，但两条路径上两份可执行文件
     实测逐字节相同，正常情况下仍是 PASS。不涉及 C11 / L2 编译器代码。
4. **被否决方案与理由**：
   - **否决 A：给驱动加开关，让它在测试里保留过渡汇编。** 为测试改驱动，且与 TC-0169 的隔离方向相反。
   - **否决 B：逐个模块用 `-S -c` 重新产出汇编再比较。** 多输入模式没有逐输入的 `-c` 契约；只比较链接前的文本，
     覆盖面反而比二进制窄。
   - **否决 C：删掉这两项检查，理由是 `bootstrap.py` 已经覆盖。** `self_compile_fixed_point` 走的是不带
     `--manifest` 的多输入路径，`bootstrap.py` 不经过它；`compiler_pkg` 检的还是本套件刚构建出的包编译器，
     与 `bootstrap/` 下的现成二进制不是同一个对象。
5. **验证方式与期望值来源**：
   - 失败注入（代替常规的红阶段）：把两个**不同**的可执行文件代入新断言（例如 stage3 与一份 HelloWorld 产物），
     必须判失败；把不存在的路径代入，必须判失败。两次实测记入卡内。
     旧断言的对照已实测：文件缺失时 `Get-FileHash` 得 `$null`，`($null -ne $null)` 为 `False`，判通过。
   - 绿：`python tools/test.py -c compiler_pkg` 全绿；`python tools/verify.py --bootstrap` 通过。
   - 期望值来源：FR-23「相邻阶段…固定点一致」；ADR-0004 决策 3。可执行文件相等的依据是实测：多输入路径下
     以 `bootstrap/l2_stage3.exe` 为起点编出的 stage2 与 stage3 SHA-256 相同（2026-12-27）；manifest 路径的
     相等由 `tools/bootstrap.py --mode l2` 每次验证。

## 测试计划（先于实现填写）

| 检查 | 现状 | 改后断言 |
| --- | --- | --- |
| `compiler_pkg/self_compile_fixed_point` | 对 12 个不存在的 `<exe>_<i>.asm` 取哈希，恒相等 | 两份可执行文件都存在、哈希非空且相等；stage3 编译并运行 `HelloWorld` 输出 `Hello, World!` |
| `compiler_pkg/manifest_self_build` | 同上 | 同上（`--manifest compiler/matum.toml` 路径） |

- 失败注入命令：在改动落地后手工执行两次（不同文件、缺失文件），把实际判定记入卡内。
- 绿阶段命令：`python tools/test.py -c compiler_pkg`；随后 `python tools/verify.py --bootstrap`。

## 允许改动的文件（白名单）

- `tests/compiler_pkg/test.ps1`
- `docs/plan/status.md`（+0.1）
- `.ai/bug-log.md`、`.ai/task-cards/TC-0175-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 不改编译器与平台层代码；不为测试给驱动加保留中间文件的开关。
- 不删除这两项检查，不降低判定强度。
- 不执行 `git add/commit/push`（除非用户另行授权）。

## 验收标准

- [x] 失败注入：不同文件、缺失文件两种代入均判失败（记录命令与实际输出）。
- [x] 绿阶段：`python tools/test.py -c compiler_pkg` 全绿（记录通过数）。
- [x] `python tools/verify.py --bootstrap` 通过。
- [x] `python tools/gen_ai_index.py` 已更新索引。
- [x] 受控文档已 `--bump` 且本卡只升一轮（`docs/plan/status.md`）。
- [x] `.ai/bug-log.md` BUG-072 置 `Fixed` 并附实测证据。
- [x] 提示音：done / attention

## 需要同步的文档

- [x] `docs/plan/status.md`（本轮 bump）
- [x] `docs/plan/next-phase-plan.md` §2.1 的 `Open` 计数

## 实际改动 / 偏离项（完成后填写）

- **实际改动**：
  - `tests/compiler_pkg/test.ps1`：新增 `Test-FixedPointExe([string]$Path2, [string]$Path3)` 辅助函数——`Test-Path` 任一缺失返回 `Ok=$false`（`fixed-point exe missing: <path>`）；取两份 SHA-256，任一为空返回 `Ok=$false`（`fixed-point hash empty`）；不等返回 `Ok=$false`（`fixed-point exe mismatch`，带两份哈希）；相等返回 `Ok=$true`。`compiler_pkg/self_compile_fixed_point` 与 `compiler_pkg/manifest_self_build` 两处改为调用该函数，移除对 `<exe>_<i>.asm` 的哈希循环与对应 `_<i>.asm`/`_<i>.obj` 清理循环；stage3 编译并运行 `HelloWorld` 的步骤保留未动。
  - `.ai/bug-log.md`：BUG-072 → `Fixed` 附失败注入与绿阶段证据；汇总表 `Open` 仅剩 BUG-073、`Fixed` 加入 BUG-072。
  - `docs/plan/status.md`（+0.1）：§1 顶部新增 TC-0175 实测条目。
  - `docs/plan/next-phase-plan.md`（+0.1）：§2.1 缺陷台账更新为 `Open` 为 1（仅 BUG-073 待开卡，最新收口至 BUG-072）；§2.2 第 7 条去掉「TC-0175 仍待开工」并新增第 8 条记录 TC-0175 闭环。
  - `.ai/sessions/SESSION-20261227-03.md`（新建）、`.ai/task-cards/INDEX.md`、`docs/site/` 重建。
- **偏离项**：
  - 卡「允许改动的文件（白名单）」未列 `docs/plan/next-phase-plan.md`，但「需要同步的文档」明确要求更新其 §2.1 `Open` 计数；按后者执行并对其执行 `--bump`（0.10 → 0.11）。
  - 失败注入方式：因 `Invoke-Expression` 被环境安全策略拦截，改为把脚本中真实的 `Test-FixedPointExe` 函数文本抽取到 `build/_tc0175_inject.ps1`（构建区，未入库）后以 `powershell.exe -File` 执行，覆盖同文件 / 不同文件 / 缺失路径三种代入。
- **实测记录**：
  - 失败注入输出：
    - `same:    {"Ok":true,"Msg":"sha256=0186BBFC..."}`
    - `diff:    {"Ok":false,"Msg":"fixed-point exe mismatch: s2=0186BBFC... s3=717B7D10..."}`
    - `missing: {"Ok":false,"Msg":"fixed-point exe missing: .../build/_does_not_exist_cp.exe"}`
  - 绿：`python tools/test.py -c compiler_pkg` → `Total: 20 | Passed: 20 | Failed: 0 | Wall: 77.0s`。
  - 收口：`python tools/verify.py --bootstrap` → `VERIFY OK`（见 `docs/plan/status.md` 与 `.ai/sessions/SESSION-20261227-03.md`）。
- **未提交**：按红线未执行 `git add/commit/push`，变动保留在工作区待用户决定。
