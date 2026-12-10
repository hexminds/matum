---
card_id: TC-0026
title: 自举前端同步支持 :: 词法与解析，双前端同口径并复验固定点
level: L2
status: Done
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

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category bootstrap -NoReport` → 24/25，`stage1_scope_fields` FAIL：`::` 被读成两个冒号、无对齐立即数）
- [x] 绿阶段：`.\test.ps1 -Category bootstrap -NoReport` → 25/25；全量 `.\verify.ps1` → 167/167 `VERIFY OK`
- [x] `.\verify.ps1` 通过（有代码改动，未用 `-DocsOnly`）
- [x] `.\bootstrap.ps1 -NoClean` 固定点一致：新 SHA `C441531D8B2B8664023659CA69D8DC264C28205494681C470C4A9D761BE0494F`（stage1=stage2，各 1 469 940 字节），已记入卡末与 status.md §2
- [x] 受控文档 status.md 已 `--bump` 0.42→0.43（单轮 +0.1），门禁 0/0/0
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `documents/plan/status.md` §2 固定点 SHA 与决策记录

## 实际改动 / 偏离项（完成后填写）

- **词法**：根 `matumc.mtm` 新增 `let TOK_SCOPE: i32;` + `TOK_SCOPE = 48`（追加在现有最大编号 47 之后，不动 TOK_COLON=39/TOK_DOT=41）；`ch == 58` 分支先判 `src_peek()==58`，是则发 TOK_SCOPE 吞两字符，否则原单冒号路径——`:::` → SCOPE + COLON。未碰 `bootstrap/matumc.mtm`（旧 65 KB 文件，不在链路上）。
- **解析（过渡态）**：新增 `is_sep()`（DOT 或 SCOPE 均返回 1），4 处 struct 字段链改用它：`parse_member_path` 的 while、`parse_primary` 的 `&` 分支与 ident 分支、`parse_assign_or_call` 的字段赋值入口。C 前端未改（不属本卡）。
- **固定点**：`.\bootstrap.ps1 -NoClean` 从旧 `4E495AFA…7BBA6C` 变为 `C441531D…0494F`；stage1.exe 271 360 B、stage2.exe 421 376 B（旧 270 848 / 420 352）。I-05 只要求 stage1 = stage2 相等，本轮相等。
- **偏离项 1（经用户决策）**：卡的实现要点 3「五类静态位置」与测试计划「3 条 stage1 别名调用/枚举变体/迁移提示用例」按 C 前端结构写，但自举前端只有 struct 子集——无 enum/import/alias/namespace token。实测 stage1 编译 `Color::RED` 报 `undefined symbol 'Color'`，bootstrap 素材无任何 enum/alias。用户 2026-12-11 选择「词法层对齐 + 过渡解析」，本卡按此落地：只做词法对齐 + struct 字段链的 `::` 过渡解析，三条语义用例**未实现**（无承载对象），待 TC-0027 存量迁移或后续给自举前端补 enum/alias 时再补。
- **偏离项 2**：迁移提示未发——自举前端无 alias 概念，旧 `.` 写法没有「别名限定」语义可提示；C 前端（TC-0025）已对宿主侧发冻结文案，双前端在这一点上行为不同，但都在「过渡期」口径内（ADR-0017 D4）。
- **偏离项 3**：`bootstrap/stage1.mtm`/`stage2.mtm` 由 `bootstrap.ps1` 从根 `matumc.mtm` 覆盖生成（三份 SHA 同源），未手改。
- **测试**：新增 `tests/bootstrap/stage1_scope_fields.mtm` + 在 `tests/bootstrap/test.ps1` 的 stage1 asmCases 注册一条（只走 stage1.exe，宿主 C 前端按 TC-0025 左静态名字规则会拒绝实例 `p::x`，故未加进 TestCases 主表）。全量 167/167。
- **未提交**：本轮 3 个代码/测试文件 + status.md 升版；本地 ahead 3 笔未推送。
