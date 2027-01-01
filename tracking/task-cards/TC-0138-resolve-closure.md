# ---
card_id: TC-0138
title: `--resolve` 依赖闭包化（传递依赖展开、逐层贪心求解、身份一致性校验）（ADR-0043 D1–D8）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0043, ADR-0042, ADR-0019, ADR-0020]
related_task: [T-16, TC-0137]
---

# TC-0138 `--resolve` 依赖闭包化

## 目标

落地 ADR-0043 的闭包语义，**只做 `--resolve` 一个 CLI**（ADR-0043 后果节拆卡建议①）：

1. **闭包展开**（D1/D2）：从根清单出发按**声明序 BFS 逐层展开**；依赖包源码树根的 `matum.toml` **可缺**（缺 → 叶子，身份沿用 spec 归一化串；有 → 身份以清单为准并强制一致性校验）。
2. **逐层求解**（D3）：第 n 层同层同 id 约束取交集；跨层新约束必须满足已选定版本，否则报闭包冲突，**不回溯**。
3. **身份一致性校验**（D4）：引用 id 与清单 id 不一致、清单 version 与选定版本不一致，各带清单行号报错。
4. **同 id 单 source**（D5）：同一包 id 在闭包内被不同 source 形态引用即报错。
5. **冲突来源行**（D6）：闭包冲突行之后追加 `required by <alias-or-id> (<file>:<line>), ...`。
6. **CLI 闭包化与兼容承诺**（D7）：`--resolve` 求解对象改为闭包全集，输出仍每包一行，末尾 `resolved=<n>` 计闭包总数；**闭包中全部依赖包都无清单时，输出与现状逐字节相同**。
7. **诊断文案**（D8）：新增四条文案逐字实现，ADR-0042 D8 五条文案逐字沿用。

**不做**（本卡边界）：`--fetch` 与 `--verify-lock` 的闭包化（ADR-0043 拆卡建议② → TC-0139）、锁写入（另开 ADR）、多版本共存、HTTP registry、回溯式求解。

## 依据（原文引用）

- FR-29（`docs/03-requirements.md:72`）：「……每个落地切片另开 ADR/任务卡，验收须含：……固定点复验」
- ADR-0043 D1：「**清单可选**，双态规则：依赖包源码树根**无** `matum.toml` → 视为**叶子**：无传递依赖、不做身份一致性校验，身份沿用 spec 归一化串（`registry:<id>` / `local:<rel>` / `git:<url>`），与现状完全一致」「依赖包源码树根**有** `matum.toml` → 身份以清单为准：包 id = 清单 `id`、版本 = 清单 `version`，并按 D4 强制一致性校验」
- ADR-0043 D2：「展开采用**声明序 BFS**」「**循环依赖报错**：展开时若发现某包身份已在当前 BFS 路径（祖先链）上，报 `circular dependency detected: <id1> -> <id2> -> ... -> <id1>`」
- ADR-0043 D3：「**同层内**同一 id 的多条约束立即取交集」「**跨层冲突报错、无回溯**」
- ADR-0043 D4：「**id 一致**（仅 `registry:` 引用——引用侧有 id 锚点）」「**version 一致**（三类来源通用）：清单 `version` 必须等于该包的选定版本」
- ADR-0043 D5：「同一包 id 在闭包内被两个**不同 source 形态**引用……报 `package '<id>' is resolved from multiple sources: '<s1>' vs '<s2>'`」
- ADR-0043 D6：「冲突行之后追加一行来源信息（单行、按展开序）：`required by <alias-or-id> (<file>:<line>), ...`」
- ADR-0043 D7：「**输出兼容承诺（可判定）**：闭包中全部依赖包都无清单（即全部为叶子）时，三种 CLI 的输出与本 ADR 落地前的现状**逐字节相同**」
- ADR-0043 D8（四条新文案 + 沿用 ADR-0042 五条）：见「实现要点」第 6 条
- ADR-0042 D4：「**锁优先** → **约束求交** → **就高不就低**」「**不做任何隐式放宽**」
- ADR-0019 D3：源树摘要口径（checksum 复算依据）
- 01-charter I-05（输出确定性）、I-06（每个特性有测试用例）、I-07（文档与实现一致）、P-01、P-05

## 变更级别与理由

L2：新增编译驱动层模块（`src/depclosure.*`）、改 `src/resolve.*` 的求解器签名（从「根清单的依赖数组」泛化为「任意约束成员 + 声明来源」）、改 `--resolve` 的公开输出契约（闭包全集）。依据已 Accepted 的 ADR-0043 实施；不改语言语义、不变量、IR 契约、后端接口，也不碰自举前端（ADR-0043 C6）。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/01-charter.md（I-05 / I-06 / I-07 / I-08 / I-10、P-01 / P-05）
- [x] docs/03-requirements.md（FR-29）
- [x] docs/adr/0043-dependency-tree-recursion.md（D1–D9 全文）
- [x] docs/adr/0042-version-solving-semver-range.md（D3 / D4 / D5 / D6 / D7 / D8）
- [x] docs/adr/0019-dependency-spec-and-lock-format.md（D1 / D2 / D3 / D4）
- [x] docs/adr/0020-dependency-fetch-boundary-and-cache.md（D1 / D2 / D3 / D6）
- [x] src/resolve.c、src/resolve.h、src/manifest.c、src/manifest.h、src/depspec.c、src/depverify.c、src/fetch.c、src/checksum.c、src/lockfile.h、src/utils.h、src/platform/platform.h、src/main.c
- [x] .ai/task-cards/TC-0137-dep-resolver-and-resolve-cli.md（求解器接口约定）
- [x] .ai/sessions/SESSION-20261224-02.md（上一轮交接：ADR-0043 起草与批准）

## 允许改动的文件（白名单）

- src/depclosure.c、src/depclosure.h（新增）
- src/resolve.c、src/resolve.h（求解器泛化 + 入口迁移）
- src/manifest.c、src/manifest.h（`id_line` / `version_line` 落到 Manifest 结构，供 D4 诊断定位）
- src/main.c（`--resolve` 改调闭包入口）
- CMakeLists.txt（追加 `src/depclosure.c`）
- tests/resolve/test.ps1、tests/resolve/meta.json、tests/resolve/**（新增闭包夹具）
- .ai/task-cards/TC-0138-resolve-closure.md
- docs/06-low-level-design.md、docs/07-traceability.md、docs/plan/roadmap.md、docs/plan/status.md、docs/09-operations.md、docs/plan/risks.md

## 明确禁止

- **不得写 `matum.lock`**（ADR-0019 D5 / ADR-0020 D7）：`--resolve` 只打印，验收必须断言求解前后锁文件逐字节不变。
- 不得实现 `--fetch` / `--verify-lock` 的闭包化（属 TC-0139）与锁写入（另开 ADR）。
- 不得回溯式求解、不得自动放宽冲突、不得让跨层冲突「自动改选」（ADR-0043 D3）。
- 不得为同一 id 拆分多个包实例（多版本共存属 ADR-0043 D9 非目标）。
- 不得改 ADR-0042 D8 五条既有文案与 ADR-0043 D8 四条新文案（逐字实现）。
- 不得引入第三方依赖（ADR-0043 C2 / P-06）。
- 不得改动 `src/ir/`、后端、`compiler/src/*.mtm`（ADR-0043 C6：自举前端不参与）。
- 不得改动既有 13 条 `resolve` 用例的断言（ADR-0043 D7 兼容承诺的回归证明）。
- 未经用户许可不得 `git commit` / `push` / 建分支。

## 实现要点

1. **闭包引擎**（`src/depclosure.c`）：工作队列按层推进，层内 `registry:` 依赖按 package_id 分组（同层汇合），层间按「包身份」复用已解节点。
2. **包身份**：有清单 → 清单 `id`；无清单 → spec 归一化串（`registry:<id>` / `local:<rel>` / `git:<url>`）。实例去重键 = 身份 + 来源目录（`path:` 相对路径以各自清单目录为基准，避免不同包的同名相对路径被误并）。
3. **定位源码树**：`registry:` → `<regroot>/<id>/<ver>/`（版本由求解器给出）；`path:` → 声明方清单目录 + 相对路径；`git:` → 已缓存工作树 `<base>/.matum/deps/git-<key>/`（缓存不存在视为叶子：`--resolve` 只读不获取）。
4. **读依赖包清单**：源码树根有 `matum.toml` → `manifest_parse`；其 `dependencies` 成为下一层约束来源；`[[module]]` 与本卡无关。
5. **D4 校验**：`registry:` 引用比对清单 `id`（必须等于引用 id）与清单 `version`（必须等于选定版本）；`path:` / `git:` 的选定版本不是 SemVer（`-` / commit），不参与 version 等值校验（见「偏离项」）。
6. **诊断**（D8 逐字）：
   - `circular dependency detected: <id1> -> <id2> -> ... -> <id1>`（报在发起引用的清单行）
   - `referenced package id '<ref>' does not match manifest id '<mid>' (<pkg>/matum.toml:<line>)`（报在被依赖包清单的 id 行）
   - `manifest version '<mv>' does not match resolved version '<rv>' for '<id>' (<pkg>/matum.toml:<line>)`（报在被依赖包清单的 version 行）
   - `package '<id>' is resolved from multiple sources: '<s1>' vs '<s2>'`（报在发起引用的清单行）
   - 闭包冲突沿用 ADR-0042 D8 的 `version conflict for '<id>': constraints [...] have no common candidate`，其后追加 `required by <alias-or-id> (<file>:<line>), ...`
7. **输出**：每包一行 `resolved=<alias-or-id> id=<id> version=<v> source=<key> checksum=<c>`；直接依赖行的 alias 用根清单别名，传递依赖行用引入方包 id；末尾 `resolved=<n>` 计闭包包数（仅成功时打印）。
8. **确定性**：展开序 = 声明序 BFS；候选枚举、择优、约束显示顺序全部稳定；同层冲突的约束串按首次出现顺序去重显示（求解仍按全集交集）。

## 测试计划（先于实现填写）

在 `tests/resolve/` 追加（既有 13 条断言零改动 = ADR-0043 D7 兼容承诺的回归证明）：

| 用例 | 类型 | 断言要点 |
| --- | --- | --- |
| `resolve/closure_transitive` | cli | 根 → `acme.app`（有清单）→ `acme.json`（叶子）：两行 + `resolved=2`；传递行 alias 位填引入方包 id |
| `resolve/closure_path_manifest` | cli | `path:` 依赖带清单：id/version 取清单值，传递依赖继续展开 |
| `resolve/closure_same_layer_merge` | cli | 同层两个包约束同一 id → 取交集（`^1.2.3` ∩ `~1.2.3` → 1.2.9），闭包 3 包 |
| `resolve/closure_circular` | compile_error | `circular dependency detected: acme.cyca -> acme.cycb -> acme.cyca` |
| `resolve/closure_id_mismatch` | compile_error | `referenced package id 'acme.wrongid' does not match manifest id 'acme.other' (...)` |
| `resolve/closure_version_mismatch` | compile_error | `manifest version '9.9.9' does not match resolved version '1.0.0' for 'acme.badver' (...)` |
| `resolve/closure_multi_source` | compile_error | `package 'acme.lib' is resolved from multiple sources: 'local:closure/lib' vs 'registry:acme.lib'` |
| `resolve/closure_cross_layer_conflict` | compile_error | 跨层冲突：`version conflict for 'acme.json': constraints [1.9.0, ^2.0.0] have no common candidate` + `required by ...` 来源行 |
| `resolve/closure_git_manifest` | cli | `git:` 依赖命中已缓存工作树 → 读其清单并继续展开 |

- 摘要常量：新增包树的摘要**按 ADR-0019 D3 口径独立复算**后写死（TC-0032 先例），不允许用被测实现自证；复算脚本先在既有 `acme.json/1.2.3` 上对齐已知常量 `e91e03f2…` 再用于新夹具。
- 红阶段命令：`.\test.ps1 -Category Resolve -NoReport`——新增用例先红（`--resolve` 不展开传递依赖），记录失败数。
- 绿阶段命令：`.\test.ps1 -Category Resolve -NoReport` 全绿；`.\test.ps1 -NoReport` 全量，记录通过数与失败数。
- 固定点：`.\bootstrap.ps1 -NoClean -Mode all`（L1 `stage1.asm == stage2.asm`、L2 12 模块固定点一致），记录 SHA256。

## 验收（可判定）

- [ ] 红阶段：新增用例先失败（记录命令 + 失败数）。
- [ ] 绿阶段：`.\test.ps1 -Category Resolve -NoReport` 全绿（记录命令 + 通过数）。
- [ ] `.\test.ps1 -NoReport` 全量通过（记录命令 + 通过数 + 失败数）。
- [ ] 既有 13 条 `resolve` 用例断言零改动且全绿（ADR-0043 D7 兼容承诺）。
- [ ] 闭包展开：传递依赖进入闭包并出现在输出中（`closure_transitive`）。
- [ ] 同层汇合：约束取交集而非各自求解（`closure_same_layer_merge`）。
- [ ] 跨层冲突报错且不回溯改选（`closure_cross_layer_conflict`）。
- [ ] 四条新诊断文案逐字命中，均带 `文件:行:`（D8）。
- [ ] 环检测报错（`closure_circular`）。
- [ ] 身份一致性两条校验生效（`closure_id_mismatch` / `closure_version_mismatch`）。
- [ ] 同 id 多 source 报错（`closure_multi_source`）。
- [ ] **求解不写任何文件**：求解前后 `matum.lock` / `matum.toml` 逐字节不变（既有 `resolve/writes_nothing` 仍绿）。
- [ ] 输出确定性：两次 `--resolve` 输出逐字节相同。
- [ ] `.\verify.ps1` 全绿；文档门禁三项 0 error。
- [ ] 固定点一致（记录 SHA256）。
- [ ] 受控文档已 `--bump` 且本卡只升一轮。
- [ ] 提示音：`done`。
- [ ] DoD 任务级清单全部勾选。

## 需要同步的文档

- [ ] `docs/06-low-level-design.md` §7：`--resolve` 契约改闭包口径。
- [ ] `docs/07-traceability.md` FR-29 行：补「TC-0138 `--resolve` 闭包化已落地」。
- [ ] `docs/plan/roadmap.md` T-16 行：传递依赖项改为「`--resolve` 侧已落地（TC-0138），`--fetch`/`--verify-lock` 侧待 TC-0139」。
- [ ] `docs/plan/status.md`：写入实测数字与测量时间。
- [ ] `docs/09-operations.md`：`--resolve` 用法口径补闭包说明。
- [ ] `docs/plan/risks.md`：按 ADR-0043「负面后果」登记「无清单叶子绕过身份校验」「跨层冲突依赖声明顺序」两条风险（新 RISK 编号）。
- [ ] `docs/adr/0043-dependency-tree-recursion.md`：实现落地回填（状态段与后果节）。

## 实际改动 / 偏离项（完成后填写）

已实现闭包引擎与求解器泛化，接入 --resolve；补充闭包夹具与诊断测试。

验证：Resolve 22/22，统一验证 547/547，x64_os 因缺少 Tatum 工具跳过。bootstrap -NoClean -Mode all 退出码 0，L1 与 L2 固定点一致。L1 stage1/stage2 SHA256 为 14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047。红阶段结果未在现有交接中找到，无法独立确认。
