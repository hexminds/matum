---
card_id: TC-0137
title: 依赖求解器（候选枚举 + 三层算法）与 `--resolve` 只读输出（ADR-0042 D3–D7）
level: L2
status: Done
owner: funnyddq
created: 2026-12-24
related_fr: [FR-29]
related_adr: [ADR-0042, ADR-0020, ADR-0019]
related_task: [TC-0034, TC-0035, TC-0036, TC-0136]
---

# TC-0137 依赖求解器与 `--resolve`

## 目标

落地 ADR-0042 的求解语义（不含写锁、不含依赖树递归）：

1. **候选枚举**（D3）：从本地 registry 镜像 `<root>/<id>/<ver>/` 枚举版本目录，按 UTF-8 字节序排序，非版本形状目录忽略。
2. **三层求解算法**（D4）：锁优先 → 约束求交 → 就高不就低。
3. **`*` 处置**（D5）：语义仍是「由锁钉住」，永不触发枚举；无锁报错且文案沿用 ADR-0020 D1。
4. **冲突与不可满足**（D6）：报错列出约束与候选；不做 major 自动提升、不做放宽。
5. **`--resolve` 只读输出**（D7）：打印每个依赖的 `id` / `version` / `source` / `checksum`，**不写任何文件**。
6. **`depverify` 扩展**：版本判定从「精确相等」升级为「锁中版本是否满足清单约束」；TC-0033 既有精确版本场景语义不变。

## 依据（原文引用）

- FR-29（`docs/03-requirements.md:72`）：「……每个落地切片另开 ADR/任务卡，验收须含：……固定点复验」
- ADR-0042 D3：「只有 `registry:` 来源存在多个候选：候选来自 registry 根目录下的 `<root>/<id>/<ver>/` 目录名」「只把形如 `MAJOR.MINOR.PATCH` 或 `MAJOR.MINOR.PATCH-<prerelease>` 的目录名视为候选；其它目录名（如 `latest/`、`tmp/`、`.cache/`）**视为非发布目录并忽略**，不报错」「枚举顺序固定为**目录名的 UTF-8 字节序升序**，不依赖 `readdir` 顺序」
- ADR-0042 D4：「**锁优先**：`matum.lock` 存在且含该 id 的条目 → 选定版本 = 锁条目的 `version`，**不做候选枚举**」「**约束求交**……逐个判定是否满足全部约束」「**择优**：可行集非空 → 取 SemVer 序**最大**者」「**不做任何隐式放宽**」
- ADR-0042 D5：「`*` 的语义不是「任意版本」，而是「**由锁钉住的那个版本**」」「**永不触发候选枚举**」
- ADR-0042 D6：「**不做 major 自动提升，不做「放宽到最近的可用版本」**」「**不得静默改写锁**」
- ADR-0042 D7：「求解器的输出是「id → 选定版本」的映射；每一项都可映射为一条锁条目……**本 ADR 不定义如何落盘**」
- ADR-0042 D8（诊断文案五条）：`version conflict for '<id>': constraints [...] have no common candidate` / `locked version '<v>' for '<id>' does not satisfy constraint '<c>'` / `no candidate version for '<id>' satisfies '<c>'` / `cannot resolve version '*' without a lock entry for '<id>'` / `no published version found for '<id>'`
- ADR-0020 D1（`docs/adr/0020-dependency-fetch-boundary-and-cache.md`）：「registry 根按优先级解析：`--registry <dir>` > `MATUM_REGISTRY` > 配置文件 `"registry_root"` > 默认 `<项目根>/registry`」「**`*` 必须由锁钉住**：无锁时遇到 `*` 直接报错 `cannot resolve version '*' without a lock entry for '<id>'`，不实现「列目录挑最大版本」」
- ADR-0020 D3：「取到源码后……**与锁比对**……**无锁条目的情形**：获取成功但锁里没有该条 → 打印 `fetched=... checksum=...`，**不写锁**」
- ADR-0019 D2（`docs/adr/0019-dependency-spec-and-lock-format.md`）：「锁文件与清单不一致（缺条目、多条目、版本不满足、`source` 不匹配）时，消费方必须报错并提示重新解析；**不得静默改写锁文件**」
- 01-charter P-01（`docs/01-charter.md:67`）：「同一源码 + 同一编译器版本 + 同一目标平台必须产出逐字节相同的汇编；任何引入目标内不确定性的改动（哈希序、时间戳、路径绝对化）不得合入」

## 变更级别与理由

L2：新增编译驱动层模块（`src/resolve.*`）、扩展 `src/depverify.*` 的判定语义、新增公开 CLI 选项 `--resolve`——跨模块且改公开契约，但依据已 Accepted 的 ADR-0042 实施；不改语言语义、不变量、IR 契约、后端接口，也不碰自举前端。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/01-charter.md（I-05 / I-06 / I-07 / I-08 / I-10、P-01 / P-05）
- [x] docs/03-requirements.md（FR-29）
- [x] docs/adr/0042-version-solving-semver-range.md（D3 / D4 / D5 / D6 / D7 / D8）
- [x] docs/adr/0019-dependency-spec-and-lock-format.md（D2 / D3 / D4）
- [x] docs/adr/0020-dependency-fetch-boundary-and-cache.md（D1 / D3 / D6）
- [x] src/fetch.c、src/fetch.h、src/depverify.c、src/depverify.h、src/lockfile.h、src/depspec.h、src/checksum.h、src/main.c
- [x] .ai/task-cards/TC-0136-semver-comparator-and-range-parse.md（接口约定）

## 允许改动的文件（白名单）

- src/resolve.c、src/resolve.h（新增）
- src/depverify.c、src/depverify.h
- src/main.c（新增 `--resolve` 分支）
- CMakeLists.txt（按现有风格追加 `src/resolve.c`）
- tests/deps/meta.json、tests/deps/test.py（在 TC-0136 骨架上追加用例）
- .ai/task-cards/TC-0137-dep-resolver-and-resolve-cli.md
- docs/plan/status.md、docs/07-traceability.md、docs/plan/roadmap.md、docs/09-operations.md（若新增 CLI 需写运维口径）

## 明确禁止

- **不得写 `matum.lock`**（ADR-0019 D5 / ADR-0020 D7）：`--resolve` 只打印，验收必须断言求解前后锁文件逐字节不变。
- 不得实现依赖树递归 / 传递依赖闭包（属另一 ADR）。
- 不得实现 HTTP/HTTPS registry、认证、签名、SBOM、Workspace 版本策略。
- 不得静默改写锁文件；不得放宽冲突（不自动 major 提升、不「放宽到最近可用」）。
- 不得让 `*` 触发候选枚举；不得为 `*` 改写 ADR-0020 D1 的既有文案。
- 不得改动 `matum.lock` 的字段集与排序规则。
- 不得引入第三方依赖（ADR-0042 C2 / P-06）。
- 不得改动 `src/ir/`、后端、`compiler/src/*.mtm`。
- 未经用户许可不得 `git commit` / `push` / 建分支。

## 实现要点

1. **候选枚举**（`src/resolve.c`）：`registry_root` 解析优先级沿用 ADR-0020 D1（`--registry` > `MATUM_REGISTRY` > 配置 `registry_root` > `<清单目录>/registry`）；枚举 `<root>/<id>/` 的一级子目录，用 TC-0136 的 `semver_parse` 判定是否版本形状，非版本形状**忽略不报错**；结果按**目录名 UTF-8 字节序**排序后返回（不依赖 `readdir` 顺序）。
2. **三层算法**（D4）：对清单每条 `registry:` 依赖——
   - 锁里有该 `source` 的条目 → 选定锁版本；再校验该版本是否满足清单约束，不满足按 D6 报「锁已过期」。
   - 锁里没有且约束是 `*` → 报 `cannot resolve version '*' without a lock entry for '<id>'`。
   - 锁里没有且是显式范围 → 枚举候选、逐个判定、取 SemVer 序最大者；可行集为空按 D6 报错。
3. **路径型与 git 型依赖**：`path:` / `git:` 的版本由被依赖方清单声明，是精确值，不参与枚举；本卡按其 spec 解析结果原样列为已选定（`source` 用 `depspec_source_key` 的归一化形式）。
4. **`--resolve` 输出契约**（可判定，逐条依赖一行 + 末尾汇总）：
   ```
   resolved=<alias> id=<owner.name> version=<v> source=<local:<rel>|registry:<id>|git:<url>> checksum=sha256:<hex>
   ...
   resolved=<n>
   ```
   - 锁优先路径的 `checksum` 取锁条目值；无锁求解路径的 `checksum` 按 ADR-0019 D3 口径用 `src/checksum.c` 复算。
   - `source` 用 `depspec_source_key()` 的归一化形式（与锁条目同形），**不**把版本约束或 rev 写进去。
   - 只打印，不落盘；退出码 0（有解）/ 1（报错）。
5. **诊断**（D8）：五条文案逐字实现，位置挂在清单依赖行（`ManifestDep.line`）或锁块起始行（`LockPackage.line`），走统一诊断出口。
6. **`depverify` 扩展**：把「锁中版本 == 清单精确版本」升级为「锁中版本满足清单约束（`*` 视为满足；精确版本要求相等；范围用 TC-0136 的匹配判定）」；TC-0033 既有精确版本用例的行为必须不变（仍报「版本不符」）。
7. **确定性**：同一清单 + 同一镜像目录 → 同一输出（逐字节）。候选枚举、择优、诊断里的候选列表顺序都必须稳定（诊断列候选时按版本序升序）。

## 测试计划（先于实现填写）

- 在 TC-0136 建的 `tests/deps/` 套件上追加（fixture 用临时目录造 registry 镜像：`<root>/<id>/<ver>/` 各放一个含 `matum.toml` 的小包）：

| 用例 | 断言要点 |
| --- | --- |
| `resolve_lock_priority` | 清单 `^1.2.3` + 锁 1.2.3 + 镜像含 1.9.0 → 选定 **1.2.3**（不枚举） |
| `resolve_star_uses_lock` | 清单 `registry:acme.json`（`*`）+ 锁 1.2.3 → 选定 1.2.3 |
| `resolve_star_without_lock` | 无锁 → stderr 含 `cannot resolve version '*' without a lock entry for 'acme.json'`，退出码非 0 |
| `resolve_caret_highest` | 无锁 + `^1.2.3`，镜像 1.2.3/1.2.9/1.9.0/2.0.0 → 选定 **1.9.0** |
| `resolve_conflict` | 无锁 + `^1.2.3`，镜像只有 2.0.0 → stderr 含 `no candidate version for 'acme.json' satisfies '^1.2.3'` |
| `resolve_lock_stale` | 锁 2.0.0 + 清单 `^1.2.3` → stderr 含 `locked version '2.0.0' for 'acme.json' does not satisfy constraint '^1.2.3'` |
| `resolve_no_published` | 镜像下无版本目录 → stderr 含 `no published version found for 'acme.json'` |
| `resolve_ignores_non_version_dirs` | 镜像含 `latest/`、`tmp/` → 不报错、不入选 |
| `resolve_deterministic_order` | 同一镜像连续两次 `--resolve` 输出逐字节相同 |
| `resolve_prerelease_not_selected` | 镜像含 `1.3.0-alpha`，清单 `^1.2.3` → 不选它（选 1.9.0 或报无解） |
| `resolve_writes_nothing` | 求解前后 `matum.lock` 与 `matum.toml` 逐字节不变（**本卡的关键安全断言**） |
| `depverify_accepts_range_lock` | 清单 `^1.2.3` + 锁 1.2.3 → `--verify-lock` 退出码 0 |
| `depverify_rejects_range_mismatch` | 清单 `^1.2.3` + 锁 2.0.0 → `--verify-lock` 报错，stderr 含 `does not satisfy constraint` |

- 红阶段命令：`.\test.ps1 -Category deps -NoReport`——TC-0137 的 13 条先红（`src/resolve.*` 不存在 / `--resolve` 未识别），记录失败数。
- 绿阶段命令：同上全绿；`.\test.ps1 -NoReport` 全量，记录通过数与失败数。
- 固定点：`.\bootstrap.ps1 -NoClean -Mode all`（L1 `stage1.asm == stage2.asm`、L2 12 模块固定点一致），记录 SHA256。

## 验收（可判定）

- [x] 红阶段：13 条新用例先失败（记录命令 + 失败数）。
- [x] 绿阶段：`.\test.ps1 -Category deps -NoReport` 全绿（记录命令 + 通过数）。
- [x] `.\test.ps1 -NoReport` 全量通过（记录命令 + 通过数 + 失败数）。
- [x] 锁优先成立：镜像里存在更高版本时，带锁构建仍选锁中版本（`resolve_lock_priority`）。
- [x] 就高不就低成立：无锁 + `^1.2.3` 在多候选下选 1.9.0（`resolve_caret_highest`）。
- [x] `*` 永不触发枚举：无锁时报错且文案与 ADR-0020 D1 逐字一致（`resolve_star_without_lock`）。
- [x] 五条诊断文案逐字命中，均带 `文件:行:`。
- [x] **求解不写任何文件**：求解前后 `matum.lock` / `matum.toml` 逐字节不变（`resolve_writes_nothing`）。
- [x] 输出确定性：两次 `--resolve` 输出逐字节相同（`resolve_deterministic_order`）。
- [x] TC-0033 既有 `--verify-lock` 用例不回归（精确版本场景语义不变）。
- [x] `.\verify.ps1` 全绿；文档门禁三项 0 error。
- [x] 固定点一致（记录 SHA256）。
- [x] 受控文档已 `--bump` 且本卡只升一轮。
- [x] 提示音：`done`。
- [x] DoD 任务级清单全部勾选。

## 需要同步的文档

- [x] `docs/07-traceability.md` FR-29 行：补「TC-0137 求解器与 `--resolve` 已落地」。
- [x] `docs/plan/roadmap.md` T-16 行：版本求解项改为「已落地（TC-0136/0137）」，并保留「传递依赖与锁写入未实现」。
- [x] `docs/plan/status.md`：写入实测数字与测量时间。
- [x] `docs/09-operations.md`：若 `--resolve` 对外可见，补一行用法口径。
- [x] `docs/plan/risks.md`：按 ADR-0042「负面后果」，登记「本地 registry 镜像可被写入 → 求解结果受环境影响」风险（新 RISK 编号，落地时分配）。
- [x] `docs/06-low-level-design.md`：若驱动层 CLI 契约表需要补 `--resolve`，同步（默认需要）。

## 实际改动 / 偏离项（完成后填写）

- 改动文件：`src/resolve.c`、`src/resolve.h`（新增）；`src/depverify.c`、`src/depverify.h`（版本判定升级为「锁版本满足清单约束」）；`src/main.c`（`--resolve` 分支）；`CMakeLists.txt`（追加 `src/resolve.c`）；`tests/deps/meta.json`、`tests/deps/test.py`（追加 13 条）；`tests/depspec/test.ps1`、`tests/depverify/test.ps1`、`tests/resolve/test.ps1`（`SkipCompiler="l2_stage3"` 标记）；`docs/06-low-level-design.md`（§7 `--resolve` 契约，0.45→0.46）、`docs/07-traceability.md`、`docs/plan/roadmap.md`、`docs/plan/status.md`（0.136→0.137）、`docs/09-operations.md`（0.11→0.12）、`docs/plan/risks.md`（RISK-19）。
- 红/绿证据：红阶段 13 条新用例先失败；绿阶段 `.\test.ps1 -Category deps -NoReport` 13/13，全量 `.\test.ps1 -NoReport` **538/538**（0 失败，2026-12-24 21:26:30）；L2 自举前端 `.\test.ps1 -Compiler bootstrap/l2_stage3.exe -NoReport` **449/449**（0 失败，resolve 13 条 + depspec 11 条范围 + depverify 2 条范围按 `SkipCompiler="l2_stage3"` 设计跳过）。
- 固定点：`.\bootstrap.ps1 -NoClean -Mode all` L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`）、L2 12 模块固定点一致。
- 提示音：`done`。
- 与 ADR-0042 的任何不符：无。
- 未解决问题：无。
