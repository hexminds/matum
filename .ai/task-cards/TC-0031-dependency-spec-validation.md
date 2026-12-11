---
card_id: TC-0031
title: T-16 ①c：依赖 spec 语法校验与 --check-specs 入口
level: L2
status: Done
owner: funnyddq
created: 2026-12-11
related_fr: [FR-29]
related_adr: [ADR-0016, ADR-0018, ADR-0019]
related_task: [T-16]
---

# TC-0031 T-16 ①c 依赖 spec 语法校验

## 目标

把 ADR-0019 D1 冻结的 `path:` / `registry:` / `git:` 三 scheme 语法变成可判定的解析器，经由
`--manifest <file> --check-specs` 接入清单消费方：逐条解析 `dependencies` 的值，打印归一化结果，
任何一条非法即报错退出 1。

**边界**：只做语法解析与诊断。不获取依赖、不读 Registry、不 clone Git、不复算校验和、不写锁文件
（ADR-0019 D5）。清单读取器（TC-0029）行为不变——`spec` 在 `manifest_parse` 阶段仍是原样字符串，
语法校验是**独立的第二阶段**（ADR-0019 D4 两阶段边界）。

依赖：ADR-0019 已 Accepted（2026-12-11，L2）。

## 依据（原文引用）

- ADR-0019 D1 语法：
  ```
  spec        := "path:" rel-path | "registry:" package-id [ "@" version-req ] | "git:" https-url [ "#" rev ]
  rel-path    := 1*( unreserved / "/" / "." / ".." )   ; 相对路径，允许 .. 段，禁止绝对路径与反斜杠
  package-id  := ident "." ident
  version-req := "*" | semver
  rev         := 7*40HEXDIG
  https-url   := "https://" 1*( unreserved / "/" / "." / "-" / "_" / "~" / "?" / "=" / "&" )  ; 不得含 userinfo
  ```
- ADR-0019 D1 文字约束：scheme 区分大小写；冒号后**不得有空白**；整条 spec 为 ASCII、不含空格、
  `#` 只作 git rev 分隔；`registry:` 省略 `@version-req` 等价于 `*`（显式规则）。
- ADR-0019 D1 末段：`spec` 的语法校验发生在**消费 spec 的实现卡**，ADR-0018 的清单读取器继续把 spec 当字符串保存。
- ADR-0019 D4：与清单不一致时消费方报错；**不得静默改写**。
- ADR-0018 D1：`ident` 与 `package-id`（`owner.name` 两段）、`semver`（精确三段，可带 `-prerelease`）规则同源。
- ADR-0019 D5 非目标：依赖获取、版本求解与范围语义、锁写入、校验和实现、Workspace、自举前端语法。

## 变更级别与理由

**L2**：新增编译单元 + 新 CLI 公开契约（`--check-specs`）+ 新诊断文本；不改 IR/调用约定/链接层，
不动不变量。自举前端零改动，固定点应不变（本卡仍需复验）。

## 加载的上下文

- [x] `documents/adr/0019-dependency-spec-and-lock-format.md` D1/D4/D5
- [x] `documents/adr/0018-package-manifest-format-and-parse-boundary.md` D1/D2
- [x] `src/manifest.c` / `.h`（`parse_deps`、`manifest_valid_ident` / `manifest_valid_package_id` / `manifest_valid_semver`）
- [x] `src/main.c` 的 `--manifest` / `--lock` 接线与参数循环（未知选项 → `unknown option` + exit 1）
- [x] `tests/manifest/test.ps1`、`tests/lockfile/test.ps1`（`compile_error` 走 runner、成功路径本地断言 stdout）
- [x] `documents/process/tdd-policy.md`

## 允许改动的文件（白名单）

- `src/depspec.c`、`src/depspec.h`（新增）
- `src/manifest.c`、`src/manifest.h`（**仅**：`ManifestDep` 增 `line` 字段、`parse_deps` 填行号、
  新增 `manifest_check_dep_specs`；**不得**改变清单解析语义或 `manifest_print` 输出）
- `src/main.c`（仅 `--check-specs` 选项 + 调用 + usage）
- `CMakeLists.txt`（仅 `SOURCES` 追加 `depspec.c`）
- `tests/depspec/`（新增套件：`test.ps1`、`meta.json`、`.toml` 素材）
- `.ai/task-cards/README.md`、`.ai/task-cards/TC-0031-*.md`（本卡）
- 受控文档：`documents/06-low-level-design.md` §7（CLI 加 `--check-specs`）、
  `documents/07-traceability.md`（FR-29 行）、`documents/plan/roadmap.md`（T-16 ① 进度）、
  `documents/plan/status.md`（§1 测量、§3 用例数、§7 记录）

## 明确禁止

- 不得实现依赖获取、版本求解/范围运算符、锁写入、校验和计算或比对（ADR-0019 D5）。
- 不得让 `manifest_parse` 校验 spec；不得改 `--manifest` 单独使用时的输出与退出码（保 TC-0029 的 15 条）。
- 不得改 `matumc.mtm` 或 `bootstrap/`。
- 不得自动发现 `matum.toml`；spec 校验只走显式 `--check-specs`。
- 不得接受 ADR 未列出的 scheme（含 `file:` / `ssh:` / `git://`）或 URL 内嵌凭据。

## 实现要点

1. `DepSpec` 结构：`scheme` 枚举 + 四个可空字符串 `path` / `package_id` / `version_req` / `url` / `rev`。
2. `depspec_parse(spec, alias, path, line, out)`：失败一律走 `diag_error(path, line, 0, ...)`，
   文本统一为 `invalid dependency spec '<spec>' for alias '<alias>': <detail>`；成功返回 1。
3. 前置检查（对整条 spec）：空串、非 ASCII、含空格/制表符 → 各自独立诊断。
4. scheme 判定严格区分大小写；无冒号报 `missing scheme`，冒号前非三型报 `unknown scheme '<s>'`。
5. `path:` —— 字符集 `unreserved ∪ {'/'}`；空段后为空报 `path must not be empty`；首字符 `/` 报
   `path must be relative, not absolute`；`\` 与 `#` 各有专门诊断（先于通用字符诊断，保证可读）。
6. `registry:` —— 首个 `@` 分割；出现第二个 `@` 报 `more than one '@'`；id 走
   `manifest_valid_package_id`；版本段缺省归一化为 `"*"`，否则必须是 `*` 或精确 SemVer。
7. `git:` —— 必须以 `https://` 开头；URL 段字符集 `unreserved ∪ {'/','?','=','&'}`（不含 `@`、`:`、`#`），
   `@` 单独报 `userinfo`；`#` 之后为 rev，必须 7～40 位 hex（大小写均可），rev 原样保留（短 rev 不补齐）。
8. `manifest_check_dep_specs(m, path)`：按清单顺序逐条解析并打印，任一失败则整体返回 0。
9. 规范化输出契约（测试断言用，每条依赖一行，按清单出现顺序）：
   ```
   spec=<alias> scheme=<path|registry|git> target=<...> version=<v|-> rev=<r|->
   ```
   仅 `registry` 的 `version` 非 `-`（缺省 `*` 落字面量）；仅 `git` 的 `rev` 可能非 `-`。
10. CLI：`--check-specs` 必须与 `--manifest <file>` 同时给出，否则报
    `error: --check-specs requires --manifest <file>` 并退出 1；两者齐备且无输入 `.mtm` 时打印后退出 0；
    有输入 `.mtm` 时校验通过后继续编译。

## 测试计划（先于实现填写）

- 新增 `tests/depspec/` 套件，共 23 条：
  - 正例（本地断言编译器 stdout，5 条）：`path:../math`；`registry:acme.json@1.2.3`；
    `registry:acme.json`（省略版本 → `*`）；`git:https://example.com/a.git#3f2a1b9`（短 rev 原样）；
    `multi.toml`（三条混合，验证输出顺序）。
  - 错误路径（`compile_error` 走 runner，17 条）：未知 scheme、缺 scheme、大写 scheme、绝对路径、
    反斜杠盘符路径、path 含 `#`、`path:` 空、registry 单段 id、registry 范围 `^1.2.3`、
    registry 两段版本、registry 两个 `@`、`git:ssh://`、git userinfo、短 rev（3 位）、非 hex rev、
    含空格、空 spec。
  - CLI 契约（本地断言，1 条）：`--check-specs` 缺 `--manifest` → exit≠0 且 stderr 含 `error: --check-specs requires --manifest`。
  - 两阶段边界（`compile_error`，1 条）：`with_deps.toml` 的 `registry:v1` 在 `--manifest` 单独使用时仍成功，
    加 `--check-specs` 才报 `registry id must be of the form owner.name`。
- 红阶段：套件与素材先落盘、实现未写 → `--check-specs` 被当作未知选项，正例断言必然 FAIL（记录失败数）。
- 绿阶段：`depspec` 套件全绿 + 全量 `.\verify.ps1`（记录精确数字）+ 固定点 `C441531D…0494F` 不变。

## 验收

- [x] 红阶段：先写用例并看到失败（`.\\test.ps1 -Category depspec` → **0/24，24 FAIL**，全部为 `unknown option: --check-specs`）
- [x] 绿阶段：`.\\test.ps1` 全绿（**225/225、19 套件、`VERIFY OK`**）
- [x] `.\\verify.ps1` 通过（有代码改动，未用 `-DocsOnly`）
- [x] `.\\bootstrap.ps1 -NoClean` 固定点一致（`C441531D8B2B…80494F` 未变，stage1 = stage2）
- [x] 三道文档门禁全绿（check_docs 0/0、doc_version 0 error/53 份、docs_site 0 error/54 页）
- [x] 受控文档已升版（06 0.16 / 07 0.22 / roadmap 0.24 / status 0.49，各一轮）
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/06-low-level-design.md` §7 CLI 增加 `--check-specs`；§6 诊断样例行补一条 spec 诊断
- [x] `documents/07-traceability.md` FR-29 行（spec 语法校验已实现，获取仍未实现）
- [x] `documents/plan/roadmap.md` T-16 ① 进度
- [x] `documents/plan/status.md` §1 测量 / §3 用例数 / §7 收口记录

## 实际改动 / 偏离项（完成后填写）

**实现**

- `src/depspec.h` / `src/depspec.c`（新增）：
  - `DepScheme` 枚举 + `DepSpec{path, package_id, version_req, url, rev}`，`depspec_parse` 只做语法判定。
  - 前置检查：空串、非 ASCII、含空格/制表符/换行 → 各自独立诊断。
  - scheme 严格区分大小写；无冒号报 `missing scheme`，冒号前非三型报 `unknown scheme '<s>'`。
  - `path:` 字符集 `unreserved ∪ {'/'}`；空 body、绝对路径、反斜杠、`#` 各有专门诊断（专门诊断先于通用字符诊断，否则 `C:\\src\\math` 会先撞 `:`）。
  - `registry:` 首个 `@` 分割，第二个 `@` 单独报错；id 复用 `manifest_valid_package_id`；版本缺省归一化为 `"*"`，否则必须 `*` 或精确 SemVer。
  - `git:` 必须以 `https://` 开头；URL 段字符集 `unreserved ∪ {'/','?','=','&'}`，`@` 报 userinfo；rev 必须 7～40 位 hex，**原样保留**（短 rev 不补齐——补齐只发生在写锁文件时）。
  - `depspec_print` 输出 `spec=<alias> scheme=<s> target=<t> version=<v|-> rev=<r|->`。
- `src/manifest.h` / `src/manifest.c`：`ManifestDep` 增 `int line` 字段（`parse_deps` 填行号）；新增
  `manifest_check_dep_specs`，逐条解析并按清单顺序打印，任一失败返回 0（其余条目继续校验，一次报全）。
  **清单解析语义与 `manifest_print` 输出未变。**
- `src/main.c`：`--check-specs` 开关；缺 `--manifest` 报 `error: --check-specs requires --manifest <file>` 退出 1；
  与 `--manifest` 齐备且无输入时只打印 spec 行（不叠打印清单四字段）后退出 0；有 `.mtm` 时校验通过后继续编译。
- `CMakeLists.txt`：`SOURCES` 追加 `src/depspec.c`。
- `tests/depspec/`：`meta.json`、`test.ps1`、5 个正例素材 + 17 个错误素材，共 **24 条**用例。

**偏离项**

1. **用例数笔误**：卡内测试计划写「共 23 条」，明细逐项相加（5 正例 + 17 错误 + 1 CLI + 1 两阶段）实为 **24**，
   落盘按明细执行，实际 24 条。计划里的数字是算错，不是砍了用例。
2. **新增兜底诊断**（计划未列，属加强）：`path contains invalid character '%c'`、
   `registry spec must not contain '#'`、`git url must not be empty`、`git url contains invalid character '%c'`。
   前两条覆盖 ADR 未显式点名但字符集外的输入，避免落到含糊的通用错误。
3. **部分输出行为**：混有非法 spec 时，合法条目照常打印、非法条目只报 stderr 诊断，整体退出 1。
   这是「一次报全」的代价，不影响测试断言（错误用例的清单里只有一条依赖）。
4. **`--manifest` 输出不变**：`tests/manifest/with_deps.toml` 的 `registry:v1` 是非法 spec，
   不加 `--check-specs` 仍成功（独立用例 `depspec/two_phase_boundary` 证明两阶段边界，ADR-0019 D4）。
