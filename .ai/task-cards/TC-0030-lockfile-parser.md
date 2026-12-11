---
card_id: TC-0030
title: T-16 ①b：matum.lock v1 解析与 --lock CLI 入口
level: L2
status: Done
owner: funnyddq
created: 2026-12-11
related_fr: [FR-29]
related_adr: [ADR-0016, ADR-0018, ADR-0019]
related_task: [T-16]
---

# TC-0030 T-16 ①b `matum.lock` 解析

## 目标

在 C 前端新增 `matum.lock` 的只读解析器：校验锁格式 `version = 1`、`[[package]]` 四字段、
键顺序、条目排序、重复条目、`source` 三型与 `checksum` 摘要格式，经显式 `--lock <file>` 入口暴露。
**只读不写**：不获取依赖、不解析版本约束、不计算/比对校验和、不生成或更新锁文件（ADR-0019 D5）。

依赖：ADR-0019 已 Accepted（2026-12-11，L2）。

## 依据（原文引用）

- ADR-0019 D2：首行且仅一处 `version = 1`；`[[package]]` 四字段全部必填、键顺序固定
  `name`/`version`/`source`/`checksum`；按 `(name, version)` 字节序升序；块间恰好一个空行；不接受注释；
  同一 `(name, version)` 不得重复。
- ADR-0019 D3：`source` 取值域 `local:<rel-path>` / `registry:<package-id>` /
  `git:<https-url>#<40 hex>`；`checksum` 为 `"sha256:" + 64 位小写 hex`。
- ADR-0019 D4：锁文件用**独立解析器**，不复用 `matum.toml` 解析器；与清单不一致时消费方报错，
  不得静默改写。
- ADR-0018 D1：`package-id` 为 `owner.name` 两段；`version` 为精确 SemVer（可带 `-prerelease`）。
- ADR-0019 D5 非目标：依赖获取、版本求解、锁写入、校验和实现、Workspace、自举前端语法。

## 变更级别与理由

**L2**：新增编译单元 + CLI 公开契约（`--lock`）+ 新诊断；不改 IR/调用约定/链接层，不动不变量。
自举前端零改动，固定点应不变（本卡仍需复验）。

## 加载的上下文

- [x] `documents/adr/0019-dependency-spec-and-lock-format.md` D1/D2/D3/D4/D5
- [x] `documents/adr/0018-package-manifest-format-and-parse-boundary.md` D1～D3
- [x] `src/manifest.c`（逐行扫描、字段行号、`valid_ident` / `valid_package_id` / `valid_semver`）
- [x] `src/main.c` 的 `--manifest` 接线（TC-0029）
- [x] `tests/manifest/test.ps1`（`compile_error` 走 runner、成功路径本地断言 stdout 的范式）
- [x] `documents/process/tdd-policy.md`

## 允许改动的文件（白名单）

- `src/lockfile.c`、`src/lockfile.h`（新增）
- `src/manifest.c`、`src/manifest.h`（**仅**把 `valid_ident` / `valid_package_id` / `valid_semver`
  改成可复用导出，行为不变；不得改清单解析语义）
- `src/main.c`（仅 `--lock` 选项 + 调用 + usage）
- `CMakeLists.txt`（仅 `SOURCES` 追加 `lockfile.c`）
- `tests/lockfile/`（新增套件：`test.ps1`、`meta.json`、`.lock` 素材）
- `.ai/task-cards/README.md`（本卡状态）
- 受控文档：`documents/06-low-level-design.md` §7（CLI 加 `--lock`）、`documents/plan/status.md`
  （§3 用例数、§7 记录、§2 固定点若变则回填）、`documents/07-traceability.md`（FR-29 行）

## 明确禁止

- 不得实现依赖获取、版本求解、锁文件写入/更新、校验和计算或比对（ADR-0019 D5）。
- 不得复用 `matum.toml` 解析器（ADR-0019 D4）；不得接受 `[package]` 段或注释。
- 不得改 `matumc.mtm` 或 `bootstrap/`。
- 不得自动发现锁文件；只走显式 `--lock <file>`。
- 不得改清单解析行为与既有 `manifest` 用例断言。

## 实现要点

1. `src/lockfile.c` 逐行扫描：首个非空行必须 `version = 1`；其后 `[[package]]` 块，块间允许一个空行；
   其它任何行（含 `#` 注释）报错。
2. 块内按固定顺序解析四键，全部必填；未知键、重复键、乱序、缺键均报错并带行号。
3. 校验：`name` 走 package-id 规则；`version` 走精确 SemVer；`source` 按 D3 三型；
   `checksum` 必须 `sha256:` + 64 位小写 hex。
4. 排序：条目必须按 `(name, version)` 字节序**严格升序**；相等即重复条目错误，逆序即排序错误。
5. `lockfile_print` 规范输出（测试契约）：
   ```
   version=1
   package=<name> <version> <source> <checksum>
   ```
   每个包一行，保持锁文件中的顺序。
6. CLI：`--lock <file>` 单独使用时解析并打印、退出 0；与输入 `.mtm` 共存时校验通过后继续编译。
7. 内存：`LockPackage` 动态数组用 `grow_array(array, &cap, needed, sizeof(...))`，容量独立于元素数；
   解析失败释放已分配字段并返回 0。

## 测试计划（先于实现填写）

- 新增 `tests/lockfile/` 套件：
  - 正例（本地断言编译器 stdout）：单包 registry 锁、含 `local` 与 `git` 两包且名称升序、
    只有 `version = 1` 的空锁。
  - 错误路径（`compile_error` 走 runner）：缺 `version`、`version = 2`、块内乱序/缺字段/未知字段、
    重复 `(name, version)`、名称逆序、`checksum` 大写/短 hex、`source` 带版本约束的 registry、
    `git` 短 rev、出现注释行。
- 红阶段：套件不存在 → `.\test.ps1 -Category lockfile` 报 `Category 'lockfile' not found`（exit 1）。
- 绿阶段：`lockfile` 套件全绿 + 全量 `.\verify.ps1`（记录精确数字）+ 固定点 `C441531D…0494F` 不变。

## 验收

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [x] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数）
- [x] `.\verify.ps1` 通过（有代码改动，不得用 `-DocsOnly`）
- [x] `.\bootstrap.ps1 -NoClean` 固定点一致（预期 `C441531D…0494F` 不变）
- [x] 三道文档门禁全绿
- [x] 受控文档已升版（06 / status / traceability 各一轮）
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/06-low-level-design.md` §7 CLI 增加 `--lock <file>`
- [x] `documents/plan/status.md` §3（用例数）与 §7（收口记录）
- [x] `documents/07-traceability.md` FR-29 行（锁解析已实现，独立于依赖获取）

## 实际改动 / 偏离项（完成后填写）

**实现**

- `src/lockfile.h` / `src/lockfile.c`（新增）：逐行解析 `matum.lock` v1。
  - `version = 1` 必须是首个非空行，且仅一处；`version = 2` 报 `unsupported lock format version`。
  - `[[package]]` 块四字段固定顺序；未知键、重复键、乱序、缺字段分别报错，缺字段定位到块起始行。
  - 块与块之间必须恰好一个空行；`#` 注释直接拒绝。
  - `source` 三型校验：`local:` 相对路径（非绝对、无反斜杠/盘符/空段）、`registry:` 两段 ID（不得带 `@`）、
    `git:` 仅 `https://` + 完整 40 位 hex rev。
  - `checksum` 必须 `sha256:` + 64 位小写 hex。
  - 条目按 `(name, version)` 字节序严格升序；相等报 `duplicate package`，逆序报 `packages must be sorted`。
- `src/manifest.c` / `.h`：把 `valid_ident` / `valid_package_id` / `valid_semver` 改为导出
  `manifest_valid_*`，行为与调用点不变（ADR-0018 D1 规则复用，避免第二份实现漂移）。
- `src/main.c`：`--lock <file>` 选项与 usage 两行；只给 `--lock` 时打印 `version=1` 与每包一行后退出 0，
  与 `.mtm` 共存时校验后继续编译。
- `CMakeLists.txt`：`SOURCES` 追加 `src/lockfile.c`。
- `tests/lockfile/`：`meta.json`、`test.ps1`、3 个正例素材与 12 个错误素材，共 **17 条**用例。

**偏离项**

1. **红阶段记录不完整**：套件落盘前只有 `Category 'lockfile' not found`（exit 1）。首次带着实现跑出
   `7/17`（10 FAIL），根因是 `parse_quoted` 收到的是 `=` 而非 `=` 之后的位置，属实现内 bug；修复后 17/17。
   这不是 TDD 红轮证据，本卡不声称有完整红轮。
2. **额外用例**：`no_blank`（缺空行）、`missing_file`、`with_source` 三条超出计划列入的 12 条，
   分别覆盖空行规则、读文件失败与 CLI 共存；均为加强。
3. **白名单外的文档同步**：`documents/plan/roadmap.md` 0.22→0.23（T-16 ① 状态与 ADR-0019 引用），
   不在卡内白名单，但不更新会留下「锁解析待开卡」的过期描述（红线 10）。
4. **跨卡文档补漏**：`documents/06-low-level-design.md` §7 的 CLI 块在 TC-0029 时漏了 `--manifest`，
   本卡同一次升版（0.14→0.15）一并补上 `--manifest` 与 `--lock` 两行。
5. **空行规则从严**：ADR-0019 D2 写「块间恰好一个空行」，解析器按字面执行（零个或多个都报错），
   正例素材与未来写锁工具必须遵守；这是契约选择，不是实现疏漏。

