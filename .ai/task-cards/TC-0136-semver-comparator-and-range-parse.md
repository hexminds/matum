---
card_id: TC-0136
title: SemVer 比较器与版本范围表达式解析（ADR-0042 D1/D2）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-24
related_fr: [FR-29]
related_adr: [ADR-0042, ADR-0019, ADR-0020]
related_task: [TC-0031, TC-0033, TC-0137]
---

# TC-0136 SemVer 比较器与版本范围表达式解析

## 目标

落地 ADR-0042 的前两块语义底座，为后续求解器（TC-0137）提供可测的纯函数：

1. **SemVer 解析与比较**（ADR-0042 D2）：严格三段式 `MAJOR.MINOR.PATCH` + 可选 `-prerelease`，实现 SemVer 2.0.0 优先级比较（含预发布版低于同号正式版、预发布标识符逐段比较）。
2. **范围表达式解析与匹配**（ADR-0042 D1）：支持 `^` `~` `>=` `>` `<=` `<` `=` 与 `||`，按 ADR 展开表判定匹配；`+build` 与部分版本（如 `1.2`）一律拒绝。
3. 把 `src/depspec.c` 的 `version-req` 从「裸字符串」升级为「原文 + 可选已解析范围」，但**既有 `depspec_print` 输出契约保持不变**（TC-0031 断言不回归）。

本卡**不做**候选枚举、不做求解、不写锁、不改 `matum.lock` 格式——那是 TC-0137 与另一 ADR 的范围。

## 依据（原文引用）

- FR-29（`docs/03-requirements.md:72`）：「四层代码组织模型（Package / Module / Namespace / Symbol）**目标态**：Package 分发与依赖（清单/锁/版本/Workspace）……**当前状态：未实现**（`07-traceability.md` 标「缺口」，T-16 待办）。本行仅确立目标与验收方向，不得据此宣称可用。每个落地切片另开 ADR/任务卡，验收须含：……固定点复验」
- ADR-0042 D1（`docs/adr/0042-version-solving-semver-range.md`）：「`req := "*" | comparator-set`；`comparator-set := comparator ( "||" comparator-set )*`；`comparator := op? semver`；`op := "^" | "~" | ">=" | ">" | "<=" | "<" | "="`」「裸 `semver` 等价于 `=`」「整条 spec 仍为 ASCII、**不含空格**」「**只接受完整三段式**：不解析 `>=1.2` 这类部分版本」「**不接受 `+build` 元数据**」
- ADR-0042 D1 展开表：「`^1.2.3` ≡ `>=1.2.3, <2.0.0`；`^0.2.3` ≡ `>=0.2.3, <0.3.0`；`^0.0.3` ≡ `=0.0.3`」「`~1.2.3` ≡ `>=1.2.3, <1.3.0`」
- ADR-0042 D2：「采用 SemVer 2.0.0 的优先级规则……预发布版**低于**同 `MAJOR.MINOR.PATCH` 的正式版……纯数字段按数值比较且**低于**字母段；字母段按 ASCII 字典序；段数少的在前」
- ADR-0042 约束 C2：「P-06『不引入不必要依赖』——编译器本体只用 C11 + 平台 API，SemVer 比较器必须自写，不得引入 semver 库」
- ADR-0042 约束 C6：「求解发生在编译驱动层……不进入 lexer/parser/IR；自举前端 `matumc.mtm` 不参与」
- ADR-0019 D1（`docs/adr/0019-dependency-spec-and-lock-format.md`）：「`version-req := "*" | semver`」「`registry:` 省略 `@version-req` 等价于 `*`」
- 01-charter I-06（`docs/01-charter.md:85`）：「每个语言特性必须有测试用例；`compile_error` 用例必须断言诊断文案片段，不接受『只看退出码』」
- 01-charter P-05（`:71`）：「每条编译错误至少给出文件、行号与可执行的原因描述」

## 变更级别与理由

L2：新增编译驱动层模块（`src/semver.*`）、扩展 `src/depspec.*` 的公开解析契约（新增范围语法）、新增公开 CLI 行为面（`--check-specs` 现在接受范围写法）——跨模块且改公开契约，但依据已 Accepted 的 ADR-0042 实施；不改语言语义、不变量、IR 契约、后端接口，也不碰自举前端（不触 I-05 双前端）。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/01-charter.md（I-01 / I-03 / I-05 / I-06 / I-07 / I-08 / I-10 / I-12、P-01 / P-05 / P-06）
- [x] docs/03-requirements.md（FR-29）
- [x] docs/adr/0042-version-solving-semver-range.md（D1 / D2 / D8 / 约束 C2、C6、C7）
- [x] docs/adr/0019-dependency-spec-and-lock-format.md（D1 / D2）
- [x] docs/adr/0020-dependency-fetch-boundary-and-cache.md（D1）
- [x] docs/process/task-card.md、docs/process/tdd-policy.md
- [x] src/depspec.c、src/depspec.h、src/manifest.h、src/lockfile.h
- [x] tests/freestanding/test.py（Python 套件写法与 fixture 风格）、tests/modules/meta.json

## 允许改动的文件（白名单）

- src/semver.c、src/semver.h（新增）
- src/depspec.c、src/depspec.h
- CMakeLists.txt（按现有源文件列表风格追加 `src/semver.c`）
- tests/deps/meta.json、tests/deps/test.py（新增套件；本卡先建骨架与 TC-0136 用例，TC-0137 在同套件追加）
- .ai/task-cards/TC-0136-semver-comparator-and-range-parse.md
- docs/plan/status.md、docs/07-traceability.md、docs/plan/roadmap.md（同步实施状态与数字）

## 明确禁止

- 不得引入任何第三方 semver 库或新依赖（ADR-0042 C2 / P-06）。
- 不得改动 `matum.lock` 的字段集、键序与排序规则（ADR-0019 D2）——本卡不碰锁文件。
- 不得实现候选枚举、依赖求解、冲突消解、锁写入（分别属 TC-0137 与后续 ADR）。
- 不得改变 `*` 的语义与 ADR-0020 D1 的既有文案（`cannot resolve version '*' without a lock entry for '<id>'`）。
- 不得改动 `depspec_print` / `lockfile_print` / `manifest_print` 的输出契约（TC-0030/0031 的断言依赖它们）。
- 不得改动 `src/ir/`、后端、`compiler/src/*.mtm`（自举前端）与任何语言语义。
- 不得为通过测试而放宽断言或跳过套件；不得手改 `tests/test_reports/results.json`。
- 未经用户许可不得 `git commit` / `push` / 建分支。

## 实现要点

1. **数据结构**（`src/semver.h`）：
   - `SemVer { unsigned major, minor, patch; char *prerelease; }`（`prerelease` 为 `NULL` 表示正式版）。
   - `SemComparator { char op; SemVer ver; }`；`SemRange { SemComparator *clauses; int clause_count; ... }`——范围表示为「若干分句（`||` 分隔），每分句含若干比较符（交集）」。
   - 解析结果与原文分开保存：诊断回显用原文（`semver_range_source`），匹配用结构体。
2. **比较器**（`semver_compare`）：按 D2 逐条实现；预发布段逐段比较，数字段按数值且低于字母段，字母段按 ASCII 序，段数少者在前；`+build` 在解析阶段即被拒绝，不进入比较。
3. **范围解析**（`semver_range_parse`）：先按 `||` 切分，再按比较符逐个解析；`^` / `~` 在解析期展开为比较符对（不拼字符串，直接生成区间），`^0.0.3` 展开为单条 `=`。
4. **匹配**（`semver_range_matches`）：分句之间取并、分句内取交；比较符语义 `=` / `>=` / `>` / `<=` / `<`。
5. **预发布匹配口径（本卡写死，TC-0137 依赖它）**：候选版本带预发布标识时，只有当约束中**存在带预发布标识的比较符**才可能匹配；因此 `^1.2.3` 不匹配 `1.3.0-alpha`，而 `>=1.3.0-alpha,<1.3.0` 匹配 `1.3.0-alpha`。
6. **`src/depspec.c` 接入**：`DepSpec` 增加 `SemRange range; int has_range;`（`has_range` 为 0 表示原样字符串或 `*`）；`depspec_parse` 在原有语法校验通过后**追加**范围解析，失败按既有文案形状报 `invalid dependency spec '<spec>' for alias '<alias>': <detail>`（沿用 `src/depspec.h` 现有注释里的形状，`<detail>` 写清原因：部分版本 / `+build` / 非法比较符 / 缺版本号）。
7. **不变量保持**：`depspec_print` 仍打印 `version=<原文>`（省略时 `*`），TC-0031 的既有断言不变；新语法只在「解析与匹配」层生效，打印层看不到区别。
8. **错误路径**：范围解析失败一律走统一诊断出口（带 `文件:行:`，行号取自 `ManifestDep.line`），不许 `printf` 到 stdout。

## 测试计划（先于实现填写）

- 新增套件 `tests/deps/`（Python 版，需要目录/文件 fixture）：`meta.json` 含 `zh-Hans-CN` / `en` / `order`；`test.py` 参照 `tests/freestanding/test.py` 的 `record()` / `run_cmd()` 风格，`COMPILER` 取 `MATUM_COMPILER` 环境变量（默认 `build/matumc.exe`），以支持 L2 双前端复验。
- 本卡用例（均为 `run` 型断言或 `compile_error` 型断言）：

| 用例 | 断言要点 |
| --- | --- |
| `semver_parse_basic` | `1.2.3`、`1.2.3-alpha.1`、`1.2.3-alpha.1.2` 解析成功；`1.2` / `1.2.3+build` / `1.2.x` 解析失败 |
| `semver_compare_order` | `1.2.3 < 1.10.0 < 2.0.0`；`1.3.0-alpha < 1.3.0-alpha.1 < 1.3.0-alpha.2 < 1.3.0` |
| `range_caret_major` | `^1.2.3` 匹配 `1.2.3`、`1.9.9`，不匹配 `2.0.0`、`1.2.2` |
| `range_caret_zero` | `^0.2.3` 匹配 `0.2.9`，不匹配 `0.3.0`；`^0.0.3` 只匹配 `0.0.3` |
| `range_tilde` | `~1.2.3` 匹配 `1.2.9`，不匹配 `1.3.0` |
| `range_union` | `^1.0.0\|\|^2.0.0` 匹配 `2.1.0` 与 `1.5.0` |
| `range_intersection` | `>=1.2.0,<2.0.0` 匹配 `1.5.0`，不匹配 `2.0.0` |
| `range_prerelease_rule` | `^1.2.3` 不匹配 `1.3.0-alpha`；`>=1.3.0-alpha,<1.3.0` 匹配 `1.3.0-alpha` |
| `spec_accept_range` | `--check-specs` 接受 `registry:acme.json@^1.2.3`，输出 `version=^1.2.3` |
| `spec_reject_range_syntax` | `registry:acme.json@>=1.2` 报 `invalid dependency spec` 且带 `文件:行:` |
| `spec_star_unchanged` | `registry:acme.json`（省略版本）仍打印 `version=*`，不报错 |

- 红阶段命令：`.\test.ps1 -Category deps -NoReport`——预期失败（`src/semver.*` 不存在，套件整体红），记录失败数。
- 绿阶段命令：同一命令全绿；再跑 `.\test.ps1 -NoReport` 全量，记录通过数与失败数（**基线以本卡开工时现跑一次全量为准**，不引用历史数字）。
- 双前端复验：`$env:MATUM_COMPILER="bootstrap\l2_stage3.exe"; python tests\deps\test.py`——本卡只涉及编译驱动层，自举前端不读清单，预期**不适用**；若 L2 路径确实涉及，再按 I-05 补一条用例并在卡内说明。

## 验收（可判定）

- [ ] 红阶段：先写用例并看到失败（记录命令 + 失败数）。
- [ ] 绿阶段：`.\test.ps1 -Category deps -NoReport` 全绿（记录命令 + 通过数）。
- [ ] `.\test.ps1 -NoReport` 全量通过（记录命令 + 通过数 + 失败数）。
- [ ] 上表 11 条用例逐条命中，断言校验**具体值**（版本号、匹配与否），不接受 `assert not null` 式空断言。
- [ ] 非法范围的诊断为 `invalid dependency spec '<spec>' for alias '<alias>': <detail>` 且带 `文件:行:`（I-06、P-05）。
- [ ] `*` 语义与 ADR-0020 D1 文案逐字不变；TC-0031 既有断言全部通过。
- [ ] `depspec_print` / `lockfile_print` / `manifest_print` 输出契约不变（TC-0030/0031 回归）。
- [ ] 未引入第三方依赖：`git diff` 中无新增外部库，`docs/04-tech-selection.md` 无需变更。
- [ ] `.\verify.ps1` 全绿（含构建与全量测试）；文档门禁三项 0 error。
- [ ] `.\bootstrap.ps1 -NoClean -Mode all` 固定点一致（本卡不改代码生成，stage1/stage2 SHA256 应与基线逐字节相同——记录实测值）。
- [ ] 受控文档已 `--bump` 且本卡只升一轮（`docs/plan/status.md`、`docs/07-traceability.md`、`docs/plan/roadmap.md`）。
- [ ] 提示音：`done`（`python tools/notify.py --type done`）。
- [ ] DoD 任务级清单全部勾选。

## 需要同步的文档

- [ ] `docs/07-traceability.md` FR-29 行：补「TC-0136 SemVer 比较器与范围解析已落地」。
- [ ] `docs/plan/roadmap.md` T-16 行：更新版本求解的实现进度。
- [ ] `docs/plan/status.md`：写入实测数字与测量时间（唯一允许写运行数字的地方）。
- [ ] `docs/06-low-level-design.md`：若新增模块影响驱动层职责说明，须同步（本卡默认不需要）。

## 实际改动 / 偏离项（完成后填写）

<改动文件清单；红/绿证据；版本升级清单；提示音；与 ADR-0042 的任何不符；未解决问题；无则写「无」。>

---

# 附：给 TC-0137 的接口约定

TC-0136 结束时必须对 TC-0137 提供下列可调用接口（名字可微调，但语义不得变）：

- `int semver_parse(const char *text, SemVer *out)`；`int semver_compare(const SemVer *a, const SemVer *b)`。
- `int semver_range_parse(const char *text, SemRange *out, char *detail, size_t detail_cap)`；`int semver_range_matches(const SemRange *r, const SemVer *v)`。
- `int semver_range_accepts_exact(const SemRange *r, const char *exact_version)`——供 `depverify` 判断锁中版本是否满足清单约束（TC-0137 用）。