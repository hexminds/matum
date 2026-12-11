---
card_id: TC-0029
title: T-16 ①a：matum.toml 受限清单解析与 --manifest CLI 入口
level: L2
status: Done
owner: funnyddq
created: 2026-12-11
related_fr: [FR-29]
related_adr: [ADR-0016, ADR-0018]
related_task: [T-16]
---

# TC-0029 T-16 ①a `matum.toml` 清单解析

## 目标

在 C 前端新增自写的受限 TOML 解析器，读入 `matum.toml` 的 `[package]` 最小字段集，经显式
`--manifest <file>` CLI 入口校验后供编译驱动使用。本卡**只解析与校验格式**，不实施依赖获取、
版本求解、Namespace 隔离、锁文件或 Workspace（属后续切片）。

依赖：ADR-0018 已 Accepted（冻结字段集与解析边界）。

## 依据（原文引用）

- FR-29 验收标准：「Package 分发与依赖（清单/锁/版本/Workspace）……每个落地切片另开 ADR/任务卡，
  验收须含：Package 身份隔离同名 Namespace 的正例、循环依赖 `compile_error` 断言、可见性三层用例、
  固定点复验；源码语法沿用 `.mtm` + `function`/`let`」。**本卡只覆盖「Package 分发」的清单读取基础**；
  身份隔离正例 / 循环依赖 / 可见性三层属 T-16 ②/③ 后续切片，固定点复验本卡仍需做。
- ADR-0018 D1：`matum.toml` 顶层 `[package]` 最小字段集 `name`/`id`/`version`/`dependencies`，
  未列字段一律未知字段报错；拒绝数组、多行字符串、日期/时间、浮点、布尔、嵌套表、`[[array of tables]]`。
- ADR-0018 D2：解析器置于 C 前端编译单元，只处理固定文件名；词法只认节标题、`key = value`、
  双引号字符串、`#` 行注释、空白换行；诊断走统一出口 `文件:行[:列]: error:`；
  **自举前端 `matumc.mtm` 不解析清单**（清单不进 `.mtm` 语法，不触 I-12、固定点不受影响）。
- ADR-0018 D4 非目标：Registry/Git 获取、版本求解、Workspace、构建配置/发布信息、稳定 ABI/链接器变更。
- ADR-0016 C5：零第三方依赖，TOML 解析由 C 前端自写（C11 + 平台 API）。

## 变更级别与理由

**L2**：新增编译单元 + CLI 公开契约（`--manifest`）+ 新诊断格式；不改 IR/调用约定/名字改编/链接层，
不碰不变量本身（ADR-0018 已 Accepted 授权格式契约）。自举前端不动，固定点应不变。

## 加载的上下文

- [x] `documents/adr/0018-package-manifest-format-and-parse-boundary.md` D1/D2/D4
- [x] `src/main.c` 的现有 `parse_lib_config()`（最小 JSON 配置解析范式）与 CLI 解析段 `:508`
- [x] `src/utils.h` 诊断出口与 `read_file()` 惯例
- [x] `tests/libpath/test.ps1`（CLI 选项测试范式）
- [x] `documents/process/tdd-policy.md`

## 允许改动的文件（白名单）

- `src/manifest.c`、`src/manifest.h`（新增，自写受限 TOML 解析）
- `src/main.c`（仅 CLI 选项 `--manifest` + 调用解析 + usage 文本）
- `CMakeLists.txt`（仅 `SOURCES` 追加 manifest.c）
- `tests/manifest/`（新增套件：`test.ps1`、`meta.json`、若干 `.toml` 素材）
- `.ai/task-cards/README.md`（本卡状态）
- 受控文档：`documents/plan/status.md`（§2 固定点若变则回填，否则只记 §7）

## 明确禁止

- 不得改 `src/lexer.c`/`parser.c`/`module.c` 或任何 IR/后端文件（本卡不改语言行为）。
- 不得改 `matumc.mtm` 或 `bootstrap/`（自举前端不解析清单，ADR-0018 D2）。
- 不得实现依赖获取、版本求解、锁文件、Workspace、Namespace 隔离（ADR-0018 D4 非目标）。
- 不得引入第三方 TOML 库（C5 / ADR-0002）。
- 不得自动扫描工作目录的 `matum.toml`（用户 2026-12-11 决策：只走显式 `--manifest <file>`）。
- 不得顺手改其它配置解析逻辑（发现无关问题记 `.ai/bug-log.md`）。

## 实现要点

1. `src/manifest.c` 自写解析：逐行扫描，`[package]` 节标题、空白/`#` 注释跳过、`key = value`、
   双引号字符串值；字段白名单严格按 ADR-0018 D1。
2. `dependencies` 为内联表 `{ alias = "spec", ... }`；alias 走与 `name` 相同的标识符规则，
   spec **只当字符串原样保存**，不解析内容（ADR-0018 D1「spec 语法留给依赖解析 ADR」）。
3. 诊断格式 `文件:行: error: ...`（沿用现有 `diag_error` 出口），覆盖：无法读文件、未知字段、
   非法值类型、重复字段、缺必填字段、非法标识符、非法 SemVer 书写。
4. 结构体 `Manifest` 暴露 name/id/version/dependencies 的只读访问；本卡不接入语义阶段，只在 CLI 层校验成功即退出 0。
5. CLI：`--manifest <file>` 与输入 `.mtm` 可共存；只给 `--manifest` 时解析并打印确认（便于测试），
   给两者时解析通过后继续原编译流程。help 文本补一行。

## 测试计划（先于实现填写）

- 新增 `tests/manifest/` 套件：
  - 正例：`run` 型（成功解析并输出规范化的字段值）；含 `dependencies` 内联表。
  - 边界：空依赖表、带 `#` 注释、字段顺序颠倒、多余空白。
  - 错误路径：`compile_error` 型——未知字段、非法值类型（数组/数字/布尔）、重复字段、缺必填、
    非法标识符、非法 SemVer、文件不存在。
- 红阶段命令与预期失败：`.\test.ps1 -Category manifest` → 套件不存在/命令未识别（FAIL）。
- 绿阶段：`manifest` 套件全绿 + 全量 `.\verify.ps1` 与迁移前用例数一致（新增套件会使总数增加，
  记录精确数字）+ 固定点 `C441531D…0494F` 不变。

## 验收

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [x] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数）
- [x] `.\verify.ps1` 通过（有代码改动，不得用 `-DocsOnly`）
- [x] `.\bootstrap.ps1 -NoClean` 固定点一致（预期 `C441531D…0494F` 不变；若变记入卡末与 status.md §2）
- [x] 三道文档门禁全绿
- [x] 受控文档 status.md 已 `--bump`（若记录 §7），本卡只升一轮
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/plan/status.md` §7（记本卡收口；§2 固定点未变，仅回填产物体积与用例数）

## 实际改动 / 偏离项（完成后填写）

**实现**

- `src/manifest.h` / `src/manifest.c`（新增，约 290 行）：逐行扫描的受限 TOML——`[package]` 节标题、`key = value`、双引号字符串、`#` 行注释；字段白名单 `name`/`id`/`version`/`dependencies`；`dependencies` 只接受内联表 `{ alias = "spec" }`，spec 原样保存不解析。校验：标识符（字母开头，字母/数字/`-`/`_`）、`id` 必须 `owner.name` 两段（ADR-0018 D1）、SemVer `MAJOR.MINOR.PATCH[-prerelease]`。诊断统一走 `diag_error`，字段级错误带行号，缺必填字段不带行号（无源位置口径）。
- `src/main.c`：`--manifest <file>` 选项与 usage 文本；只在给 `--manifest` 不给输入文件时解析+打印四行并 exit 0；与 `.mtm` 共存时校验通过后继续原编译流程。
- `CMakeLists.txt`：`SOURCES` 追加 `src/manifest.c`。
- `tests/manifest/`：`meta.json`、`test.ps1`、`empty.mtm`、`with_source.mtm` 与 10 份 `.toml` 素材，共 **15 条**用例。

**偏离项**

1. **红阶段记录不完整**：套件落盘前 `.\test.ps1 -Category manifest` 报 `Category 'manifest' not found`（exit 1）；但用例与实现同批落盘，没有单独保留「用例在、`--manifest` 未接线」的红轮输出。绿阶段结论不受影响，但这张卡不能声称有完整 TDD 红轮证据。
2. **成功路径的断言位置**：共享 runner 的 `run` 型比较的是**产物程序** stdout，而 `--manifest` 单独使用时输出者是编译器本身。故 4 条成功/边界用例（`good`、`with_deps`、`comments`、`empty_deps`）在套件内本地执行编译器并断言 exit 0 + stdout 精确匹配，按 `tests/basics` 的 `token_dump` 先例追加结果行；错误路径仍全部走 runner 的 `compile_error`。没有为这条需求改动共享 runner。
3. **额外用例**（超出卡内初版 9 条的计划）：`dup_deps`、`bad_id`、`array_value`、`empty_deps`、`with_source` 五条，分别覆盖重复 `dependencies`、`id` 缺少 `owner.` 前缀、数组值被拒（ADR-0018 D1 明确拒绝数组）、空内联表、`--manifest` 与源文件共存。均为加强，未削弱任何既有断言。
4. **白名单外的元数据修正**：`documents/adr/0018-...md` 的 frontmatter 由 `status: Proposed` 改为 `Accepted`。该 ADR 正文「状态」段与提交 `bc627f2` 的说明早已写 Accepted，frontmatter 是笔误；`doc_version.py` 只比较 frontmatter 之后的正文，故不触发升版（仍 0.1）。
5. **`--manifest` 与输入文件共存时不打印清单**：按卡内实现要点 5 的原意（打印只为「只给 `--manifest` 时」便于测试），避免污染正常编译的 stdout。

