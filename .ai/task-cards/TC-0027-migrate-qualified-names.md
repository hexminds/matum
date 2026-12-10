---
card_id: TC-0027
title: 存量源码迁移 :: 限定名（枚举变体与别名限定），不动 module 名
level: L2
status: Done
owner: funnyddq
created: 2026-12-11
related_fr: [FR-01, FR-29]
related_adr: [ADR-0017]
related_task: [T-16]
---

# TC-0027 存量源码迁移 :: 限定名

## 目标

把全仓存量 `.mtm` 源码中的枚举变体（`Color.RED` → `Color::RED`）与别名限定
（`a.value()` → `a::value()`、`a.Point` → `a::Point`）迁移到 ADR-0017 D1 的目标写法。
语义与产物保持等价——本卡只改源码写法，不改编译器行为、不改测试期望输出。

依赖：TC-0026（自举前端已支持 `::`，固定点已复验）必须先 Done。

## 依据（原文引用）

- ADR-0017 D1：「`m.add` / `m.Point` / `m.Color.RED` 全部迁移为 `::`，即 `m::add` / `m::Point` / `m::Color::RED`」。
- ADR-0017 D1：「枚举变体 | `Color::RED` | 名字（类型名）」；「类型关联项 | `Page::SIZE` | 名字（类型名）」。
- ADR-0017 D2：「本 ADR **不改变** `module` 声明的名称格式与 `import` 的路径/库名语法；现状 `module app.v2_core-test;` 中的 `.` 仍是模块名内部的分段符，不是运算符」。
- ADR-0017 负面后果 2：「现有使用 `m.add` / `m.Color.RED` 的源码与文档示例需要迁移，涉及 `src/lib/`、`matumc.mtm`、测试套件与文档」。

## 变更级别与理由

**L2**：跨 11 个源文件与 27 个含 `import` 的文件，触及系统库 `src/lib/` 与自举前端源码的写法契约；
虽语义等价，但覆盖面广且需全量复验，按 L2 开卡。ADR-0017 已 `Accepted`。

## 加载的上下文

- [x] AGENTS.md
- [x] `documents/adr/0017-namespace-and-member-separators.md` D1/D2/D3
- [x] `src/lib/jsonc.mtm`（`JsonError.*` / `JsonType.*` 枚举变体，91 处命中里的大户）
- [x] `tests/modules/test_namespace_alias.mtm`、`test_namespace_types.mtm`、`tests/datatypes/test_enum*.mtm`
- [x] `matumc.mtm`（核查结果：无 `X.Y` 形式枚举变体命中，预计无需迁移，须逐文件确认）

## 允许改动的文件（白名单）

- `src/lib/*.mtm`（仅枚举变体与别名限定的分隔符）
- `tests/` 下 11 个含枚举变体的 `.mtm` 与 7 个带 `as` 别名导入对应的调用点
- `tests/modules/test_namespace_alias.mtm`、`test_namespace_types.mtm`（别名函数/变量/类型/枚举四类）
- `matumc.mtm`（仅当确认存在 `X.Y` 静态限定时；预期无需改）

## 明确禁止

- 不得改 `module` 声明名中的 `.` 与 `import` 路径中的 `.`（ADR-0017 D2）。
- 不得改对象/指针成员访问 `p.x` / `p.sum()`（ADR-0017 D1，左侧是值）。
- 不得改测试期望输出、诊断文案、IR、代码生成逻辑。
- 不得改 `src/*.c`（编译器行为属 TC-0024/0025）；不得改 `bootstrap/matumc.mtm`。
- 不得顺手做无关重构；发现无关问题记入 `.ai/bug-log.md`。

## 实现要点

1. 迁移判定严格按左侧类型：左侧是类型名/别名 → `::`；左侧是值/实例 → 保持 `.`。
2. `module app.v2_core-test;` 这类模块名含点（16 处）**逐条保留**，不得批量替换。
3. `src/lib/jsonc.mtm` 的 `self.err = JsonError.OK`、`self.fail(JsonError.SYNTAX)`、`v.kind = JsonType.NUMBER_V` 等改 `::`，但 `self.xxx` 的成员点保持。
4. 迁移后全仓扫描枚举变体形式 `X.Y`，预期剩余 0（模块名中的点不计）。
5. 兼容期旧写法用例保留 1～2 条验证迁移提示（属 TC-0025 的诊断契约），本卡不改其期望。

## 测试计划（先于实现填写）

- 修改用例：11 个枚举变体文件 + `test_namespace_alias`/`test_namespace_types` 的限定写法。
- 红阶段命令与预期失败：`.\test.ps1 -Category modules` → 迁移后的 `::` 用例在旧写法残留处 FAIL（断言剩余 `.` 限定为 0）。

## 验收

- [x] 红阶段：静态扫描断言 `[TC-0027 scan] legacy X.Y remaining = 111` → FAIL（expected 0）
- [x] 绿阶段：扫描 remaining = 0 PASS；`.\verify.ps1` 全量 **167/167**（与迁移前一致）
- [x] `.\verify.ps1` 通过（改了 `.mtm` 源码，未用 `-DocsOnly`）
- [x] `.\bootstrap.ps1 -NoClean` 固定点一致：`C441531D…0494F`（与 TC-0026 相同，未改 `matumc.mtm`）；已记入卡末与 status.md §2/§7
- [x] 受控文档 status.md 已 `--bump` 0.43→0.44（单轮 +0.1），门禁 0/0/0
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `documents/plan/status.md` §2（若固定点 SHA 变化）

## 实际改动 / 偏离项（完成后填写）

- **迁移 14 文件 103 行**（卡写「11 个含枚举变体文件」，实际 11 枚举 + 3 别名调用点 = 14，属覆盖完整而非超范围）：
  - `src/lib/jsonc.mtm` 63 处：`JsonError.XXX` → `JsonError::XXX`、`JsonType.XXX` → `JsonType::XXX`。
  - `tests/datatypes/` 4 文件（`test_enum` 5、`test_enum2` 7、`test_enum_to_number` 4、`test_enum_simple` 1、`test_enum_bad_arith` 1）；`tests/basics/test_literal_contexts` 4；`tests/limits/test_many_symbols` 1（`E.V4999`）。
  - `tests/modules/ns_type_a`/`ns_type_b` 各 1（`Color.BLUE`/`Color.RED`）；`test_namespace_types` 10（含两级 `a.Color.RED` → `a::Color::RED`）；`test_namespace_alias` 5；`test_namespace_private` 1；`test_struct_by_value_module` 4（`lib.Pair`/`lib.make_pair`/`lib.pair_sum`）。
- **未动**：实例成员点（`self.err`、`v.kind`、`p.a`、`q.a` 等）全部保留；`module`/`import` 行的 `.` 保留；TC-0025 专项用例（`test_scope_alias`/`test_scope_types`/`test_scope_enum`/`test_legacy_dot_hint`）保持旧/新对照覆盖，不改。
- **未改 `matumc.mtm`**：扫描确认无 `X.Y` 静态限定命中（卡预期如此），固定点 `C441531D…0494F` 不变。
- **验证**：红扫描 111 → 绿扫描 0；`.\verify.ps1` **167/167 `VERIFY OK`**（与迁移前用例数一致，符合卡「不改测试期望输出」）、门禁 0/0/0。`test_namespace_private` 的 compile_error 期望 `symbol 'a.hidden' is private` 仍匹配——迁移到 `a::hidden()` 后内部归一名仍是 `a.hidden`（TC-0025 归一在 parser 层完成），诊断文本未变。
- **行尾修正**：迁移脚本初次用 `write_text` 在 Windows 把 14 文件 LF 误写成 CRLF；发现后用二进制写（`open(...,'wb')`）归一化回 LF，diff 复验为纯 103 行 `+`/`−`，无整文件行尾变更。
- **未提交**：本轮 14 个 `.mtm` + status.md 升版；本地 ahead 4 笔未推送。
- 下一步：TC-0028 兼容退出（旧 `m.name` 由提示升为 error，关闭 ADR-0016 D1.3）。
