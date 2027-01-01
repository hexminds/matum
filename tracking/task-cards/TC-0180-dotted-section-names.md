---
card_id: TC-0180
title: 放宽 #[section] 内部点号节名限制（对齐 Tatum ADR-0274 / TC-454，双前端）
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-20, FR-24, FR-30]
related_adr: [ADR-0053]
related_task: [T-22]
---

# TC-0180 放宽 `#[section]` 内部点号节名限制（双前端）

> **授权与来源**：2026-12-27 消费 Tatum 回执 `.ai/inbox/2026-12-27-tatum-dotted-section-names-reply.md`
> （Tatum 已落地 `ADR-0274` / `TC-454`），用户明确指令「另开任务卡放宽 ADR-0053 决策 2 的内部点号限制，
> 更新 `tests/abi/test.py` 的 `err/section_dotted` 并补双前端正例回归」。

## 目标

将 `#[section("NAME")]` 的合法节名形状从单段 `^\.?[A-Za-z_][A-Za-z0-9_]*$` 放宽为与 Tatum `ADR-0274`
对齐的多段形态 `^\.?[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z0-9_]+)*$`（仍保留 1–127 字节上限与 6 个默认节名
禁令，仍拒绝连续点号 `..` 与尾随点号 `.`），C11 与 L2 自举前端同步更新，补充双前端正例与非法点号负例。

## 依据

- `docs/adr/0053-abi-boundary-and-section-control.md` 决策 2、决策 9、复审触发条件：「Tatum 支持节名内部点号后（放宽决策 2 校验并补用例）」。
- Tatum 回执 `.ai/inbox/2026-12-27-tatum-dotted-section-names-reply.md`（`ADR-0274` / `TC-454`）：
  `--syntax=tatum` 与 `--syntax=masm` 现支持 `^\.?[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z0-9_]+)*$`（≤255 字节，禁 `..` 与尾随 `.`，不支持引号）。

## 变更级别与理由

**L2**：修改语言层 `#[section]` 公开名称契约并修订 `ADR-0053` 决策 2，跨 `src/parser.c` 与
`compiler/src/parser.mtm` 双前端，须更新 LLD 与追踪矩阵并过 `verify.py --bootstrap`。

## 允许改动的文件（白名单）

- `src/parser.c`
- `compiler/src/parser.mtm`
- `tests/abi/test.py`
- `docs/adr/0053-abi-boundary-and-section-control.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/plan/status.md`（各 +0.1）
- `.ai/task-cards/TC-0180-dotted-section-names.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、删除已消费来单 `.ai/inbox/2026-12-27-tatum-dotted-section-names-reply.md`、`docs/site/`

## 明确禁止

- 不改 `#[export_name]` 规则、不改 `extern "<abi>"`（已于 TC-0178/TC-0179 闭环）。
- 不改 Tatum 仓库文件。
- 不弱化既有测试断言；不使用新特性的既有程序 `.asm` 产物逐字节不变。
- 未获授权不执行 `git commit` / `git push`。

## 设计方案（五要素）

1. **改动点与文件**：
   - `src/parser.c`（`validate_section_name`）：将内部 `.` 分支从直接报错改为分段校验——遇 `.` 时要求后一字节存在（非尾随 `.`）且不为 `.`（非 `..`），后续段允许 `[A-Za-z0-9_]+`（含数字起头如 `.rodata.str1.1`，与 Tatum `ADR-0274` 一致）；非法字符、连续点号或尾随点号统一报 `invalid section name '%s'`。
   - `compiler/src/parser.mtm`（`validate_section_name_span`）：同构分段校验，非法形态统一报 `invalid section name`。
   - `tests/abi/test.py`：用 `err/section_double_dot`（`.text..boot`）和 `err/section_trailing_dot`（`.text.`）替代原 `err/section_dotted`；新增 4 条双前端正例回归：`section/dotted_code`（`.text.boot`）、`section/dotted_data_init`（`.data.ro_after_init`，>8 字节 COFF 长名）、`section/dotted_bss`（`.bss.stack`）、`section/dotted_num_segment`（`.rodata.str1.1`）。
   - 文档同步：`ADR-0053`（+0.1）、`LLD` §6（+0.1）、`07-traceability.md`（+0.1）、`status.md`（+0.1）。
2. **技术取向**：两前端使用完全一致的 O(n) 单趟字符校验状态机，不引入正则库依赖，保持 127 字节上限与默认节名黑名单不变。
3. **兼容性与影响面**：所有既有合法单段节名（`.boot_text` 等）继续合法且发射文本零变化；仅原先报 `internal dots` 的合法分层节名转为通过。
4. **被否决方案与理由**：直接删除 Matum 侧点号校验、把非法形态推给 Tatum 报 `AS295`——会丢失 Matum 源文件行列诊断且破坏两前端一致诊断契约（I-03 / ADR-0053 理由 3）。
5. **验证方式与期望值来源**：红阶段先更新 `tests/abi/test.py` 并在 C11/L2 上确认新增/修改的 6 条用例失败（C11 42/48、L2 42/48）；绿阶段双前端 `tests/abi` 48/48 PASS、L2 12 模块固定点一致、`python tools/verify.py --bootstrap` 全绿。

## 验收

- [x] 红阶段：`tests/abi` 新增/修改的 6 条用例在修改前失败（C11 42/48、L2 42/48）
- [x] 绿阶段：`python tools/test.py -c abi` C11 与 L2 均 48/48 PASS
- [x] `python tools/verify.py --bootstrap` 全绿（C11 802/802 PASS Wall 71.6s，L2 12 模块固定点一致 SHA-256 `E92B248071CC834EA37D213E6FFA372AD7B1E5579A78845D16D7E0D9CBCB4060`，L2 全量 610/610 PASS Wall 73.5s）
- [x] 受控文档（ADR-0053、LLD、追踪矩阵、status.md）各升版 +0.1
- [x] 删除已消费来单 `.ai/inbox/2026-12-27-tatum-dotted-section-names-reply.md`
- [x] `gen_ai_index.py`、`gen_docs_site.py`、会话交接记录（`SESSION-20261227-08.md`）更新完成

## 实际改动 / 偏离项（完成后填写）

- `src/parser.c`（`validate_section_name`）、`compiler/src/parser.mtm`（`validate_section_name_span`）：将 `#[section]` 合法形态放宽为 `^\.?[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z0-9_]+)*$`（1–127 字节，禁 6 默认节名、`..` 与尾随 `.`）。
- `tests/abi/test.py`：替换 `err/section_dotted` 为 `err/section_double_dot` / `err/section_trailing_dot`，新增 `section/dotted_code` / `section/dotted_data_init` / `section/dotted_bss` / `section/dotted_num_segment`（总计 48 条）。
- 文档同步与升版：`docs/adr/0053-abi-boundary-and-section-control.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/plan/status.md`（均 `+0.1`），删除已消费来单 `.ai/inbox/2026-12-27-tatum-dotted-section-names-reply.md`。
- 无白名单偏离。
