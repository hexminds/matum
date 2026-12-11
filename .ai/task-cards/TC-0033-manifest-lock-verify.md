---
card_id: TC-0033
title: T-16 ①e：清单与锁文件一致性校验与 --verify-lock 入口
level: L2
status: Done
owner: funnyddq
created: 2026-12-11
related_fr: [FR-29]
related_adr: [ADR-0016, ADR-0018, ADR-0019]
related_task: [T-16]
---

# TC-0033 T-16 ①e 清单/锁一致性校验

## 目标

把已落地的四个只读零件（清单、锁、spec、摘要）里前三件串成一条可判定的链：
读 `matum.toml` + `matum.lock`，逐条比对**条目集合、版本匹配、source 形态**，
经 `--manifest <file> --verify-lock <lock>` 报告结果。

**边界**：只做一致性判定。不获取依赖、不做版本范围求解（只有 `*` 与精确相等）、
不计算/比对校验和、不写锁文件（ADR-0019 D5）。**这是 T-16 ① 的收口切片**：
做完后 ① 的只读部分闭环，剩下的获取与求解各自需要新 ADR。

依赖：ADR-0019 D4 已授权「锁文件与清单不一致时消费方必须报错」；D1 的三 scheme 与 D3 的 source 取值域已冻结。

## 依据（原文引用）

- ADR-0019 D4：「锁文件与清单不一致（缺条目、多条目、版本不满足、`source` 不匹配）时，消费方必须报错
  并提示重新解析；**不得静默改写锁文件**。」——本卡即该「消费方」。
- ADR-0019 D1：`registry:` 省略 `@version-req` 等价于 `*`；`path:` 的 rel-path 与 `git:` 的 url+rev 形态。
- ADR-0019 D3：`source` 三型 `local:<rel-path>` / `registry:<package-id>` / `git:<https-url>#<40 hex>`，
  与 D1 一一对应。
- ADR-0019 D2：锁条目 `name` 是 Package 正式 ID，**别名只在清单内有效**——所以匹配键不能用别名。
- ADR-0019 D5 非目标：依赖获取、版本范围语义、锁写入、校验和实现。

## 变更级别与理由

**L2**：新增编译单元 + 新 CLI 公开契约（`--verify-lock`）+ 新诊断；不改 IR/调用约定/链接层，
不动不变量。自举前端零改动，固定点应不变（本卡仍需复验）。

## 加载的上下文

- [x] `documents/adr/0019-dependency-spec-and-lock-format.md` D1～D5
- [x] `src/manifest.h`（`Manifest` / `ManifestDep{alias, spec, line}`）、`src/lockfile.h`（`LockPackage`）
- [x] `src/depspec.h`（`DepSpec{scheme, path, package_id, version_req, url, rev}`）
- [x] `src/lockfile.c` 的块解析（`block_line` 已在作用域内，可直接落到结构体）
- [x] `src/main.c` 的参数循环与 `--manifest` / `--check-specs` / `--lock` / `--checksum` 接线

## 允许改动的文件（白名单）

- `src/depverify.c`、`src/depverify.h`（新增）
- `src/lockfile.h`、`src/lockfile.c`（**仅**：`LockPackage` 增 `int line` 字段并在建块时填值；解析语义与
  `lockfile_print` 输出不变）
- `src/main.c`（仅 `--verify-lock` 选项 + 调用 + usage）
- `CMakeLists.txt`（仅 `SOURCES` 追加 `depverify.c`）
- `tests/depverify/`（新增套件：`test.ps1`、`meta.json`、`.toml` + `.lock` 素材）
- `.ai/task-cards/README.md`、`.ai/task-cards/TC-0033-*.md`（本卡）
- 受控文档：`documents/06-low-level-design.md` §7（CLI 加 `--verify-lock`）、
  `documents/07-traceability.md`（FR-29 行）、`documents/plan/roadmap.md`（T-16 ① 收口）、
  `documents/plan/status.md`（§1 测量、§3 用例数、§7 记录）

## 明确禁止

- 不得实现依赖获取、版本范围（`^`/`~`/`>=`）、校验和比对、锁写入或自动改写（ADR-0019 D5 / D4）。
- 不得改清单/锁/spec/摘要的解析行为与既有用例断言。
- 不得改 `matumc.mtm` 或 `bootstrap/`。
- 不得用别名做匹配键（D2：别名只在清单内有效）；也不得为此去读目标包的 `matum.toml`（那已属获取面）。

## 实现要点

1. **匹配键 = 归一化 source 串**，不用别名、不用包 ID（`path:` 依赖在清单里根本没有 ID）：
   - `path:X` → `local:X`
   - `registry:id[@req]` → `registry:id`（丢弃版本约束）
   - `git:url[#rev]` → `git:url`（丢弃 rev）
   锁侧对 `git:...#<hex>` 同样截掉 `#` 之后。
2. 逐条清单依赖：解析 spec（复用 `depspec_parse`，非法 spec 直接报错返回 0）→ 求 source 键 →
   在锁里找同键条目：
   - 0 条 → `<manifest>:<line>: error: dependency '<alias>' has no entry in the lock file (source '<s>')`
   - >1 条 → `<lock>:<line>: error: two lock entries share source '<s>'`
   - registry 且 `version_req != "*"` 且 `!= pkg.version` →
     `<manifest>:<line>: error: dependency '<alias>' requires version '<req>' but the lock pins '<ver>'`
3. 全部清单依赖处理完，再扫锁：未被任何依赖命中的条目 →
   `<lock>:<line>: error: lock entry '<source>' is not required by the manifest`。
4. 成功时每条依赖打印一行，最后打印汇总：
   ```
   dep=<alias> source=<s> version=<v|->
   verified=<n>
   ```
   `version` 只在 registry 依赖上取值（取锁里的版本），path/git 打 `-`。
5. CLI：`--verify-lock <lock>` 必须与 `--manifest <file>` 同时给出，否则
   `error: --verify-lock requires --manifest <file>` 退出 1；两者齐备且无输入 `.mtm` 时打印后退出 0/1；
   有输入 `.mtm` 时校验通过后继续编译。
6. 执行顺序放在 `--check-specs` 之后（先确认 spec 合法，再比对锁）：`--manifest` → `--check-specs` → `--verify-lock`。

## 测试计划（先于实现填写）

新增 `tests/depverify/` 套件，共 9 条：

- 正例（本地断言编译器 stdout）：
  1. `ok`：`path:../math` + `registry:acme.json@1.2.3`，锁两条匹配 → `verified=2`
  2. `star`：`registry:acme.json`（省略版本）匹配锁里任意版本
  3. `git_ok`：清单 `git:https://example.com/a.git#3f2a1b9`（短 rev）对锁里 40 位 rev → 通过（rev 不比对）
- 错误路径（`compile_error` 走 runner）：
  4. `missing_entry`：清单两条、锁一条 → `has no entry in the lock file`
  5. `extra_entry`：锁多一条 → `is not required by the manifest`
  6. `version_mismatch`：精确版本不匹配 → `requires version '1.2.3' but the lock pins '1.2.4'`
  7. `dup_source`：锁里两条同 source、不同 name → `two lock entries share source`
  8. `bad_spec`：清单 spec 非法（`registry:v1`）→ 走 spec 诊断，证明先校验语法再比对
- CLI 契约（本地断言）：
  9. `--verify-lock` 缺 `--manifest` → exit≠0 且含 `error: --verify-lock requires --manifest`
- 红阶段：套件与素材先落盘、实现未写 → `--verify-lock` 被当未知选项，全部 FAIL。
- 绿阶段：`depverify` 套件全绿 + 全量 `.\verify.ps1` + 固定点 `C441531D…0494F` 不变。

## 验收

- [x] 红阶段：先写用例并看到失败（`.\\test.ps1 -Category depverify` → **0/9，9 FAIL**，全部为 `unknown option: --verify-lock`）
- [x] 绿阶段：`.\\test.ps1` 全绿（**240/240、21 套件、`VERIFY OK`**）
- [x] `.\\verify.ps1` 通过（有代码改动，未用 `-DocsOnly`）
- [x] `.\\bootstrap.ps1 -NoClean` 固定点一致（`C441531D8B2B…80494F` 未变，stage1 = stage2）
- [x] 三道文档门禁全绿（check_docs 0/0、doc_version 0 error/53 份、docs_site 0 error/54 页）
- [x] 受控文档已升版（06 0.18 / 07 0.24 / roadmap 0.26 / status 0.51，各一轮）
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/06-low-level-design.md` §7 CLI 增加 `--verify-lock <lock>`
- [x] `documents/07-traceability.md` FR-29 行（一致性校验已实现，T-16 ① 只读闭环）
- [x] `documents/plan/roadmap.md` T-16 ① 标为只读部分闭环
- [x] `documents/plan/status.md` §1 测量 / §3 用例数 / §7 收口记录

## 实际改动 / 偏离项（完成后填写）

**实现**

- `src/depverify.h` / `src/depverify.c`（新增）：
  - `spec_source_key`：`path:X`→`local:X`、`registry:id`→`registry:id`（丢版本约束）、`git:url`→`git:url`（丢 rev）。
  - `lock_source_key`：只对 `git:` 截掉 `#<rev>`，其余原样。
  - 逐条清单依赖：spec 解析（复用 `depspec_parse`）→ 求键 → 在锁里数命中；0 条报缺条目，>1 条报同 source 歧义，
    1 条时对 registry 的精确版本做等值比对（`*` 放行）。
  - 清单处理完再扫锁：未命中的条目报「not required by the manifest」。
  - 成功打印 `dep=<alias> source=<s> version=<v|->` 与末尾 `verified=<n>`。
- `src/lockfile.h` / `src/lockfile.c`：`LockPackage` 增 `int line`，建块时取 `line_no`；解析语义与 `lockfile_print` 不变。
- `src/main.c`：`--verify-lock` 选项与 usage 两行；缺 `--manifest` 报
  `error: --verify-lock requires --manifest <file>` 退出 1；执行顺序 `--manifest` → `--check-specs` → `--verify-lock`；
  两者齐备且无输入时不叠打印清单四字段。
- `CMakeLists.txt`：`SOURCES` 追加 `depverify.c`。
- `tests/depverify/`：`meta.json`、`test.ps1`、8 组清单+锁素材，共 **9 条**用例。

**偏离项**

1. **匹配键选择**：用归一化 source 串而非包 ID。理由是 D2 明确「别名只在清单内有效」，而 `path:` 依赖在清单里
   根本没有包 ID（要拿 ID 就得读目标目录的 `matum.toml`，那已属获取面）。代价是「两条依赖指向同一路径」
   会被判为同 source 歧义——这正是 `dup_source` 用例要证明的行为。
2. **spec 非法时跳过锁扫描**：否则 `bad_spec` 会同时报「spec 非法」与「锁条目多余」两条，后者是误导。
   卡内「先校验语法再比对」的口径据此落地。
3. **`--check-specs` 与 `--verify-lock` 未做互斥**：同时给会依次打印 spec 行与 dep 行。两者语义不冲突，
   未加限制以免多一条无谓的 CLI 规则。
4. **`dup_source` 定位到第二条**：报错行号取**第二个**匹配项的块起始行，指向「重复」而非「首次出现」。
