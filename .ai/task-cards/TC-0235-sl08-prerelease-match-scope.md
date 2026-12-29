---
task_id: TC-0235
title: SL-08 SemVer 预发布匹配作用域对齐 npm/cargo（NP-08，ADR-0042 修订 + src/semver.c）
level: L2
status: Done
created: 2026-12-29T21:00:00+08:00
owner: funnyddq
related: NP-08, SL-08, FR-29, T-16, ADR-0042, TC-0136, TC-0137, TC-0142, TC-0143, TC-0144
---

# TC-0235 — SL-08 SemVer 预发布匹配作用域对齐 npm/cargo

> **状态说明**：用户于 2026-12-29 批准 ADR-0042 0.4 修订（批准原句：「批准，按这 7 条用例先改 src/semver.c」），本卡由 `Draft` 转 `Confirmed`，按 §7 五要素方案与 §8 测试计划实施（先写红用例、再改实现、再同步文档）。

## 1. 背景与目标

`docs/plan/semver-lock-improvement-plan.md` 的 12 项改进中 11 项已由 `TC-0142`～`TC-0144` 落地，仅 **SL-08**（`NP-08`）因需要先修订已 `Accepted` 的 `ADR-0042` 而暂缓。当前 `src/semver.c:349` `semver_range_matches` 按**分句级** `has_pre` 放行预发布版：只要命中的 `||` 分句内有任一比较符带预发布标识，该分句内任意 `(M, m, p)` 的预发布候选都可匹配。实测（HEAD `98c3adf`，2026-12-29）：

- manifest 写 `registry:acme.pre@>=1.2.9-alpha<2.0.0`，候选为 `1.2.9`、`1.3.0-alpha` → 现行解析选中 `1.3.0-alpha`（`1.2.9-alpha` 比较符把 `1.3.0-alpha` 放行了）。

目标：按 `docs/plan/semver-lock-improvement-plan.md` §3 的精确规则收紧预发布匹配作用域，使候选预发布版 `M.m.p-pre` 仅在**命中的同一 `||` 分句**内、且存在**同一 `(M, m, p)` 元组且带预发布标识**的比较符时才可匹配；同步修订 `ADR-0042`（0.3→0.4）并补齐 `resolve` / `depverify` 回归用例。不改 D1 语法、D2 比较序、D3 候选枚举、D4～D8 求解与诊断契约、锁格式、CLI、IR 与自举前端。

**输入语法注意**：`docs/plan/semver-lock-improvement-plan.md` §3 用逗号写作 `>=1.2.3-alpha.1,<2.0.0`，那是展开记号；`semver_range_parse` 实际输入为比较符直接串联（**无逗号**），如 `>=1.2.3-alpha.1<2.0.0`（`, ` 只出现在 `--check-specs` 的 `expanded=` 输出与文档）。测试 manifest 必须用无逗号的实际语法；诊断回显 `version_req` 原文。

## 2. 依据（原文引用）

- `docs/plan/next-phase-plan.md` §4 NP-08：「按 [semver-lock-improvement-plan.md](./semver-lock-improvement-plan.md) §3 精确规则修改 `src/semver.c` 的 `semver_range_matches`：预发布候选仅在同分句存在同 `(M, m, p)` 预发布比较符时匹配；同步更新文档与测试。」验收：「`>=1.2.3-alpha.1,<2.0.0` 匹配 `1.2.3-alpha.2`/`1.2.3-beta.1`/`1.2.3`，拒绝 `1.2.4-alpha.1`/`1.9.0-beta.1`；多 `||` 分句按分句独立判定；`.\verify.ps1` 全绿。」
- `docs/plan/semver-lock-improvement-plan.md` §3：对每个 `||` 分句 `c`：① 正式版候选（`v->prerelease == NULL`）只需分句全部比较符满足；② 预发布候选（`v->prerelease != NULL`）除全部比较符满足外，**还必须存在至少一个比较符 `cmp`** 满足 `cmp->ver.prerelease != NULL` 且 `cmp->ver.major/minor/patch == v->major/minor/patch`；③ 反例：`>=1.2.3-alpha.1,<2.0.0` 拒绝 `1.2.4-alpha.1`/`1.9.0-beta.1`，`>=1.2.3-alpha.1,<2.0.0||>=1.9.0-alpha.1,<2.0.0` 匹配 `1.9.0-beta.1`。
- `docs/plan/semver-lock-improvement-plan.md` 开篇：「SL-08（预发布匹配作用域对齐 npm/cargo）属于对 ADR-0042 现行实现语义的显式收紧，动手实现前须先修订 ADR-0042 或补补充条款并获批准。」
- `docs/adr/0042-version-solving-semver-range.md`（0.3，Accepted）：D2「预发布版低于同 `MAJOR.MINOR.PATCH` 的正式版」；备选 C「否决：只借用运算符集合，不引入 npm 的预发布匹配与范围合并规则」；理由「预发布版默认不参与匹配……需要预发布时显式写出」；复审触发条件 3「……或要求 npm 的预发布匹配规则」；C6「自举前端 `matumc.mtm` 不参与」；C3 确定性。
- `docs/03-requirements.md` FR-29：「四层代码组织模型……目标态：Package 分发与依赖（清单/锁/版本/Workspace）……每个落地切片另开 ADR/任务卡」；`AGENTS.md` §6.2（L2 需任务卡 + ADR）、§9.1（受控文档 +0.1、禁连升两级）。

## 3. 变更级别与理由

L2（按 `next-phase-plan.md` NP-08 定级）：改动限于 C11 编译驱动层 `src/semver.c/h`、`tests/resolve` 与 `tests/depverify` 回归、ADR-0042 修订与计划/追踪文档；不改语言语法、CLI、IR、锁格式、预置库、自举前端与固定点（ADR-0042 C6）。由于它是**已 Accepted 的 `ADR-0042` 语义契约的显式收紧**（ADR-0042 复审触发条件 3 的预期修订），ADR-0042 修订版必须经用户明确批准后方可动实现代码；批准前本卡保持 `Draft`。

## 4. 加载的上下文

- [x] `AGENTS.md`、`docs/process/task-card.md`、`.ai/task-cards/README.md`
- [x] `docs/03-requirements.md`（FR-29）、`docs/07-traceability.md`（FR-29 行）
- [x] `docs/adr/0042-version-solving-semver-range.md`（D1～D9、备选方案 C、理由、复审触发条件 3、不变量合规、变更记录）
- [x] `docs/plan/semver-lock-improvement-plan.md`（§1 SL-08、§3 精确规则、§4、§5 执行状态）
- [x] `docs/plan/next-phase-plan.md`（§4 NP-08）、`docs/plan/status.md`、`docs/plan/development-log.md`
- [x] `docs/adr/README.md`、`docs/00-index.md`（ADR-0042 登记条目）
- [x] `src/semver.h`、`src/semver.c`（`semver_range_matches`、`semver_range_accepts_exact`、`semver_range_parse`、`semver_range_expand`）、`src/resolve.c`（候选枚举与可行集择优）、`src/depverify.c`（锁版本约束校验）、`src/depclosure.c`、`src/depspec.c`
- [x] `tests/resolve/test.py`、`tests/resolve/{prerelease,sl01_*,sl10_*}.toml`、`tests/resolve/registry/acme.pre/*`、`tests/depspec/test.py`、`tests/depverify/test.py`、`tests/depverify/range_{ok,mismatch}.*`、`tests/scripts/test_runner.py`、`tools/test.py`
- [x] `.ai/task-cards/TC-0142-semver-validity-and-diagnostics.md`、`TC-0181-c4-local-escape-analysis.md`、`TC-0234-fix-bug093-bug099.md`

## 5. 允许改动的文件（白名单）

- `docs/adr/0042-version-solving-semver-range.md`：`version` 0.3→0.4；补充预发布匹配作用域规范条款（同一 `||` 分句 + 同 `(M, m, p)` 预发布比较符），并同步「理由」预发布条目、「备选方案」C 行、「复审触发条件」第 3 条与「变更记录」0.4 行
- `src/semver.c`：`semver_range_matches` 按 §3 规则收紧（仅此函数及必要的静态辅助函数）
- `src/semver.h`：仅更新 `semver_range_matches` 的注释说明（不改签名与 API）
- `tests/resolve/registry/acme.prerange/<ver>/a.txt`（新增夹具包：`1.2.3`、`1.2.3-alpha.1`、`1.2.3-alpha.2`、`1.2.3-beta.1`、`1.2.4-alpha.1`、`1.9.0-beta.1`）
- `tests/resolve/sl08_*.toml`（新增 manifest）与 `tests/resolve/test.py`（仅追加 SL-08 用例，既有期望零改动）
- `tests/depverify/sl08_*.toml`、`tests/depverify/sl08_*.lock`（新增夹具）与 `tests/depverify/test.py`（仅追加 SL-08 用例，沿用既有 range 用例的 `SkipCompiler: l2_stage3`）
- `docs/plan/semver-lock-improvement-plan.md`：`version` 0.3→0.4（§5 SL-08 行由「暂缓/未实施」更新为「已落地（TC-0235）」）
- `docs/plan/next-phase-plan.md`：`version` 0.17→0.18（NP-08 行标完成并引用 TC-0235）
- `docs/07-traceability.md`：`version` 0.109→0.110（FR-29 行补 ADR-0042 修订与 TC-0235 用例/实现说明）
- `docs/adr/README.md`（0.51→0.52）、`docs/00-index.md`（0.65→0.66）：ADR-0042 条目同步 0.4 修订说明
- `docs/plan/status.md`（0.194→0.195）、`docs/plan/development-log.md`（0.16→0.17）：记录本卡实测与红/绿证据
- `.ai/task-cards/TC-0235-sl08-prerelease-match-scope.md`、`.ai/sessions/SESSION-20261229-24.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`（后三份由 `tools/gen_ai_index.py` 生成）、`.ai/bug-log.md`（仅当实测发现新缺陷时追加）

## 6. 明确禁止

- 未获用户明确批准 ADR-0042 修订前，不得修改 `src/semver.c` / `src/semver.h` 实现，不得先把本卡转 `Confirmed`
- 不改 ADR-0042 D1 版本约束语法/运算符/字符集、D2 比较序、D3 候选枚举顺序、D4 求解三层算法、D5 `*` 处置、D6 冲突与不可满足文案、D7 锁分工、D8 诊断文案
- 不改 `matum.lock` 格式、CLI 参数、IR 契约、`compiler/src/` 自举前端、`src/ir/`、`src/backend/`、`src/platform/`
- 不引入第三方 SemVer 库（ADR-0042 C2）；不改 `tests/resolve/prerelease.toml` 的既有期望与 `acme.pre` / 既有 registry 目录（避免 checksum 漂移）
- 不删改、不放宽既有测试断言；不给既有用例新增或放宽 `SkipCompiler`；不把新行为写成无条件跳过预发布（必须保留同分句同元组预发布正例）
- 不顺手扩大到 npm/cargo 其他语义（范围合并、范围排序、`^0.x` 展开变更、部分版本等）
- 未经用户明确许可不得 `git commit` / `git push`

## 7. 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `docs/adr/0042-version-solving-semver-range.md`（0.3→0.4）：在决策区新增/补齐「预发布匹配作用域」规范条款：对每个 `||` 分句独立判定；正式版候选仅需该分句全部比较符满足；预发布候选除全部比较符满足外，还需该分句至少存在一个比较符满足「`cmp->ver.prerelease != NULL` 且 `cmp->ver.major/minor/patch == v->major/minor/patch`」；同步改写「理由」预发布条目、备选方案 C 行（改为「仅采纳 npm/cargo 的预发布作用域规则（SL-08），不引入范围合并等其余 npm 语义」）、复审触发条件 3（改为与超出 SL-08 的 npm 语义/其他契约修订相关）、变更记录追加 0.4 行；状态维持 Accepted。
   - `src/semver.c`：重写 `semver_range_matches` 分句循环，把分句级 `has_pre` 换成「同分句同元组预发布比较符」判定（新增静态辅助 `same_tuple` 或内联三元比较；不分配内存、不改其他函数）。
   - `src/semver.h`：更新 `semver_range_matches` 注释，明确同分句 + 同 `(M, m, p)` 预发布比较符规则（函数签名不变）。
   - `tests/resolve/`：新增夹具包 `tests/resolve/registry/acme.prerange/`（六个版本目录，各含固定内容 `a.txt`）与 `sl08_scope_*.toml` manifest；`test.py` 追加 5 条用例（见 §8）。
   - `tests/depverify/`：新增 2 组 `sl08_lock_*.toml` / `.lock` 夹具与 `test.py` 2 条 `--verify-lock` 用例（`SkipCompiler: l2_stage3`）。
   - `docs/plan/`、`docs/07-traceability.md`、`docs/adr/README.md`、`docs/00-index.md`：按 §5 升版同步。
2. **技术取向**：
   - 只改 `semver_range_matches` 判定，复用 `cmp_matches`/`semver_compare`；`semver_range_accepts_exact` 继续委托它，`resolve` / `depverify` / `depclosure` 自动共享新语义。目标伪码：
     ```
     for clause c: all=1; has_same_tuple_pre=0
       for cmp in c: if !cmp_matches(cmp,v): all=0; break
         if v->prerelease && cmp->ver.prerelease && same_tuple(cmp->ver,v): has_same_tuple_pre=1
       if all && (!v->prerelease || has_same_tuple_pre): return 1
     ```
     `same_tuple` 只比 `major/minor/patch`；`||` 分句独立，不命中继续后续分句；无分配、无全局状态（C3）。
3. **兼容性与影响面**：仅「收紧」——正式版候选不变，预发布候选仅异元组误放行场景由匹配变不匹配。现有夹具均不受影响：`prerelease.toml`（`^1.2.3`→`1.2.9`）、`sl01_*`/`sl10_long_prerelease_accept`（比较符与候选同 `1.0.0` 元组）、`depverify/range_ok`（`^1.2.3` 锁 `1.2.3`）。既有用户锁若以 A 元组预发布比较符放行 B 元组预发布锁版本，升级后将报 `locked version ... does not satisfy constraint ...`（预期收紧，写入 ADR 后果与 status；不提供自动迁移）。不触及 `src/ir/`、`compiler/`、`src/platform/`、CLI、锁格式、预置库；自举前端不参与（C6），L2 固定点不变，无需 `--bootstrap`。
4. **被否决方案与理由**：
   - **否决 A**：维持分句级 `has_pre`——`>=1.2.3-alpha.1<2.0.0` 仍选 `1.9.0-beta.1`，直接违反 SL-08。
   - **否决 B**：全局「任一预发布比较符放行所有预发布」——更宽松，丢失分句独立与元组约束。
   - **否决 C**：只允许正式版、拒绝全部预发布——破坏同元组预发布正例（`>=1.2.3-alpha.1<1.2.3` 应选 `1.2.3-beta.1`），不符合 npm/cargo 规则。
   - **否决 D**：只在 `resolve.c` 候选过滤处加限制——`depverify`/`depclosure` 仍按旧语义，制造两套口径（违反 I-07）。
   - **否决 E**：顺带引入完整 npm/cargo 范围语义（范围合并、排序、`^0.x` 变更）——超出 NP-08 且侵入 D1 已冻结语法，须另开 ADR。
5. **验证方式与期望值来源**：
   - 改前基线（2026-12-29，HEAD `98c3adf`）：`python3 tools/test.py --compiler build/release/matumc -c resolve,depspec,depverify` → **100/100 PASS**（resolve 39、depspec 44、depverify 17）。行为探针：`registry:acme.pre@>=1.2.9-alpha<2.0.0` 当前选中 `1.3.0-alpha`（旧 `has_pre` 放行）；新规则应拒绝 `1.3.0-alpha` 并选 `1.2.9`。
   - 红阶段：新增 R1/R3/R5 与 D2 在旧实现下失败（见 §8 表）；绿阶段：新增全过、相关套件合计 107/107，`python3 tools/verify.py --force` → `VERIFY OK`，`doc_version --check` 与 `gen_ai_index --check` 通过。
   - 期望值来源：规则与正反例来自 `semver-lock-improvement-plan.md` §3 与 NP-08 验收；诊断文案来自 ADR-0042 D8 与既有 `resolve/conflict`、`depverify/range_mismatch` 格式；候选列表来自 `format_candidates`（UTF-8 字节序升序，逗号+空格）。

## 8. 测试计划（先于实现填写）

**新增夹具**

- `tests/resolve/registry/acme.prerange/<ver>/a.txt`：版本目录 `1.2.3`、`1.2.3-alpha.1`、`1.2.3-alpha.2`、`1.2.3-beta.1`、`1.2.4-alpha.1`、`1.9.0-beta.1`（每个目录只放内容固定的 `a.txt`，如 `prerange <ver>`；目录/内容固定后不改，checksum 由实跑回填）。
- 新增 manifests（`dependencies` 行均为第 5 行，语法无逗号）：
  - `tests/resolve/sl08_scope_same_tuple_winner.toml`：`registry:acme.prerange@>=1.2.3-alpha.1<2.0.0`
  - `tests/resolve/sl08_scope_same_tuple_prerelease.toml`：`registry:acme.prerange@>=1.2.3-alpha.1<1.2.3`
  - `tests/resolve/sl08_scope_other_tuple_no_candidate.toml`：`registry:acme.prerange@>=1.2.5-alpha.1<2.0.0`
  - `tests/resolve/sl08_scope_union_clause.toml`：`registry:acme.prerange@>=1.2.3-alpha.1<1.3.0||>=1.9.0-alpha.1<2.0.0`
  - `tests/resolve/sl08_scope_caret_prerelease.toml`：`registry:acme.prerange@^1.2.3-alpha.1`
  - `tests/depverify/sl08_lock_same_tuple.toml`：alias `pre` → `registry:acme.prerange@>=1.2.3-alpha.1<1.2.3`；配对 `sl08_lock_same_tuple.lock` 钉 `1.2.3-beta.1`（source `registry:acme.prerange`，checksum 沿用 `tests/depverify/range_ok.lock` 的占位风格）
  - `tests/depverify/sl08_lock_other_tuple.toml`：alias `pre` → `registry:acme.prerange@>=1.2.3-alpha.1<2.0.0`；配对 `sl08_lock_other_tuple.lock` 钉 `1.9.0-beta.1`

**用例矩阵（`tests/resolve/test.py` 与 `tests/depverify/test.py` 追加）**

| 编号 | 用例名 | 输入 / 命令参数 | 规则点 | 改前（红预期） | 改后（绿期望） |
| --- | --- | --- | --- | --- | --- |
| R1 | `resolve/sl08_scope_same_tuple_winner` | `--manifest tests/resolve/sl08_scope_same_tuple_winner.toml --resolve --registry tests/resolve/registry` | 宽范围下拒绝异元组预发布，同元组预发布不越级，正式版按序胜出 | 选中 `1.9.0-beta.1`（旧 `has_pre` 放行）→ 与期望不符 FAIL | `resolved=json id=acme.prerange version=1.2.3 source=registry:acme.prerange checksum=sha256:<实算>` + `resolved=1` |
| R2 | `resolve/sl08_scope_same_tuple_prerelease` | `--manifest .../sl08_scope_same_tuple_prerelease.toml --resolve --registry tests/resolve/registry` | 同元组预发布正例：`1.2.3-alpha.2` 与 `1.2.3-beta.1` 均匹配，取高者 | 通过（回归保护，防实现误拒全部预发布） | `version=1.2.3-beta.1` + `resolved=1` |
| R3 | `resolve/sl08_scope_other_tuple_no_candidate` | `--manifest .../sl08_scope_other_tuple_no_candidate.toml --resolve --registry tests/resolve/registry` | 无同元组预发布锚点时无可行候选（异元组 `1.9.0-beta.1` 数值满足也不得放行） | 成功解析 `1.9.0-beta.1`（非错误）→ 期望 compile_error，FAIL | `tests/resolve/sl08_scope_other_tuple_no_candidate.toml:5: error: no candidate version for 'acme.prerange' satisfies '>=1.2.5-alpha.1<2.0.0'; candidates: [1.2.3, 1.2.3-alpha.1, 1.2.3-alpha.2, 1.2.3-beta.1, 1.2.4-alpha.1, 1.9.0-beta.1]` |
| R4 | `resolve/sl08_scope_union_clause` | `--manifest .../sl08_scope_union_clause.toml --resolve --registry tests/resolve/registry` | `\|\|` 分句独立：第二分句 `1.9.0-alpha.1` 同元组锚点放行 `1.9.0-beta.1` | 通过（回归保护；错误实现若只看全局/首分句会 FAIL） | `version=1.9.0-beta.1` + `resolved=1` |
| R5 | `resolve/sl08_scope_caret_prerelease` | `--manifest .../sl08_scope_caret_prerelease.toml --resolve --registry tests/resolve/registry` | `^` 展开路径：`^1.2.3-alpha.1` → `>=1.2.3-alpha.1,<2.0.0`，仍拒绝 `1.9.0-beta.1`/`1.2.4-alpha.1`，选正式版 `1.2.3` | 选中 `1.9.0-beta.1` → FAIL | `version=1.2.3` + `resolved=1` |
| D1 | `depverify/sl08_lock_same_tuple_ok` | `--manifest tests/depverify/sl08_lock_same_tuple.toml --verify-lock tests/depverify/sl08_lock_same_tuple.lock` | `semver_range_accepts_exact` 正例：同元组预发布锁版本满足约束 | 通过（回归保护） | `dep=pre source=registry:acme.prerange version=1.2.3-beta.1` + `verified=1` |
| D2 | `depverify/sl08_lock_other_tuple_rejected` | `--manifest tests/depverify/sl08_lock_other_tuple.toml --verify-lock tests/depverify/sl08_lock_other_tuple.lock` | `semver_range_accepts_exact` 收紧：异元组预发布锁版本不再满足约束 | 通过锁校验（非错误）→ 期望 compile_error，FAIL | `tests/depverify/sl08_lock_other_tuple.toml:5: error: locked version '1.9.0-beta.1' for 'acme.prerange' does not satisfy constraint '>=1.2.3-alpha.1<2.0.0'` |

> 说明：D1/D2 在 `tests/depverify/test.py` 中按既有 `range_ok` / `range_mismatch` 写法加 `"SkipCompiler": "l2_stage3"`（L2 不参与版本求解/范围校验，ADR-0042 C6）；`resolve` 套件本身对 L2 整套跳过，不需要逐条标记。checksum 字段以夹具创建后 `--resolve` 实跑输出回填，并在验收时核对与夹具树一致。

**红 / 绿命令**

- 红：`python3 tools/test.py --compiler build/release/matumc -c resolve` → R1/R3/R5 FAIL（R2/R4 PASS）；`python3 tools/test.py --compiler build/release/matumc -c depverify` → D2 FAIL（D1 PASS）；记录实际失败输出。
- 绿：`python3 tools/test.py --compiler build/release/matumc -c resolve,depspec,depverify` → 全绿（基线 100 + 新增 7 = **107/107**）；`python3 tools/verify.py --force` → `VERIFY OK`。

## 9. 验收标准（可判定）

- [ ] **A1 前置门禁（ADR 修订获批）**：`docs/adr/0042-version-solving-semver-range.md` 0.3→0.4 修订完成并经用户明确批准；条款包含「同分句 + 同 `(M, m, p)` 预发布比较符锚点、`||` 分句独立」完整规则、正反例；「理由」预发布条目、备选方案 C 行、复审触发条件 3、变更记录 0.4 行均已同步（全文不再残留「否决 npm 预发布匹配」「需要预发布时显式写出」等与新规则冲突的旧口径）；ADR 状态仍为 Accepted。未获批前本卡保持 Draft，`src/semver.c` 零改动。
- [ ] **A2 实现边界**：仅 `src/semver.c` 的 `semver_range_matches`（及必要静态辅助）与 `src/semver.h` 注释变化；公开函数签名、D1/D2/D3/D4～D8 行为、诊断文案、CLI、锁格式零变化；`semver_range_accepts_exact` 仍委托 `semver_range_matches`，全仓无第二套匹配实现（`grep -n "semver_range_matches\|has_pre" src/` 核对）。
- [ ] **A3 resolve 行为矩阵**：R1～R5 全部通过（R1/R3/R5 真实经历红→绿）；R1 选 `1.2.3`、R2 选 `1.2.3-beta.1`、R3 报 `no candidate version ... candidates: [1.2.3, 1.2.3-alpha.1, 1.2.3-alpha.2, 1.2.3-beta.1, 1.2.4-alpha.1, 1.9.0-beta.1]`、R4 选 `1.9.0-beta.1`、R5 选 `1.2.3`；既有 `resolve/sl08` 外的 `prerelease_not_selected` 仍输出 `version=1.2.9`。
- [ ] **A4 depverify 行为矩阵**：D1 报 `verified=1` 且列出 `1.2.3-beta.1`；D2 报 `sl08_lock_other_tuple.toml:5: error: locked version '1.9.0-beta.1' for 'acme.prerange' does not satisfy constraint '>=1.2.3-alpha.1<2.0.0'`（D2 真实经历红→绿）；新用例带 `SkipCompiler: l2_stage3` 且既有 `range_ok`/`range_mismatch` 期望与断言零改动。
- [ ] **A5 回归与全量门禁**：`python3 tools/test.py --compiler build/release/matumc -c resolve,depspec,depverify` → **107/107 PASS**（基线 100/100 无回归）；`python3 tools/verify.py --force` → `VERIFY OK`（C11 全量 0 Failed、文档门禁 0 error；记录命令输出的真实通过数/耗时）。本卡不参与 L2 自举，不要求 `--bootstrap`；若额外执行应仍为 `VERIFY OK` 且 L2 12 模块固定点哈希不变。
- [ ] **A6 夹具与既有资产稳定**：`tests/resolve/registry/acme.prerange` 仅含 6 个版本目录与固定 `a.txt`；未修改 `acme.pre`/`acme.json` 等既有 registry 目录、未改 `tests/resolve/prerelease.toml`、未删改任何既有测试断言或 `SkipCompiler`。
- [ ] **A7 文档同步与版本锁**：受控文档各只升一轮且实改实升：ADR-0042 0.4、`semver-lock-improvement-plan.md` 0.4（§5 SL-08 状态「已落地（TC-0235）」）、`next-phase-plan.md` 0.18（NP-08 标完成）、`07-traceability.md` 0.110（FR-29 行同步）、`adr/README.md` 0.52 与 `00-index.md` 0.66（ADR-0042 修订说明）、`status.md` 0.195 与 `development-log.md` 0.17（红/绿实测与行为变更记录）；`python3 tools/doc_version.py --check` 通过。
- [ ] **A8 索引、记录与红线**：`python3 tools/gen_ai_index.py` 更新 `.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`；`SESSION-20261229-24.md`（≤8 KB）写明红/绿命令、通过数、未验证面（Windows/Linux 宿主未实跑，逻辑为平台无关 C 驱动代码；L2 不参与）；`git diff --name-only` 全部落在 §5 白名单内；未改不变量/`src/ir/`/`compiler/src/`；未引入第三方依赖；未 commit/push。
- [ ] **A9 提示音与 DoD**：收口发 `python3 tools/notify.py --type done`；DoD 任务级清单全部勾选。

## 10. 需要同步的文档

- [ ] `docs/adr/0042-version-solving-semver-range.md` 0.3→0.4（决策条款 + 理由 + 备选 C + 复审触发条件 3 + 变更记录）
- [ ] `docs/plan/semver-lock-improvement-plan.md` 0.3→0.4（§5 SL-08 行状态）
- [ ] `docs/plan/next-phase-plan.md` 0.17→0.18（NP-08 标完成）
- [ ] `docs/07-traceability.md` 0.109→0.110（FR-29 行）
- [ ] `docs/adr/README.md` 0.51→0.52、`docs/00-index.md` 0.65→0.66（ADR-0042 条目）
- [ ] `docs/plan/status.md` 0.194→0.195、`docs/plan/development-log.md` 0.16→0.17
- [ ] `.ai/sessions/SESSION-20261229-24.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`

## 11. 实际改动 / 偏离项（完成后填写）

- 改动：`src/semver.c`（`semver_same_tuple` + `semver_range_matches`）、`src/semver.h` 注释、`acme.prerange` 夹具、`sl08_*` 清单/锁及 `resolve`/`depverify` 7 用例；5 份受控文档已升版。
- 验证（silverfox）：红 `59/63`（R1/R3/R5/D2 失败）→ 绿 `107/107` → `verify.py --force` **870/870 PASS**（`VERIFY OK`）。
- 备注：Windows/Linux 未实机跑（纯 C 驱动）；L2 不参与；仅改远程工作区，未 commit/push。
