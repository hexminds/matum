---
card_id: TC-0141
title: --update-lock 锁写入与 --locked / --frozen 只读构建开关
level: L2
status: Draft
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0045, ADR-0043, ADR-0042, ADR-0019, ADR-0020]
related_task: [T-16, TC-0139]
---

# TC-0141 锁写入与 --locked / --frozen

## 目标

按 ADR-0045 D1–D8 落地 `--update-lock` 锁写入（含 D2 `name` 映射与 D4 原子写），新增
`--locked` / `--frozen` 两个只读构建开关的判定，并在 `lockfile.c` 增加写入函数
`lockfile_write`。保持既有只读 CLI（`--resolve` / `--fetch` / `--verify-lock`）与 44 条
依赖用例零改动，不改变自举前端。

## 依据（原文引用）

- **ADR-0045**（Accepted，2026-12-25，funnyddq 批准 L3）决策 D1–D8：
  - D1 写入单位与字节形态：「写入单位 = 依赖闭包全集」；「每个闭包节点 → 一个 `[[package]]`
    块，四字段键顺序固定 `name` / `version` / `source` / `checksum`」；「首行且仅一处
    `version = 1`；条目按 `(name, version)` 的 UTF-8 字节序升序排列；块与块之间恰好一个空行；
    不接受注释」。
  - D2 `name` 字段映射（身份 → name）：registry 有 id 锚点 → 包 id；`path:`/`git:` 有清单 →
    清单 id；无清单叶子 → spec 归一化串（`local:<rel>` / `git:<url>`）。「`--verify-lock`
    匹配键不变：仍按归一化 source 串匹配」。
  - D3 `source` 三型与 `checksum` 逐包复算；git 依赖未缓存时报错并提示 `run --fetch first`。
  - D4 `--update-lock [<file>]` 显式触发、全量重写、原子写（tmp + rename）、失败不产半截锁。
  - D5 `--locked`：锁必须存在且与闭包一致，缺锁/过期各报对应文案，不写锁不获取。
  - D6 `--frozen`：只读锁、不求解不获取；缺锁条目报 `no lock entry for '<id>'`；隐含锁必须存在。
  - D7 四条新诊断文案（逐字）：
    - `no lock file present, run --update-lock first`
    - `lock file is out of date, run --update-lock`
    - `cannot compute checksum for '<id>': run --fetch first`
    - `no lock entry for '<id>'`
- **FR-29**（`03-requirements.md`）：「四层代码组织模型（Package / Module / Namespace / Symbol）
  **目标态**：Package 分发与依赖（清单/锁/版本/Workspace）……每个落地切片另开 ADR/任务卡，验收须含：
  Package 身份隔离同名 Namespace 的正例、循环依赖 `compile_error` 断言、可见性三层用例、固定点复验」。
- 设计章节：`06-low-level-design.md` §7（CLI 契约，实现落地时新增三个开关口径）。

## 变更级别与理由

**L2**：新增 `--update-lock` / `--locked` / `--frozen` 三个 CLI 开关、`lockfile.c` 新增写入函数，
触及公开 CLI 契约；不改变不变量本身（I-05 固定点、I-06 测试、I-07 文档、I-12 平台封装需保证），
不改 IR / 自举前端 / 后端，故判 L2。授权记录为 Accepted ADR-0045（L3 已由 funnyddq 批准）。

## 加载的上下文

- [ ] AGENTS.md
- [ ] docs/adr/0045-lock-writing-and-locked-frozen.md
- [ ] docs/adr/0019-dependency-spec-and-lock-format.md
- [ ] docs/adr/0020-dependency-fetch-boundary-and-cache.md
- [ ] docs/adr/0042-version-solving-semver-range.md
- [ ] docs/adr/0043-dependency-tree-recursion.md
- [ ] docs/06-low-level-design.md §7
- [ ] docs/process/task-card.md
- [ ] src/lockfile.c/h、src/main.c、src/resolve.c、src/depclosure.c、src/depverify.c、src/checksum.c

## 允许改动的文件（白名单）

- src/lockfile.c、src/lockfile.h（新增 `lockfile_write`）
- src/main.c（新增三个 CLI 开关与 `--help` 文案）
- src/depclosure.c、src/depclosure.h、src/depgraph.h（D1 闭包节点 → 锁条目映射复用/调整）
- src/resolve.c、src/resolve.h（D2 name 取值引用身份）
- src/checksum.c、src/checksum.h（D3 逐包复算复用）
- src/depverify.c、src/depverify.h（D5 `--locked` 复用闭包判定；匹配键不变）
- tests/lockwrite/**（新套件：D1–D6 用例与夹具，含 meta.json / test.ps1）
- tests/fetch/**、tests/depverify/**、tests/resolve/**、tests/registry/**、tests/git/**（仅复用/补断言，保留原断言）
- docs/06-low-level-design.md、docs/07-traceability.md、docs/09-operations.md
- docs/plan/roadmap.md、docs/plan/status.md、docs/plan/risks.md
- docs/adr/0045-lock-writing-and-locked-frozen.md（实现进度）
- .ai/task-cards/TC-0141-lock-writing-and-locked-frozen.md、.ai/sessions/**、.ai/bug-log.md

## 明确禁止

- 不得让 `--resolve` / `--fetch` / `--verify-lock` / 编译路径顺带写锁（ADR-0045 C4）。
- 不得改变 `matum.lock` v1 格式：不新增字段、不记依赖边、不升 `version = 1`（C5）。
- 不得改 `--verify-lock` 匹配键（仍按归一化 source 串，D2；零改动回归）。
- 不得引入第三方依赖（C2）；不隐式联网（D3，git 未缓存即报错）。
- 不得改自举前端 `matumc.mtm`、lexer/parser/IR（C6）。
- 不得实现增量合并 / 历史条目保留 / HTTP registry / 签名 / Workspace / 同 id 多版本（D8）。

## 实现要点

1. `--update-lock [<file>]`：读 manifest → 闭包求解（ADR-0042 D4 锁优先）→ 逐包复算 checksum
   （D3）→ 按 `(name, version)` 升序 → 写 `<file>.tmp-<pid>` → 校验后 `rename` 覆盖；缺省写
   `<manifest 目录>/matum.lock`。任一依赖满足不了 → 整体失败，删 tmp，原锁不动。
2. `lockfile_write`：产出 `version = 1` 头 + 四字段固定键序 + 条目间一个空行 + 无注释；
   `LockPackage.line` 只读字段不产出。
3. D2 `name` 映射按三来源取值；`--verify-lock` 匹配逻辑不动。
4. `--locked`：编译 / `--verify-lock` 前锁与闭包一致校验，缺锁/过期各报 D7 文案，不写锁不获取。
5. `--frozen`：只读锁、不求解不获取；缺条目报 `no lock entry for '<id>'`；隐含锁必须存在（缺锁同 D5）。
6. 原子写复用既有平台封装（I-12），不新增平台散落代码；`rename` 跨卷失败不降级为复制。

## 测试计划（先于实现填写）

新增套件 `tests/lockwrite/**`（先红后绿）：
- **D1 字节形态**：写出的锁 = `version = 1` + 按 `(name, version)` 升序的四字段块；键序固定、
  条目间恰一个空行、无注释；与 `--resolve` 闭包输出一一对应。
- **D2 name 映射**：registry（有 id）/ `path:` 有清单 / `path:` 无清单 / `git:` 无清单四种取值断言。
- **D3 git 未缓存**：报 `cannot compute checksum for '<id>': run --fetch first`，不产锁。
- **D4 原子写**：失败不产半截锁（tmp 删除、原锁字节不变）；成功 `rename` 覆盖。
- **D5/D6 四条文案**：`no lock file present, run --update-lock first`、`lock file is out of
  date, run --update-lock`、`no lock entry for '<id>'`（`--frozen`）。
- **回归**：fetch / depverify / resolve / registry / git 既有 44 条依赖用例零改动通过。

## 验收

- [ ] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [ ] 绿阶段：实现后 `.\test.ps1` 全绿（记录命令 + 通过数）
- [ ] `.\verify.ps1` 通过
- [ ] `bootstrap` 固定点一致（写锁在 C 驱动层，不触自举，仍复验）
- [ ] 受控文档已 `--bump` 且本卡只升一轮（+0.1）
- [ ] 提示音：done / attention
- [ ] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `docs/06-low-level-design.md` §7 新增 `--update-lock` / `--locked` / `--frozen` 三个 CLI 口径（实现落地时，I-07）
- [ ] `docs/07-traceability.md` FR-29 行（已授权 → 已落地）
- [ ] `docs/plan/roadmap.md` T-16 ① 行（已授权 → 已落地）
- [ ] `docs/plan/status.md`
- [ ] `docs/plan/risks.md`（RISK-22 / RISK-23 复审）
- [ ] `docs/adr/0045-lock-writing-and-locked-frozen.md`（实现进度）

## 实际改动 / 偏离项（完成后填写）

无（待实现）。
