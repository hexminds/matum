---
card_id: TC-0034
title: T-16 ①f：path: 依赖获取编排与 --fetch 入口
level: L2
status: Done
owner: funnyddq
created: 2026-12-11
related_fr: [FR-29]
related_adr: [ADR-0016, ADR-0018, ADR-0019, ADR-0020]
related_task: [T-16]
---

# TC-0034 T-16 ①f `path:` 获取编排与 `--fetch`

## 目标

把 T-16 ① 从「只读」推进到「能取」的第一步：读清单，对每条依赖解析 spec，
**`path:` 分支**按 ADR-0020 D1 原地引用（不复制）解析出目录，按 ADR-0019 D3 复算源树摘要，
按 ADR-0020 D3 与锁比对，逐条输出结果。入口 `--fetch`。

**边界（本卡不做）**：
- `registry:` / `git:` 一律显式报「未实现」，不做任何网络或外部进程调用；
- **不建 `.matum/deps/` 缓存目录**，不写 `SOURCE`，不做 `tmp-<pid>` → `rename`；
- 不写锁、不做版本求解、不递归依赖树（ADR-0020 D7）。

## 依据（原文引用）

- **ADR-0020 D1**：`path:<rel>` 相对**清单文件所在目录**解析为绝对路径，源码位置原地（用户工作树），**不复制**。
  理由：path 依赖的用途是本地协同开发，复制会让「改完还得同步」变成每次编译的陷阱。
- **ADR-0020 D3**：取到源码后 ① 复算源树摘要（ADR-0019 D3 口径）② 与锁比对，不等报
  `checksum mismatch for '<source>': expected '<a>', got '<b>'` ③ 无锁条目时打印
  `fetched=<alias> source=<s> version=<v> checksum=<sha256:...>`，**不写锁**。
- **ADR-0020 D6**：`--fetch` 须配 `--manifest`，可选 `--lock`；只有 `--fetch` 时取完即退出（成功 0 / 任一失败 1）；
  与输入 `.mtm` 共存时先获取再编译；顺序 `manifest → check-specs → verify-lock → fetch`。
- **ADR-0019 D3**：摘要口径（`<rel>\0<size>\0<content-sha256>\n` 按路径字节序拼接再求一次 SHA-256），
  已是 `checksum_tree` 的契约，本卡直接复用，不重新实现。
- **ADR-0019 D2**：`source` 三型里 `local:<rel-path>` 与 `path:` 一一对应，锁侧原形存储。

## 为什么本卡不先搭缓存骨架

ADR-0020「后果」段的实现顺序建议写的是「①`path:` + 缓存骨架 → ②`git:` → ③registry」。本卡把 ① 拆成两半：

- `path:` **不复制**（D1），缓存目录、`<key>`、`SOURCE`、`tmp→rename` 在 path 分支上**没有任何落点**。
  硬塞进来就是一段没有测试路径的死代码，违反「不写无法验证的实现」。
- `registry:` 本地镜像是**全离线可测**的（测试自己摆一棵目录树），且是第一个真正写 `<key>/` 的分支。
  缓存骨架放那里，每个函数都有用例压着。

所以：**TC-0034 = path 分支 + 编排骨架；TC-0035 = registry 本地镜像 + 缓存骨架；TC-0036 = git**。
顺序变了，理由如上，记入本卡偏离项 1。

## 变更级别与理由

**L2**：新增编译单元 + 新 CLI 公开契约（`--fetch`）+ 新诊断；跨模块读 `manifest` / `lockfile` / `depspec` /
`checksum`。不改 IR/调用约定/链接层，不动不变量。自举前端零改动（不读清单、不 fetch），固定点应不变（仍需复验）。

## 加载的上下文

- [x] `documents/adr/0020-dependency-fetch-boundary-and-cache.md` D1/D3/D6/D7
- [x] `src/manifest.h`（`Manifest{deps,dep_count,dir?}`、`ManifestDep{alias,spec,line}`）
- [x] `src/lockfile.h`（`LockFile`、`LockPackage{name,version,source,checksum,line}`）
- [x] `src/depspec.h`（`DepSpec`、`depspec_parse`、`depspec_print`）
- [x] `src/checksum.h`（`checksum_tree`）、`src/checksum.c` 的存在性/目录判定分支
- [x] `src/main.c` 参数循环与 `--manifest` / `--check-specs` / `--verify-lock` / `--lock` / `--checksum` 接线
- [x] `tests/depspec/test.ps1` 的「本地断言 stdout」写法（runner 的 `run` 型断言的是产物程序输出）

## 允许改动的文件（白名单）

- `src/fetch.c`、`src/fetch.h`（新增）
- `src/checksum.h`、`src/checksum.c`（**仅**新增 `int checksum_is_dir(const char *path)`：
  把 `checksum_tree` 里已有的「存在且是目录」平台分支抽成函数，`checksum_tree` 改为调用它；摘要口径与诊断文案不变）
- `src/depspec.h`、`src/depspec.c`（**仅**把 `depverify.c` 里的 `spec_source_key` 提为
  `int depspec_source_key(const DepSpec *s, char *out, size_t cap)` 并导出；行为一字不改，
  `depverify.c` 改调它，TC-0033 的 9 条用例是这次重构的守卫）
- `src/depverify.c`（仅删掉本地静态副本、改调导出函数）
- `src/main.c`（仅 `--fetch` 选项 + 调用 + usage）
- `CMakeLists.txt`（仅 `SOURCES` 追加 `fetch.c`）
- `tests/fetch/`（新增套件：`test.ps1`、`meta.json`、`.toml` + `.lock` 素材）
- `.ai/task-cards/README.md`、`.ai/task-cards/TC-0034-*.md`（本卡）
- 受控文档：`documents/06-low-level-design.md` §7（CLI 加 `--fetch`）、
  `documents/07-traceability.md`（FR-29 行）、`documents/plan/roadmap.md`（T-16 ①）、
  `documents/plan/status.md`（§1 测量、§3 用例数、§7 记录）

## 明确禁止

- 不得实现 `registry:` / `git:` 获取，不得发 HTTP，不得调 `git.exe`（ADR-0020 D7 未解禁）。
- 不得创建 `.matum/`、不得写 `SOURCE`、不得做 `rename`（缓存骨架属 TC-0035）。
- 不得复制 `path:` 依赖的源码（ADR-0020 D1）。
- 不得写锁、不得自动修 `matum.lock`（ADR-0020 D3 / D7）。
- 不得改摘要口径、锁解析语义、spec 语法判定，也不得改 TC-0029～TC-0033 的既有断言。
- 不得改 `matumc.mtm` 或 `bootstrap/`。

## 实现要点

1. **`src/fetch.c`**：`int fetch_deps(const Manifest *m, const LockFile *lf, const char *manifest_path)`，
   逐条依赖：
   - `depspec_parse` 复用；失败直接返回 0（诊断已由 depspec 出）。
   - `DEPSPEC_REGISTRY` / `DEPSPEC_GIT` →
     `<manifest>:<line>: error: dependency '<alias>': fetching '<registry:|git:>' sources is not implemented yet (ADR-0020 D1; only 'path:' is available)`
   - `DEPSPEC_PATH`：目录 = 清单所在目录 + `<rel>`；`!checksum_is_dir(dir)` →
     `error: dependency '<alias>': path '<rel>' is not a directory`
   - `checksum_tree(dir, hex)` 复算摘要；失败返回 0（诊断已由 checksum 出）。
   - source 键 `depspec_source_key` → `local:<rel>`；锁侧对 `local:` 原形比对（`path:` 不涉及 git 截 rev 归一化）。
   - 锁给了但无该条目 → `lock=missing`；锁条目 checksum 不等 →
     `error: checksum mismatch for '<key>': expected '<lock.checksum>', got '<sha256:...>'`；相等 → `lock=ok`；
     未给锁 → `lock=none`。
   - 成功一行（字段顺序固定）：
     ```
     fetched=<alias> source=<key> version=- checksum=sha256:<hex> cache=- lock=<ok|missing|none>
     ```
     `version=-` 与 `cache=-` 是显式声明：path 依赖不带版本、不进缓存（D1）。**不打印汇总行**，
     行数即依赖数，避免与 `fetched=<alias>` 前缀混淆。
2. **`checksum_is_dir`**：把 `checksum_tree` 开头那段 Win32 `GetFileAttributesA` / POSIX `stat` 判定抽出来，
   `checksum_tree` 改为调它（诊断文案不变：`cannot read directory` / `is not a directory`）。
3. **`depspec_source_key`**：从 `depverify.c` 平移，语义不变（`path:X`→`local:X`、`registry:id`→`registry:id`、
   `git:url`→`git:url`）；`depverify.c` 删本地副本改调导出函数。
4. **`main.c`**：`--fetch` 为无参开关；缺 `--manifest` →
   `error: --fetch requires --manifest <file>` 退出 1。放在 `--verify-lock` 之后；无输入 `.mtm` 时取完即退出，
   且不再叠打印清单四字段；有输入 `.mtm` 时获取通过后继续编译。
5. 锁的来源：`--fetch` 读 `--lock <file>`（若给了）。没给 `--lock` 就 `lf = NULL`（此时一律 `lock=none`）。

## 测试计划（先于实现填写）

新增 `tests/fetch/` 套件，共 10 条。素材沿用 `tests/checksum/tree`（摘要 `sha256:c171ba76…a3af60`）
与 `tests/checksum/single`（`sha256:a753b67c…123ac69`，与 `sha256("abc")` 同值可独立核对）作为目标目录，
清单放 `tests/fetch/` 下，故 `path:../checksum/tree`。

正例（本地断言编译器 stdout，整段相等）：
1. `path`：单条 `path:../checksum/tree`，无锁 →
   `fetched=m source=local:../checksum/tree version=- checksum=sha256:c171ba76… cache=- lock=none`
2. `two_deps`：`tree` + `single` 两条，输出顺序 = 清单声明顺序（不排序，与锁排序规则无关）
3. `lock_ok`：锁里有 `local:../checksum/tree` 且 checksum 相等 → `lock=ok`
4. `lock_missing`：给了锁但只有别的 source 条目 → `lock=missing`（不报错、不写锁）

错误路径（`compile_error` 走共享 runner，`ExpectErrors` 含 `error:` 前缀）：
5. `missing_dir`：`path:../checksum/nope` → `path '../checksum/nope' is not a directory`
6. `not_a_dir`：`path:../checksum/tree/a.mtm`（是文件）→ 同一条诊断（存在性/类型合并成一个判定）
7. `checksum_mismatch`：锁里 checksum 写成 `sha256:000…0` →
   `checksum mismatch for 'local:../checksum/tree': expected 'sha256:000…', got 'sha256:c171ba76…'`
8. `registry`：`registry:acme.json@1.2.3` → `fetching 'registry:' sources is not implemented yet`
9. `git`：`git:https://example.com/a.git#3f2a1b9` → `fetching 'git:' sources is not implemented yet`

CLI 契约（本地断言）：
10. `--fetch` 缺 `--manifest` → exit≠0 且含 `error: --fetch requires --manifest <file>`

- 红阶段：套件与素材先落盘、实现未写 → `--fetch` 被当未知选项（`unknown option: --fetch`），10 条全 FAIL。
- 绿阶段：`fetch` 套件 10/10 + 全量 `.\verify.ps1` + 固定点 `C441531D…0494F` 不变。
- 素材行号固定：`dependencies` 在 `.toml` 第 6 行（沿用 depspec 素材的统一头部）。

## 验收

- [x] 红阶段：先写用例并看到失败（`.\\test.ps1 -Category fetch` → **0/10，10 FAIL**，全部为 `unknown option: --fetch`）
- [x] 绿阶段：`.\\test.ps1` 全绿（**250/250、22 套件、`VERIFY OK`**）
- [x] `.\\verify.ps1` 通过（有代码改动，未用 `-DocsOnly`）
- [x] `.\\bootstrap.ps1 -NoClean` 固定点一致（`C441531D8B2B…80494F` 未变，stage1 = stage2）
- [x] 三道文档门禁全绿（check_docs 0/0、doc_version 0 error/54 份、docs_site 0 error/55 页）
- [x] 受控文档已升版（06 0.19 / 07 0.26 / roadmap 0.28 / status 0.53，各一轮）
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/06-low-level-design.md` §7 CLI 增加 `--fetch`；§6 样例行补 `not a directory` 与 `checksum mismatch`
- [x] `documents/07-traceability.md` FR-29 行（`path:` 获取已落地，registry/git 未实现）
- [x] `documents/plan/roadmap.md` T-16 ①（获取面开 `path:` 一条）
- [x] `documents/plan/status.md` §1 测量 / §3 用例数 / §7 记录（Debug 502 272 / Release 256 000）

## 实际改动 / 偏离项（完成后填写）

**实现**

- `src/fetch.h` / `src/fetch.c`（新增）：`fetch_deps(m, lf, manifest_path)` 逐条依赖解析 spec →
  `path:` 相对清单目录解析绝对目录 → `checksum_is_dir` 判存在且为目录 → `checksum_tree` 复算摘要 →
  `depspec_source_key` 求 `local:<rel>` → 与锁比对（`ok`/`missing`/`none`）→ 打印一行。
  `registry:` / `git:` 报 `fetching '<scheme>' sources is not implemented yet`。
- `src/checksum.c/.h`：新增 `checksum_is_dir(path)`（1/0，不报错）。`checksum_tree` 的平台分支**保持原样**
  ——它要区分「不存在」与「不是目录」两句文案，合并去重反而会丢诊断；两处共用同一套平台判定函数
  （`GetFileAttributesA` / `stat`），只是 `checksum_tree` 多一个分支。
- `src/depspec.c/.h`：`spec_source_key` 从 `depverify.c` 平移到此处为 `depspec_source_key` 并导出；
  `depverify.c` 删本地副本改调它。行为一字未改，TC-0033 的 9 条用例是这次重构的守卫（全绿）。
- `src/main.c`：`--fetch` 无参开关；缺 `--manifest` 报 `error: --fetch requires --manifest <file>`；
  执行位置在 `--verify-lock` 之后；无输入 `.mtm` 时取完即退出且不叠打印清单四字段。
- `CMakeLists.txt`：`SOURCES` 追加 `fetch.c`。
- `tests/fetch/`：`meta.json`（order=22）、`test.ps1`、9 个 `.toml` + 2 个 `.lock`，共 **10 条**。

**偏离项**

1. **实现顺序与 ADR-0020「后果」段的建议不同**：建议写的是「①`path:` + 缓存骨架 → ②`git:` → ③registry」，
   本卡只做 `path:`，缓存骨架推到 registry 卡。理由：`path:` 按 D1 不复制，`<key>`/`SOURCE`/`tmp→rename`
   在 path 分支上没有落点，硬塞进来就是无测试的死代码；而 registry 本地镜像是**全离线可测**的，
   且是第一个真正写 `<key>/` 的分支。顺序调整不影响 D1～D7 的任何决策内容。
2. **输出里 `version=-` 与 `cache=-` 是显式字段**而非省略：它们分别声明「path 依赖不带版本」与
   「path 依赖不进缓存」（D1）。代价是多两个恒为 `-` 的字段，好处是 D1 的两个决定都能被测试直接钉住。
3. **不打印汇总行**：`depverify` 有 `verified=<n>`，本卡没有对应物——`fetched=<alias>` 已占用前缀，
   再加 `fetched=<n>` 会与逐条行混淆。行数即依赖数。
4. **锁未给时一律 `lock=none`**：`--fetch` 不自动去找同目录的 `matum.lock`（D6 只说「可选 `--lock`」）。
   便于测试，也避免「偷偷读了锁」这种隐式行为。
5. **`path:` 目标存在但不是目录**与**不存在**合并成同一句诊断（`is not a directory`）：两者对用户是同一件事
   ——「这个 spec 指向的地方没有一棵能编译的源码树」。`checksum_tree` 自己的两句文案不变（TC-0032 的用例钉着）。
6. **未做**：`--fetch` 与输入 `.mtm` 共存的「先取再编译」只有代码路径、没有用例。理由：该组合需要一棵可编译的
   依赖树 + 主程序，会显著拉长套件；`--fetch` 与编译的接线是 `main.c` 里的顺序调用，风险低但**确实未运行期验证**，
   记为剩余风险（下次碰 `main.c` 时补）。
