---
title: ADR-0046 matum.lock v1 无清单叶子身份与版本校验口径修订
adr_id: ADR-0046
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: false
---

# ADR-0046 `matum.lock` v1 无清单叶子身份与版本校验口径修订

## 状态

**Accepted（2026-12-25，funnyddq 批准）**。变更级别 **L3**：本 ADR 修订 ADR-0019 D2
对 `matum.lock` v1 `name` / `version` 字段的取值域与 `lockfile_parse` 的校验口径，属公开文件格式
契约变更；**不升锁格式版本号**（保持 `version = 1`，ADR-0019 C5 与 ADR-0045 C5 的冻结面不变）。

本 ADR 只解除 ADR-0045（D2）落盘与 ADR-0019（D2）解析之间的冲突，不授权 HTTP registry、
签名、Workspace、同 id 多版本、增量合并或 `version = 2`；ADR-0019 / ADR-0045 的其余条款继续有效。

**实现进度（TC-0141，2026-12-25，未提交）**：D1–D5 已落地于 `src/lockfile.c` 的 `lockfile_parse`
与 `lockfile_write`（写/读共用同一取值域判定）；`tests/lockwrite/` 含无清单 `path:` / `git:` 叶子
写→读 round-trip 与三类非法叶子组合用例。正式 `owner.name` + SemVer 校验未放松，既有 124 条依赖
用例零改动通过。运行数字见 `docs/plan/status.md`。

## 背景与问题

ADR-0045 D2（Accepted，2026-12-25）在 ADR-0043 D1 的「包身份」基础上补全了锁 `name` 的落盘规则：

| 闭包节点来源 | `name` 取值 |
| --- | --- |
| `registry:` 引用（有 id 锚点） | 包 id（`owner.name`，与 ADR-0019 D2 一致） |
| `path:` / `git:` 有清单 | 清单 `id` |
| `path:` / `git:` 无清单叶子 | spec 归一化串（`local:<rel>` / `git:<url>`） |

而 ADR-0019 D2 写于「身份」概念出现之前，只定义了 `name = owner.name`、`version = 精确 SemVer`；
`src/lockfile.c` 的 `lockfile_parse`（TC-0030）据此强制 `manifest_valid_package_id(pkg->name)` 与
`manifest_valid_semver(pkg->version)`。同时 ADR-0043 D7 的 `--resolve` 输出对无清单叶子给出
`version = -`（无清单即无 SemVer 来源），`depspec_source_key` 对 git 给出 `git:<url>`（不含 `#rev`），
而 ADR-0019 D3 要求锁里 git `source` 为 `git:<https-url>#<40 hex>`。

**冲突实测**（2026-12-25，临时工程 `app/matum.toml` 声明
`math = "path:../math"`（`../math` 无 `matum.toml`）与 `json = "registry:acme.json@1.2.3"`）：
`--resolve` 输出 `resolved=math id=../math version=- source=local:../math checksum=sha256:7797…`；
按 ADR-0045 D2 写出的候选锁被现有解析器拒绝：

- `matumc --lock candidate.lock` → `candidate.lock: error: invalid package name 'local:../math'`（exit 1）；
- `matumc --manifest app/matum.toml --verify-lock candidate.lock` → 同错（exit 1）；
- 仅放宽 `name` 后，`version = "-"` 仍会触发 `invalid package version '-'`（`src/lockfile.c:388`）。

于是 `--update-lock` 写出的锁无法被同一编译器的 `--lock` / `--verify-lock` / `--locked` / `--frozen`
读回，「写锁 → 校验」闭环断裂。既有 124 条依赖用例（lockfile 17 / depverify 17 / resolve 22 /
fetch 15 / registry 12 / git 8 / depspec 33）全绿，冲突只集中在无清单 `path:` / `git:` 叶子。

## 约束

- **C1**：`matum.lock` 格式版本号保持 `version = 1`；四字段、`name`/`version`/`source`/`checksum` 键序、
  按 `(name, version)` UTF-8 字节序升序、块间恰一个空行、不接受注释，全部沿用 ADR-0019 D2。
- **C2**：正式 Package 条目（`owner.name` + 精确 SemVer）的既有校验一律不放松；`tests/lockfile`
  现有格式用例零改动通过。
- **C3**：`--verify-lock` 匹配键不变（按归一化 source 串匹配，ADR-0045 D2 / ADR-0043 D7）；
  不把 `name` 一致性强加进 verify 判定。
- **C4**：不新增字段、不记依赖边、不做增量合并（ADR-0045 C5 / D8）。
- **C5**：解析与写入使用同一套取值域判定，禁止写出自己读不回的锁（P-01 确定性、I-06 可测）。
- **C6**：仍属 C 前端编译驱动层，不进入 lexer/parser/IR；自举前端不参与（ADR-0019 C1、ADR-0045 C6）。

## 决策

**一句话**：在 `version = 1` 不变的前提下，把 `name` / `version` 的取值域从「仅正式 Package 身份」
扩展为「正式 Package 身份 ∪ 无清单叶子身份」，并用跨字段一致性规则把叶子形态钉死，使
ADR-0045 D2 写出的每条锁都能被 `lockfile_parse` 读回。

### D1 `name` 取值域（两类）

1. **正式 Package 身份**：`manifest_valid_package_id(name)`（`owner.name`），适用于 registry 引用
   与所有带 `matum.toml` 的闭包节点。
2. **无清单叶子身份**：spec 归一化串，二选一：
   - `local:<rel-path>`：`<rel-path>` 满足 `valid_rel_path`（非空、非绝对、无 `\`、无 `:`、无空段、无空白）；
   - `git:<https-url>`：`<https-url>` 满足 `valid_https_url`（`https://` 开头、无 userinfo、无空白），
     且**不含 `#`**（rev 只出现在 `source` 中）。

`check_order` 的 `(name, version)` UTF-8 字节序升序与 `(name, version)` 重复包判定不变。

### D2 `version` 取值域（两类）

1. 正式 Package 身份：`manifest_valid_semver(version)`（精确 SemVer，ADR-0019 D2 逐字沿用）。
2. 无清单叶子身份：`version = "-"`（字面量单个连字符，与 `--resolve` 的 `version=-` 输出同形）。

### D3 跨字段一致性（写/读共用）

| `name` 形态 | `version` | `source` |
| --- | --- | --- |
| `owner.name` | 精确 SemVer | `local:<rel>` / `registry:<package-id>` / `git:<https-url>#<40 hex>`（ADR-0019 D3） |
| `local:<rel>` | `"-"` | 与 `name` **逐字节相同**（`local:<rel>`） |
| `git:<https-url>` | `"-"` | `<name>#<40 hex>`（在 `name` 后追加 `#` 与完整 40 位 commit） |

不满足上述任一组合即报 `invalid package name` / `invalid package version` / `invalid source` /
`invalid leaf entry`；禁止用叶子 `name` 拼正式 SemVer 版本，也禁止用正式 `owner.name` 填 `"-"`。

### D4 与 ADR-0045 D1/D2 的口径归一

ADR-0045 D1 的「闭包的 `id` → `name`」与 D2 的「无清单叶子取 spec 归一化串」在无清单叶子处
不一致（`--resolve` 的 `id` 是 `../math` 或 `https://…`，D2 的 `name` 是 `local:../math` 或
`git:https://…`）。**D2 优先**：写锁 `name` 按 ADR-0045 D2 的表格取值；`source` 按 ADR-0045 D3
取值（git 补 `#<40 hex>`），`checksum` 逐包复算。

### D5 下游行为不变

- `--lock` / `--verify-lock` / `--locked` / `--frozen` 用本 ADR 的取值域读回叶子条目；
  `--verify-lock` 仍按归一化 source 串匹配，不比对 `name` / `version`（C3）。
- `--frozen` 的 `local:` → 原地、`git:` → 缓存定位（ADR-0045 D6）只依赖 `source`，叶子 name
  不参与定位。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 修订取值域 + 跨字段一致性，保持 `version = 1`（本 ADR） | ADR-0045 D2 原样落盘，写锁→校验闭环可用；正式包校验不放松；零既有用例改动 | 锁格式在 `version = 1` 内扩展了合法值域，旧版本解析器读不了叶子条目 | **采纳** |
| B 保持 ADR-0019 D2，修改 ADR-0045 D2 要求无清单叶子必须有清单身份 | 锁格式一字不改 | 无清单叶子是 ADR-0043 D1 的核心能力，等于大面积禁用 `--update-lock` 并推翻已批准决策 | 否决 |
| C 升 `version = 2` 表达叶子身份 | 版本号是 ADR-0019 C5 的演进开关，语义最干净 | 破坏 ADR-0045 C5「不动 `version = 1`」与所有既有 v1 夹具，且本切片无需新字段 | 否决 |
| D `--update-lock` 直接写 `local:../math` 但不改解析器 | 实现最快 | 产出的锁无法被自己读回，违背 C5 与 P-01 | 否决 |

## 理由

- **为什么是 A**：ADR-0045 D2 已经明确「无清单叶子的 name 与其 source 同形」是身份缺位下的既定冗余，
  且不额外发明伪 id；冲突的根源是 ADR-0019 D2 的校验器写得更窄，而非写入规则有误。让解析器接受
  已批准的写入值，是成本最低且不动既有正式包契约的一条路。
- **为什么跨字段钉死**：单纯放宽 `name` 和 `version` 会让任意字符串混入锁文件，破坏「锁是机器可复现
  的真相」。用 `name → version → source` 三列联动校验，把叶子条目的合法集合限定为 `local:`/`git:`
  两种可定位形态，仍是确定性、可判定的格式。
- **为什么不升 `version = 2`**：v1 的字段集、键序、排序、摘要口径均未变化，只是放宽取值域并保留
  向后兼容（v1 正式包条目逐字节仍合法）；为避免无谓的生态断裂，按 ADR-0045 C5 维持 `version = 1`。
- **可证伪**：若实现卡实测发现放宽后 `--verify-lock` 对无清单叶子的闭包判定与 `--resolve` 输出
  出现分歧，或既有 124 条依赖用例出现回归，应停手复审本 ADR，而不是继续放宽校验。

## 后果

- **正面**：
  - `--update-lock` 可为含无清单 `path:` / `git:` 叶子的闭包写出合法锁；`--lock` / `--verify-lock` /
    `--locked` / `--frozen` 能读回，闭环成立。
  - 正式 Package 的 `owner.name` + SemVer 校验强度不变；既有格式错误用例零改动。
- **负面**：
  - `matum.lock` v1 的合法值域被扩展，尚未实现本 ADR 的旧解析器会拒绝叶子条目；跨工具互操作需对齐本 ADR。
  - 无清单叶子的 `name` 与 `source` 同形（git 仅差 `#<40hex>`），字段冗余沿用 ADR-0045 已登记的负面后果。
- **中性 / 后续义务**：
  - 实现卡 TC-0141 更新授权白名单，加入本 ADR 与 `src/lockfile.c` 的校验口径修改。
  - 同步 `docs/adr/README.md`、`docs/00-index.md`、`docs/07-traceability.md` FR-29 行与
    `docs/plan/risks.md`（记录 v1 值域扩展的互操作风险）。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 编译管线单向 | 否 | 锁解析/写入仍在编译驱动层 |
| I-02 `src/ir/` 平台无关 | 否 | 不触及 IR |
| I-03 语义解析只发生一次 | 否 | 身份与版本只在驱动层解析 |
| I-05 输出确定性 | 否 | 自举前端不读清单/锁 |
| I-06 每个特性有测试用例 | 是（需保证） | TC-0141 须为叶子条目写/读 round-trip 与非法叶子组合各配用例 |
| I-07 文档与实现一致 | 是（需保证） | `06-low-level-design.md` §7 与锁格式同步落地 |
| I-08 受控文档版本锁 | 是 | 本 ADR 0.1；同步文档各 +0.1 |
| I-10 契约变更先有 Accepted ADR | 是 | 本 ADR 即授权记录 |
| I-11 FR 可追到设计/ADR/测试 | 是 | FR-29 行随实现落地同步 |
| I-12 平台相关代码只在 platform/backend | 是（需保证） | 原子替换通过 `platform_rename_replace` 封装在 `src/platform/`（Windows `MoveFileExA` + `MOVEFILE_REPLACE_EXISTING`，Linux `rename`） |

## 复审触发条件

1. 出现第三方工具需读 `matum.lock` v1 且拒绝 `local:` / `git:` 叶子 `name`，触发是否升 `version = 2` 的复审。
2. 需要区分同一 `local:<rel>` 叶子在不同工作目录/多实例下的身份，触发叶子身份收紧（联动 ADR-0045 复审 2）。
3. 正式 Package 的 `owner.name` 与叶子 `local:` / `git:` 前缀发生命名碰撞，触发独立命名空间规则复审。

## 关联

- 需求：FR-29（Package 分发与依赖，目标态）、P-01（确定性优先于便利）、P-05（诊断可定位）
- 不变量：I-06、I-07、I-08、I-10、I-11
- 前置与互补 ADR：ADR-0018（清单格式）、ADR-0019（锁格式，本 ADR 修订 D2 取值域）、
  ADR-0020（获取边界）、ADR-0042（版本求解）、ADR-0043（递归闭包）、ADR-0045（锁写入）
- 文档：`../06-low-level-design.md` §7、`../07-traceability.md` FR-29 行、`../plan/risks.md`
- 任务：TC-0141（实现卡）

## 变更记录

| 版本 | 日期 | 变更 |
| --- | --- | --- |
| 0.1 | 2026-12-25 | 初稿并 Accepted：修订 `matum.lock` v1 的 `name` / `version` 取值域与跨字段一致性（D1–D5），保持 `version = 1`，消解 ADR-0045 D2 与 ADR-0019 D2 的解析冲突；TC-0141 落地后补实现进度（写/读共用取值域、叶子 round-trip 与非法组合用例、既有依赖用例零改动回归）。 |
