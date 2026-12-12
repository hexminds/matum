---
card_id: TC-0035
title: registry 本地镜像获取 + 缓存骨架（.matum/deps/<key>）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-12
related_fr: [FR-29]
related_adr: [ADR-0019, ADR-0020]
related_task: [T-16]
---

# TC-0035 registry 本地镜像获取 + 缓存骨架

## 目标

让 `--fetch` 的 `registry:` 分支从「显式报未实现」变为可落地：按 ADR-0020 D1 的 registry 行，
在本地镜像目录 `<root>/<id>/<ver>/` 找到依赖源码树，复制进项目内缓存
`<项目根>/.matum/deps/<key>/`（D2），按 D4 走 `tmp-<pid>` → `rename` 原子落盘，命中已有缓存时幂等
输出 `cached=`，并按 D3 复算摘要与锁比对。这是 ADR-0020 D2/D4 第一次被真正执行（上一卡 TC-0034 只做了
`path:` 原地引用，D2/D4 无落点）。全离线、零外部工具、零网络。

## 依据（原文引用）

- FR-29（`03-requirements.md`）：「四层代码组织模型（Package / Module / Namespace / Symbol）**目标态**：
  Package 分发与依赖（清单/锁/版本/Workspace）……每个落地切片另开 ADR/任务卡，验收须含……固定点复验」。
  本卡是 FR-29 中「Package 分发与依赖」的获取切片之一，验收落在 ADR-0020 D1/D2/D3/D4/D6 的可判定条款上。
- ADR-0020 D1（registry 行）：「`registry:<id>@<ver>`：在 registry 根目录下找 `<root>/<id>/<ver>/`，缓存目录，是」；
  「registry 根按优先级解析：`--registry <dir>` > `MATUM_REGISTRY` > 配置文件 `"registry_root"` >
  默认 `<项目根>/registry`。默认值只是约定，不存在即报错（不静默回退到网络）」；
  「`*` 必须由锁钉住：无锁时遇到 `*` 直接报错 `cannot resolve version '*' without a lock entry for '<id>'`」。
- ADR-0020 D2（缓存布局）：「`<project>/.matum/deps/<key>/`，`SOURCE`（两行：原始 source、解析后的版本），
  依赖包根目录内容直接铺在 `<key>/` 下」；「`<key>` = `sha256("<归一化 source>\n<解析后版本>")` 的前 16 位
  小写 hex，加 `-` 与可读前缀：`registry-<16hex>`」；「`.matum/` 加进 `.gitignore`」。
- ADR-0020 D3（获取后强制校验）：「复算源树摘要 → 与锁比对（不匹配报
  `checksum mismatch for '<source>': expected '<a>', got '<b>'`）→ 无锁条目打印 `fetched=…` 不写锁」；
  「校验失败时删除本次新建的缓存目录……摘要通过即视为命中缓存：重复 `--fetch` 必须幂等」。
- ADR-0020 D4（原子性）：「先取到 `<key>.tmp-<pid>`，校验通过后 `rename` 为 `<key>`。中途失败删除 tmp」。
- ADR-0020 D6（CLI）：「每个依赖一行结果：`fetched=<alias> source=<s> version=<v> cache=<path>
  checksum=<sha256:...>`，命中已有缓存时在同位置输出 `cached=<alias> ...`」。
- ADR-0019 D2/D3（source 取值域与摘要口径）：`registry:<package-id>` 不带版本；`checksum` 为源树规范化摘要。

## 变更级别与理由

**L2**：新增公开 CLI 开关 `--registry <dir>`（跨模块契约），新增缓存目录布局与键算法（写 `.gitignore`），
改 `fetch` 编排的对外输出格式（`cache=<path>` / `cached=`）。不动不变量、不动 IR/后端、不动 `matumc.mtm`
自举前端（I-12 / I-05 不受影响）。ADR 前置已满足：ADR-0020 为 Accepted（L3，2026-12-11），本卡是它的实现卡。

## 加载的上下文

- [x] AGENTS.md（§0 红线、§6 分级、§7 单一事实源）
- [x] `documents/plan/roadmap.md`（T-16 ① 当前状态）
- [x] `documents/plan/status.md`（运行数字基线，未读全——仅取 §3 口径）
- [x] `.ai/sessions/SESSION-20261211-12.md`（上次交接与「下一步」）
- [x] `documents/adr/0019-*.md`（spec/source/摘要口径）
- [x] `documents/adr/0020-*.md`（获取编排与缓存布局）
- [x] `src/fetch.c` / `fetch.h`、`depspec.c/.h`、`checksum.c/.h`、`main.c`（现状）
- [x] `tests/fetch/test.ps1`、`tests/checksum/test.ps1`（CLI 断言与 fixture 风格）

## 允许改动的文件（白名单）

- `src/fetch.c`（registry 分支 + 缓存布局 + 键算法 + 目录复制 + 原子 rename + 幂等命中）
- `src/fetch.h`（`fetch_deps` 签名增加 `registry_root` 入参，更新契约注释）
- `src/main.c`（`--registry <dir>` CLI、`MATUM_REGISTRY` 环境变量、配置 `registry_root` 键、`--help` 文案）
- `.gitignore`（新增 `.matum/`）
- `tests/registry/`（新套件：`test.ps1`、`meta.json`、`.toml`/`.lock`/registry 镜像 fixture）

## 明确禁止

- 不得实现 `git:` 分支（仍显式报未实现，归 TC-0036）。
- 不得联网、不得调用外部工具（nasm/git/curl 等一律不碰）；registry 就是本地目录镜像。
- 不得写 `matum.lock`（ADR-0019 D5 / ADR-0020 D7 仍禁写）；无锁条目只打印 `fetched=…` 让用户手工填锁。
- 不得做版本求解：`*` 只允许由锁钉住；不得「列目录挑最大版本」。
- 不得改 `src/ir/`、`src/backend/`、`matumc.mtm` 自举前端、不变量（AGENTS.md §0 红线 3/6）。
- 不得改 `path:` 现有行为与其 10 条用例（TC-0034 已锁）。
- 不得把 `depspec_source_key` 的归一化逻辑复制第二份（单一出处，TC-0034 已平移）。

## 实现要点

1. **registry 根解析（main.c，须在 fetch 之前完成）**：优先级 `--registry` > `MATUM_REGISTRY` >
   `--config` 的 `"registry_root"` > 默认 `<manifest 所在目录>/registry`。注意 `--config` 目前只在编译段
   （`if (!input_file)` 之后）解析，而 `--fetch` 在 manifest 块内更早执行——需把 `registry_root` 的读取
   提前（轻量读取该键即可，`lib_paths` 仍留原处，避免重复 apply）。
2. **fetch.c registry 分支**：对 `DEPSPEC_REGISTRY`：
   - 解析版本：精确 semver 直接用；`*` 则按 `depspec_source_key`（`registry:<id>`）在锁里找同 source 条目，
     取锁的 `version`；无锁 → `diag_error` `cannot resolve version '*' without a lock entry for '<id>'`。
   - 源目录：`<registry_root>/<id>/<ver>/`（`/` 拼接；id 形如 `owner.name` 保持两段，不做路径转义）。
     不存在/不是目录 → `diag_error`（区分两种文案）。
   - 键：`registry-` + `sha256("registry:<id>\n<resolved version>")` 前 16 位小写 hex（复用 `sha256.h`）。
   - 缓存根：`<manifest 所在目录>/.matum/deps/<key>/`；目标存在且有 `SOURCE` → 幂等，输出 `cached=` 前缀。
   - 复制：先建 `<key>.tmp-<pid>`（进程 PID 区分），把源目录内容**平铺**复制进 tmp（不含外层目录名），
     写 `SOURCE`（两行：原始 source、解析后版本）；校验通过后 `rename` 为 `<key>`；中途失败删除 tmp。
     `rename` 失败按 D4 报 `cache entry '<key>' appeared concurrently` 口径（并发），其余失败报删除 tmp。
   - 校验（D3）：对 tmp 目录 `checksum_tree`，与锁比对；不匹配报 D3 文案并删 tmp。
3. **输出格式（沿用 TC-0034 现有字段序）**：
   `fetched=<alias> source=registry:<id> version=<v> checksum=sha256:<hex> cache=<path> lock=<ok|missing|none>`
   （命中缓存时前缀改 `cached=`）。`cache=<path>` 用相对 manifest 目录的稳定形式，保证跨机器可断言。
4. **目录复制**：新增平台分支（`_WIN32` FindFirstFile / POSIX opendir），递归复制普通文件；目录内以 `.`
   开头的路径段与符号链接沿用 checksum 口径（复制阶段不特殊处理符号链接，摘要阶段会拦住）。复制失败
   走 `diag_error` 并回滚 tmp。
5. **`.gitignore`**：新增 `.matum/`（注释引用 ADR-0020 D2：缓存不入库，且 `.` 前缀天然被摘要排除）。

## 测试计划（先于实现填写）

新套件 `tests/registry/`，fixture：`regroot/acme/json/1.0.0/`（源码树，含 2～3 个普通文件，摘要由
Python `hashlib` 按 ADR-0019 D3 口径独立算出后写死）、`regroot/acme/json/2.0.0/`（版本钉住/错配用）、
若干 `*.toml` / `*.lock`。测试脚本自建缓存目录并在每个用例前清理 `.matum`，保证幂等用例可控。

- 红阶段：`.\test.ps1 -Category registry` 应 0/N 全红（当前 registry: 报「not implemented yet」，
  `--registry` 报 unknown option）。
- 用例（预计 10～12 条）：
  1. `registry/fetch`：单条 `registry:acme.json@1.0.0`，无锁 → `fetched=… cache=<path> lock=none`。
  2. `registry/star_no_lock`：`registry:acme.json@*` 无锁 → `compile_error`（`cannot resolve version '*'…`）。
  3. `registry/star_locked`：`*` + 锁钉 1.0.0 → 用锁版本取到。
  4. `registry/lock_ok`：精确版本 + 锁 checksum 相符 → `lock=ok`。
  5. `registry/checksum_mismatch`：锁 checksum 错误 → `compile_error`（`checksum mismatch…`）。
  6. `registry/missing_ver`：镜像缺 `<id>/<ver>/` → `compile_error`（目录不存在）。
  7. `registry/cached`：同参数跑两次 → 第二次 `cached=` 前缀且不重复复制。
  8. `registry/root_cli`：`--registry <dir>` 覆盖默认根。
  9. `registry/root_env`：`MATUM_REGISTRY` 环境变量生效。
  10. `registry/root_config`：`--config` 的 `registry_root` 键生效。
  11. CLI 契约：`--registry` 缺参数 / `--fetch` 缺 `--manifest` 报错。

## 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category registry` → 0/12 全 FAIL：registry 报 `not implemented yet`、`--registry` 报 `unknown option`）
- [x] 绿阶段：实现后 `.\test.ps1 -Category registry` 全绿（12/12）
- [x] `.\test.ps1` 全量 262/262 通过（含 `path:` 的 TC-0034 10 条不回归、`fetch` 套件 10/10）
- [x] `bootstrap` 固定点一致（`C441531D…0494F`；本卡不改代码生成，25/25 自举套件通过，固定点未变）
- [x] 受控文档已 `--bump` 且本卡只升一轮（6 份文档各 +0.1）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/06-low-level-design.md`（CLI：`--registry`、`--fetch` 文案更新）
- [x] `documents/07-traceability.md`（FR-29 行：获取切片进展）
- [x] `documents/plan/roadmap.md`（T-16 ①：registry 已落地、缓存骨架就位）
- [x] `documents/plan/status.md`（运行数字：262/262、Debug 516 608 / Release 261 632）
- [x] `documents/adr/README.md` / `00-index.md`（ADR-0019/0020 状态改为「实现已落地」）

## 实际改动 / 偏离项（完成后填写）

1. **`rename` 失败做有界重试（偏离）**：计划写「`rename` 失败按 D4 报 `cache entry … appeared concurrently` 并发口径」。实际在 Windows 上遇到**实时防护瞬时锁**导致 `rename` 偶发失败（目标目录已创建但暂不可见）。改为：`rename` 失败时先检查目标是否已出现，未出现则做 **8 次有界重试（10ms 递增延迟）**，仍失败才报并发错误。不改变 `tmp-<pid>` → `rename` 的原子语义，只抵抗瞬时锁。
2. **`LockFile` 名字冲突（偏离，编译修复）**：WinAPI 的 `LockFile` 宏与项目 `lockfile.h` 的 `LockFile` 类型名冲突（C2365），通过在引入 `windows.h` 前临时 `#define LockFile LockFile_winapi` 解决，不改项目类型名、不动契约。
3. **用例数 12 条（计划 10～12）**：计划的「CLI 契约」一条拆成 `registry_requires_arg` 与 `fetch_requires_manifest` 两条独立断言，故总数为 12。其余 10 条与计划一一对应（`fetch`/`star_no_lock`/`star_locked`/`lock_ok`/`checksum_mismatch`/`missing_ver`/`cached`/`root_cli`/`root_env`/`root_config`）。
4. 其余按计划落地：`--registry` 根优先级、配置 `registry_root` 键读取提前、`.matum/` 进 `.gitignore`、键算法 `registry-` + 前 16 位 hex、`SOURCE` 两行落盘、`cached=` 幂等命中、`checksum` 与锁比对。
