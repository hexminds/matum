---
title: ADR-0045 锁文件写入与 --locked / --frozen（锁落盘与只读构建开关）
adr_id: ADR-0045
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: false
---

# ADR-0045 锁文件写入与 `--locked` / `--frozen`

## 状态

**Accepted（2026-12-25，funnyddq 批准 L3）**。变更级别 **L3**：本 ADR 决定编译器**在何种条件下写
`matum.lock`、写出什么字节**，并新增 `--update-lock` / `--locked` / `--frozen` 三个 CLI 开关的语义，
触及可复现性承诺（宪章 P-01）与 ADR-0019（锁格式）/ ADR-0020（获取）/ ADR-0042（求解）/ ADR-0043
（递归闭包）四份 Accepted 契约的边界。

**批准的是语义契约，不是实现。** 本 ADR 落地前，下列事实仍是现状：编译器不写锁文件（ADR-0019 D5、
ADR-0020 D7、ADR-0042 D9、ADR-0043 D9 的禁令继续有效）；`--resolve` / `--fetch` / `--verify-lock`
只打印不落盘；`--locked` / `--frozen` / `--update-lock` 不存在。文档与本 ADR 都不得暗示锁写入已可用
（I-07）。

本 ADR 是 ADR-0019 D5、ADR-0020 D7、ADR-0042 D9、ADR-0043 D9 中共同列为「锁写入」非目标的**解禁记录**：
只解禁「锁的写入 / 更新 / `--locked` / `--frozen`」这一项，四份 ADR 的其余非目标（HTTP registry、签名、
Workspace、同一 id 多版本共存、增量重求解）一律不变。

**实现进度（TC-0141，2026-12-25，未提交）**：D1–D7 已落地，`tests/lockwrite/` 15 条先红后绿；
`--update-lock` 与 `--locked` / `--frozen` 可用，既有 `--resolve` / `--fetch` / `--verify-lock` 只读语义不变。
D2 无清单叶子的 `name` / `version` 取值域与 ADR-0019 D2 旧解析器的冲突由 **ADR-0046** 消解
（保持 `version = 1`，D1 的「id → name」与 D2 冲突处以 D2 优先）。D4 的原子替换按 I-12 封装为
`platform_rename_replace`（Windows `MoveFileExA` + `MOVEFILE_REPLACE_EXISTING`，Linux `rename`）。
运行数字见 `docs/plan/status.md`。

## 背景与问题

依赖链路到今天已闭环到「可求解、可获取、可校验，但**锁只能手工写**」：

- ADR-0019 D2 冻结了 `matum.lock` v1 的字段、排序、摘要口径，但 D5 明确「锁文件的写入、更新、
  `--locked` / `--frozen` 类 CLI 开关」为非目标；
- ADR-0020 D3 规定「获取成功但锁里没有该条 → 打印 `fetched=…`，**不写锁**，由用户把值手工填进
  `matum.lock` 后重跑 `--verify-lock`」；
- ADR-0042 D7 规定「求解结果的每一项都可映射为一条锁条目」，但「本 ADR 不定义如何落盘」；
- ADR-0043 落地后，闭包输出（每包 id/version/source/checksum）已是锁条目集合的超集，但 D9 仍禁写。

于是出现一个明显的不对称：`--resolve` 已经能算出「该写进锁里的每个字节」（版本、source、checksum 都
可判定），用户却必须把输出**手工誊写**进 `matum.lock`，再靠 `--verify-lock` 确认没抄错。锁的本意是
「机器可复现的真相」，而真相现在只能人肉维护，抄错、漏抄、排序错、空行错都会在下一轮校验里爆发。

需要回答的问题有五个：写锁的触发条件是什么；写出的字节与 `--resolve` 输出如何对应；`name` 字段在
`path:` / `git:` 无清单叶子上的取值（ADR-0019 D2 写作时还不存在身份概念）；`--locked` 与 `--frozen`
这两个只读开关各自的语义边界；写锁的原子性与失败清理。

## 约束

- **C1**：只解禁「锁写入 / 更新、`--locked` / `--frozen`」一项；ADR-0019 / ADR-0020 / ADR-0042 /
  ADR-0043 的其余非目标不变（HTTP registry、签名、Workspace、同一 id 多版本共存、增量重求解）。
- **C2**：P-06「不引入不必要依赖」——写锁只复用既有 `manifest.c` / `depspec.c` / `semver.c` /
  `resolve.c` / `depclosure.c` / `checksum.c` / `lockfile.c`，不引入库。
- **C3**：P-01 确定性优先于便利——锁的字节序由 `(name, version)` 排序与固定键顺序唯一确定
  （ADR-0019 D2），写锁必须逐字节可复现，不依赖时间戳、主机名、绝对路径。
- **C4**：ADR-0019 D4「锁文件与清单不一致时必须报错并提示重新解析，**不得静默改写锁文件**」——
  写锁必须是显式触发，任何读取路径（`--resolve` / `--fetch` / `--verify-lock` / 编译）都不得顺带写。
- **C5**：`matum.lock` 格式不变——不新增字段、不记依赖边、不升版本号（ADR-0019 C5：版本号是唯一
  演进开关，本 ADR 不动 `version = 1`）。
- **C6**：写入发生在编译驱动层（与 `resolve.c` / `depclosure.c` / `fetch.c` 同层），不进
  lexer/parser/IR；自举前端 `matumc.mtm` 不参与（ADR-0019 C1、ADR-0020 D2、ADR-0042 C6、ADR-0043 C6）。
- **C7**：诊断可定位（P-05）——写锁失败要给到「哪个依赖、哪个 source、哪一步（缺源码/缺锁条目/
  git 未缓存）」。

## 决策

**一句话**：新增 `--update-lock` 显式触发锁写入——以依赖闭包为写入单位，逐包复算 checksum 后按
`(name, version)` 字节序原子落盘；`name` 字段统一取包身份串；`--locked` 为「锁必须存在且与闭包一致」
的只读校验；`--frozen` 为「依赖解析以锁为唯一真相、不求解不获取」的冻结模式。`--resolve` / `--fetch` /
`--verify-lock` 保持只读，绝不顺带写锁。

### D1 写入单位与字节形态

- 写入单位 = **依赖闭包全集**（ADR-0043 D1 的闭包节点，含根清单直接依赖与全部传递依赖），不是
  直接依赖子集。
- 每个闭包节点 → 一个 `[[package]]` 块，四字段键顺序固定 `name` / `version` / `source` / `checksum`
  （ADR-0019 D2 逐字沿用）。
- 首行且仅一处 `version = 1`；条目按 `(name, version)` 的 UTF-8 字节序**升序**排列；块与块之间恰好
  一个空行；不接受注释（ADR-0019 D2 逐字沿用）。
- 写出的字节与 `--resolve` 闭包输出一一对应：闭包的 `id` → `name`、`version` → `version`、
  `source` → `source`、`checksum` → `checksum`；唯一差异是锁按序排列并带上 `version = 1` 头。
- `LockPackage.line` 是**只读**字段（供 `--verify-lock` 定位），写锁时不产出、不留空行痕迹。

### D2 `name` 字段映射（身份 → name）

ADR-0019 D2 写作时 `path:` / `git:` 依赖尚无包身份，其「name 为 Package 正式 ID（owner.name）」
只覆盖了 registry 情形。本 ADR 按 ADR-0043 D1 的「身份」定义补全 name 取值规则：

| 闭包节点来源 | `name` 取值 |
| --- | --- |
| `registry:` 引用（有 id 锚点，无论其清单是否存在） | 包 id（`owner.name`，与 ADR-0019 D2 一致） |
| `path:` / `git:` 有清单 | 清单 `id`（ADR-0043 D4 已强制身份校验通过） |
| `path:` / `git:` 无清单叶子 | spec 归一化串（`local:<rel>` / `git:<url>`，即 ADR-0043 D1 的叶子身份） |

- 无清单 `path:` / `git:` 叶子的 `name` 与其 `source` **同形**（`local:../math` 既是 name 又是 source），
  这是身份缺位下的既定冗余，见「负面」。
- **`--verify-lock` 匹配键不变**：仍按归一化 source 串匹配（`depverify.h` 现状），`name` 不参与匹配。
  本 ADR 冻结 `name` 的**写入值**，但不把 `name` 一致性强加进 verify 判定，避免破坏既有 44 条依赖
  用例（零改动回归）。是否收紧由复审触发条件 2 决定。

### D3 `source` 与 `checksum` 的写入值

- `source` 三型（ADR-0019 D3 逐字沿用）：
  - `local:<rel-path>`（与清单 `path:` 同形、去掉 scheme 后就是 rel-path）；
  - `registry:<package-id>`（不带版本约束）；
  - `git:<https-url>#<40 hex>`（rev 必须是完整 40 位 commit，不接受分支名/tag/短 rev）。
- `checksum` 按 ADR-0019 D3「源文件树规范化摘要」口径逐包复算（复用 `checksum.c`，TC-0032 已落地）。
- **checksum 计算前置条件**（源码必须就位，写锁是纯函数，不隐式联网）：
  - `path:` → 原地目录复算；
  - `registry:` → 镜像目录 `<root>/<id>/<ver>/` 复算（选定版本目录必须存在）；
  - `git:` → 必须在 `.matum/deps/` 缓存中（先 `--fetch` 落缓存）；未缓存时**报错**并提示
    `run --fetch first`，不自行 clone。

### D4 触发与原子写入（`--update-lock`）

- 新增 CLI：`--update-lock [<file>]`，缺省写 `<manifest 目录>/matum.lock`。**只有**该开关会写锁；
  `--resolve` / `--fetch` / `--verify-lock` 与编译路径在任何情况下都不写（C4）。
- 执行顺序：读 manifest → 闭包求解（ADR-0042 D4 + ADR-0043 D3 逐层贪心，锁优先）→ 逐包复算
  checksum（D3）→ 排序 → 原子落盘。
- **全量重写**：写出的锁 = 当前闭包全集的快照，不是与既有锁的增量合并。既有锁的旧条目若不在本次
  闭包中，一律不保留（锁不记历史、不记依赖边，ADR-0019 D2）。
- **原子写**：先写 `<file>.tmp-<pid>`，校验无误后 `rename` 覆盖（沿用 ADR-0020 D4 的原子性先例）；
  中途失败删除 tmp。`rename` 跨卷失败不降级为复制，直接报错。
- 任一依赖满足不了（约束不可满足 / 无候选 / git 未缓存 / checksum 算不出）→ 整体失败，**不产出
  半截锁文件**（tmp 已删，原锁不动）。

### D5 `--locked`（锁必须存在且一致，只读）

- 语义：编译或 `--verify-lock` 前做一次「锁与闭包一致」校验，等价于 `--verify-lock` 的闭包判定
  （ADR-0043 D7 的「缺条目 / 多余条目 / 版本不满足」三条）。
- 锁缺失 → 报 `no lock file present, run --update-lock first`。
- 锁存在但不一致 → 报 `lock file is out of date, run --update-lock`（沿用 ADR-0019 D4「不得静默
  改写」的立场），**不写锁**、不获取、不枚举候选。
- 锁存在且一致 → 放行，走既有锁优先路径（ADR-0042 D4 第 1 层）。

### D6 `--frozen`（锁为唯一真相，不求解不获取）

- 语义：依赖解析**只读锁**，不读 manifest 的 `dependencies` 做求解、不枚举 registry 候选、不 fetch、
  不 clone。import / 依赖源码定位完全由锁条目映射：`local:` → 原地、`registry:` → 镜像目录、
  `git:` → 缓存。
- 锁里缺某依赖（源码定位需要但无条目）→ 报 `no lock entry for '<id>'`，不求解兜底。
- 与 `--locked` 的边界：`--locked` 仍读 manifest 求解并与锁比对（允许 manifest 与锁在「同源、满足
  约束」下共存）；`--frozen` 完全跳过 manifest 依赖声明，锁说什么就是什么。`--frozen` 隐含
  `--locked` 的「锁必须存在」前提（缺锁同 D5 报错）。

### D7 诊断文案（新增四条，沿用既有文案不重定义）

| 情形 | 文案 |
| --- | --- |
| 锁缺失（`--locked` / `--frozen`） | `no lock file present, run --update-lock first` |
| 锁过期（`--locked`） | `lock file is out of date, run --update-lock` |
| git 依赖未缓存（写锁需 checksum） | `cannot compute checksum for '<id>': run --fetch first` |
| 缺锁条目（`--frozen`） | `no lock entry for '<id>'` |
| 约束不可满足 / 无候选 / `*` 无锁 / 无合法版本 / 环 / 同 id 多 source | 沿用 ADR-0042 D8 与 ADR-0043 D8 逐字不变 |

- 位置锚点：锁缺失/过期锚在 manifest 依赖行或 `matum.lock` 首行；缺锁条目锚在发起引用的清单行；
  与既有诊断定位规则（ADR-0042 D8、ADR-0043 D8）一致。

### D8 非目标

- HTTP/HTTPS registry、认证、私有仓库、签名、SBOM、漏洞扫描 → 非目标（ADR-0020 D7 延续）。
- 锁的**增量合并 / 保留历史条目 / 依赖边记录** → 非目标（D4 全量重写；ADR-0019 D2 不记依赖边）。
- 同一 id 多版本共存、按 source 分裂包实例 → 非目标（ADR-0043 D5 报错）。
- Workspace 统一版本策略、dev-dependencies / features / 依赖分组 → 非目标。
- 锁文件 `version = 1` 的升号（演进开关，未来变更才碰）。
- `--frozen` 的离线镜像下载、缓存预填充工具 → 非目标。
- 任何进入 `matumc.mtm` 自举前端的语法（C6）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 显式 `--update-lock` 全量重写 + `--locked` / `--frozen` 只读（本 ADR） | 只解禁一个口子；写锁是纯函数、逐字节可复现；既有只读 CLI 与 124 条依赖用例零改动；`name` 映射一次性补全 | 无清单叶子 name 与 source 冗余；git 依赖写锁前必须先 fetch；`--frozen` 的「锁说什么就是什么」可能让用户误以为能跳过 fetch | **采纳（已批准并落地 TC-0141）** |
| B 求解成功后自动写锁（`--resolve` 顺带落盘） | 用户少敲一个开关 | 违背 ADR-0019 D4「不得静默改写」；`--resolve` 变成有副作用的命令，可复现审计被破坏 | 否决 |
| C 锁写入采用增量合并（保留不在闭包的旧条目） | 理论上可支持多工作流共存 | 锁会积累与当前闭包无关的条目，`--verify-lock` 的「多余条目」判定立即与之一致性冲突；ADR-0019 D2 的锁是「依赖真相快照」，不是「累积台账」 | 否决 |
| D `--frozen` 也允许从缓存离线补齐缺失源码 | 离线体验完整 | 需要定义「缓存命中但锁无条目」的第二套匹配规则，与 D6「锁为唯一真相」正面冲突；把获取语义塞进只读开关 | 否决 |

## 理由

- **显式触发**是 C4 的直接推论。锁是「可复现构建的真相」，真相一旦能被任何读路径顺带改写，审计就
  失去意义。方案 B 被否正是因为它把「求解」与「落盘」耦合，破坏了 ADR-0042 D7 确立的「有锁 = 纯校验、
  无锁 = 纯函数」分工。
- **全量重写而非增量合并**：锁的语义是闭包快照（ADR-0019 D2「不记依赖边、依赖图由清单重建」），
  增量合并会制造「锁里存在闭包之外的条目」这一 `--verify-lock` 已判为错误的状态（方案 C 被否）。
- **`name` 映射补全而非修订 ADR-0019**：ADR-0043 D1 已把「身份」定义为三来源的统一概念；本 ADR 只是
  把「身份 → 锁 `name` 字段」的落盘规则写下，不触碰 ADR-0019 D2 对 registry 的既有示例（`owner.name`）。
  `path:` / `git:` 无清单叶子的 name 与 source 冗余是「无身份叶子」的固有代价，不额外发明一个
  伪 id 去填充。
- **checksum 前置条件（git 未缓存即报错）**：写锁必须是纯函数（ADR-0042 D7 分工原则），不能因
  `--update-lock` 偷偷联网而让「写锁」变成「取依赖」。要联网先 `--fetch`，再 `--update-lock`——
  两个动作、各自可判定，是 ADR-0020「fetch 只取不写锁、本 ADR 只写不取」的镜像对称。
- **可证伪**：若实现卡实测发现 `--update-lock` 在「有锁 + 显式范围」路径下与 `--resolve` 输出产生
  分歧（锁优先导致版本未随 manifest 范围更新），或 `--frozen` 因锁里 source 归一化与缓存键不一致而
  定位失败，按复审触发条件修订本 ADR，而不是在实现里打补丁。

## 后果

- **正面**：
  - 「机器可复现的真相」第一次由机器自己维护：`--update-lock` 产出与 `--resolve` 同源的锁字节，
    手工誊写、抄错、排序错、空行错全部消失。
  - T-16 ① 依赖链路闭环：清单 → spec 校验 → 求解 → 递归闭包 → 获取 → 校验和 → **写锁** →
    `--locked` / `--frozen` 只读复用，整个「只读 + 写回」周期可自动化。
  - `--locked` / `--frozen` 把「构建用的锁是不是真的在控制结果」从约定变成机器判定，可复现承诺
    （P-01）获得可观测的开关。
  - `name` 字段补全后，锁条目自身成为闭包身份的唯一权威记录，为后续「按 name 匹配」的收紧留出空间。
- **负面**：
  - 无清单 `path:` / `git:` 叶子的 `name` 与 `source` 同形，锁里出现字段冗余；若未来要求 name 严格
    唯一且不带 scheme，需新 ADR 收紧（复审 2）。
  - `--update-lock` 对 `git:` 依赖要求先 `--fetch`：写锁与取依赖被强制拆成两步，对「只想落个锁」的
    用户多一次操作；这与 ADR-0020「fetch 不写锁」的对称成本是刻意设计。
  - `--frozen` 的「锁说什么就是什么」可能让用户误以为能跳过 `--fetch`；锁只给 source 映射，不保证
    源码已在本地，缓存缺失时的报错延迟到编译/获取阶段才暴露。
  - 全量重写意味着「手动在锁里加的注释/备注」必然丢失（锁本就不接受注释，ADR-0019 D2），但若有人
    依赖锁文件的人读排布，重写会打乱。
- **中性 / 后续义务**：
  - 批准后需同步：`docs/adr/README.md`（索引 +0.1）、`docs/07-traceability.md` FR-29 行、
    `docs/plan/roadmap.md` T-16 ① 行（「锁写入待办」→ 已授权）、`docs/06-low-level-design.md` §7
    （新增三个 CLI 口径）。
  - 实现卡（批准后按 `AGENTS.md` §6.2 开卡，先红后绿）：**TC-0141**（`--update-lock` 写入 + D2 name
    映射 + 原子写；`--locked` / `--frozen` 判定；`lockfile.c` 增加写入函数 `lockfile_write`）。
  - `docs/plan/risks.md` 登记「无清单叶子 name/source 冗余」与「`--frozen` 缓存缺失延迟报错」两条
    风险（本 ADR 不预占 RISK 编号）。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 编译管线单向 | 否 | 写锁发生在编译驱动层，不进 lexer/parser/IR |
| I-02 `src/ir/` 平台无关 | 否 | 不触及 IR |
| I-03 语义解析只发生一次 | 否 | 身份与 checksum 只在驱动层计算一次 |
| I-04 外部汇编器与链接器 | 否 | 与目标码无关 |
| I-05 输出确定性（固定点） | 否 | 自举前端不读清单/锁（C6），stage1/stage2 不受影响 |
| I-06 每个特性有测试用例 | 是（需保证） | 实现卡须为 D1 字节形态、D2 name 映射、D3 git 未缓存报错、D4 原子写、D5/D6 四条新文案各配用例 |
| I-07 文档与实现一致 | 是（已保证） | 本 ADR 已 Accepted 且由 TC-0141 落地；CLI 契约见 `06-low-level-design.md` §7，追踪见 `07-traceability.md` FR-29 行 |
| I-08 受控文档版本锁 | 是 | 新文档 0.1；同步的索引/追踪文档 +0.1 |
| I-09 生成物不是事实源 | 否 | 锁是受控输入而非生成物 |
| I-10 契约变更先有 Accepted ADR | 是 | 本 ADR 即授权记录；批准前不得写实现 |
| I-11 FR 可追到设计/ADR/测试 | 是 | FR-29 行随实现落地同步 |
| I-12 平台相关代码只在 platform/backend | 是（已保证） | 原子替换封装为 `platform_rename_replace`，位于 `src/platform/platform.h` 与 Windows/Linux 平台实现 |

## 复审触发条件

1. `--update-lock` 在「有锁 + 显式范围」路径下与 `--resolve` 输出产生版本分歧（锁优先导致版本未随
   manifest 范围更新），且用户认为应「范围内自动升级」。
2. 出现要求「锁条目按 name 严格匹配（含 path:/git: 叶子）」的诉求，即无清单叶子的 name/source 冗余
   不可接受，触发 name 匹配收紧与无清单叶子收紧（ADR-0043 复审 3 的联动）。
3. 出现需要「锁保留闭包之外的历史条目」的工作流（多环境/多 profile 共存），触发增量合并 ADR。
4. 用户要求「`--frozen` 离线自动补缓存」，即只读开关需要内建获取能力（方案 D 复活路径）。
5. 锁文件 `version` 需要升号（新增字段 / 记依赖边 / 记 name 去重规则），触发 ADR-0019 C5 的演进链。

## 关联

- 需求：FR-29（四层代码组织模型，Package 分发与依赖，目标态）、P-01（确定性优先于便利）、
  P-05（诊断可定位）、P-06（不引入不必要依赖）
- 不变量：I-06、I-07、I-08、I-10、I-11、I-12
- 前置 ADR：ADR-0016（四层模型）、ADR-0018（清单格式）、ADR-0019（spec 与锁格式）、
  ADR-0020（获取编排）、ADR-0042（版本求解）、ADR-0043（递归闭包）
- 文档：`docs/plan/roadmap.md`（T-16 ① 最后一项）、`docs/06-low-level-design.md` §7、
  `docs/07-traceability.md` FR-29 行、`docs/plan/risks.md`
- 任务：T-16 ① 的收尾项（锁写入）；实现卡 TC-0141 已落地（配套 ADR-0046）

## 变更记录

| 版本 | 日期 | 变更 |
| --- | --- | --- |
| 0.1 | 2026-12-25 | 初稿：冻结写入单位与字节形态（D1）、name 字段映射（D2）、source/checksum 写入值与前置条件（D3）、`--update-lock` 触发与原子写（D4）、`--locked`（D5）、`--frozen`（D6）、诊断文案（D7）、非目标（D8）；状态 Proposed，待 funnyddq 批准 L3。 |
| 0.1 | 2026-12-25 | funnyddq 批准 L3，状态 Proposed → Accepted。版本保持 0.1（新文档首次提交前不 bump）。 |
| 0.2 | 2026-12-25 | TC-0141 落地：补实现进度、ADR-0046 叶子取值域消解与 `platform_rename_replace`（I-12）说明；frontmatter `status` 与正文 `Accepted` 对齐。 |
