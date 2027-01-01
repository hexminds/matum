---
title: SemVer 与 matum.lock 改进计划
doc_id: PLAN-SEMVER-LOCK
version: 0.6
status: Draft
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# SemVer 与 `matum.lock` 改进计划

本文把 2026-12-25 对 `src/semver.{h,c}`、`src/resolve.c`、`src/lockfile.{h,c}`、`src/depverify.c` 审查发现的 **12 项改进点**收敛为可执行计划，供后续开卡（L1/L2）推进。

> 契约约束：第 8 项（预发布匹配作用域对齐 npm/cargo）属于对 [ADR-0042](../../adr/0042-version-solving-semver-range.md) 现行实现语义的显式收紧，动手实现前须先修订 ADR-0042 或补补充条款并获批准。其余 P0/P1/P2 项均不改变已批准的对外契约（第 3 项反而是补齐 ADR-0042 D8 已规定的诊断要求）。

---

## 1. 改进项总表（12 项）

| 编号 | 优先级 | 模块与位置 | 现状问题 | 目标改法 | 验收判据 |
| --- | --- | --- | --- | --- | --- |
| SL-01 | P0 | `src/semver.c`（`compare_ident`） | 用 `isdigit(*a)` 判定纯数字预发布段，导致 `1alpha`、`0rc1` 等以数字开头的混合段被误分类为纯数字段 | 新增 `is_all_digits(const char *s, size_t len)`，仅全字符为 `[0-9]` 才走数值比较；否则按字母段 ASCII 字典序比较且高于纯数字段 | `1.0.0-2 < 1.0.0-1alpha < 1.0.0-alpha`、`1.0.0-01 < 1.0.0-01a` 全通过 |
| SL-02 | P0 | `src/semver.c`（`parse_version_at`、`expand_caret_tilde`） | `major/minor/patch` 累加无溢出检查且直接强转 `unsigned`；未拒绝 `01.2.3` 等前导零；`^`/`~` 展开 `base + 1` 在 `UINT_MAX` 处会回绕 | 解析期拒绝前导零（如 `01`）与超出 `UINT_MAX` 的数值；`expand_caret_tilde` 检查 `base->major/minor == UINT_MAX` 并报错 | `01.2.3`、`999999999999.0.0`、`^4294967295.0.0` 均明确拒绝且不回绕 |
| SL-03 | P0 | `src/resolve.c`（`resolve_solve_registry`） | 违背 ADR-0042 D8：无可行候选、约束互斥与无合法版本时未列出已枚举候选清单（或被忽略的非版本目录） | 在 `no candidate version` 与 `version conflict` 错误中追加 `candidates: [v1, v2, ...]`；在 `no published version found` 中追加目录内可见条目 | 三类错误路径均包含完整且字节序确定（D3）的候选/目录列表 |
| SL-04 | P0 | `src/lockfile.c`、`src/manifest.c` | `lockfile.c` 调用 `manifest_valid_semver()`，而 `resolve.c`/`depverify.c` 调用 `semver_parse()`，双套校验器存在漂移风险 | 统一收敛到 `semver_parse()`（`manifest_valid_semver()` 内部直接转发或删除重复实现） | 全仓只有一份 SemVer 合法性校验实现；`manifest`/`lockfile`/`resolve`/`depverify` 对同一非法版本判定完全一致 |
| SL-05 | P1 | `src/resolve.c`（`resolve_lock_find`） | 仅返回首个同 `source` 锁条目；`depverify.c` 会拒绝重复 `source` 锁条目，两处口径不一致 | `resolve_lock_find` 改为检测重复 `source`（或通过输出参数报告歧义），与 `depverify.c` 统一报错 | 构造重复 `source` 的 `matum.lock` 时 `--resolve` 与 `--verify-lock` 均明确报错 |
| SL-06 | P1 | `src/resolve.c`（`CandidateList`） | `enumerate_candidates` 解析一次后丢弃，选择循环与 `semver_compare` 中反复对同一字符串调用 `semver_parse` | `CandidateList` 存 `{ char *name; SemVer ver; }`，枚举期只解析一次，后续全部用 `semver_range_matches` 与 `semver_compare` | 去除循环内 `semver_range_accepts_exact` 与重复 `semver_parse`；全部现有 resolver 用例保持通过 |
| SL-07 | P1 | `src/lockfile.c`（`lock_pkg_cmp`） | 仅按 `(name, version)` 排序，极端同 `(name, version)` 不同 `source` 时顺序依赖输入 | 增加第三排序键 `strcmp(x->source, y->source)` | 两次不同输入顺序写出的 `matum.lock` 逐字节一致 |
| SL-08 | P1 | `src/semver.c`（`semver_range_matches`）+ ADR-0042 | 现行按「分句内任一比较符含预发布即放行该分句内全部预发布」，与 npm/cargo 不同（如 `>=1.2.3-alpha.1,<2.0.0` 会匹配 `1.9.0-beta.1`） | **对齐 npm/cargo**：预发布候选 `M.m.p-pre` 仅当命中的分句中存在**同一 `(M, m, p)` 元组且带预发布标识**的比较符时才允许匹配 | `>=1.2.3-alpha.1,<2.0.0` 匹配 `1.2.3-alpha.2` 与 `1.2.3-beta.1`，**拒绝** `1.9.0-beta.1` 与 `1.2.4-alpha.1`；ADR-0042 同步修订 |
| SL-09 | P2 | `src/lockfile.c`（`lockfile_write`） | `tmp_path[1024]` 小于 `resolve.c`/`depverify.c` 的 `2048` | 统一路径缓冲上限到 `2048`（或抽公共常量 `MATUM_PATH_MAX`） | 长路径（>1024 且 <2048）下 `lockfile_write` 不再误报 `lock file path is too long` |
| SL-10 | P2 | `src/semver.c`（`compare_prerelease`） | 预发布单段 `>= 256` 字节时退化为整串 `strcmp`，且栈上拷贝 `abuf[256]/bbuf[256]` | 改为 `(const char *ptr, size_t len)` 切片直接比较，去掉栈缓冲与退化分支 | 超长预发布标识（>256 字节）下数字段与字母段比较仍严格符合 SemVer 2.0.0 |
| SL-11 | P2 | `src/lockfile.c`（`lockfile_write`）+ `src/platform/` | 已有 `fwrite`/`fclose` + 读回校验 + 原子 `rename`，但未做 `fflush` + `fsync`，极端掉电场景可能残留空文件 | 在平台层补可选 `platform_file_sync()`（Linux `fsync`、Windows `FlushFileBuffers`），写完校验前调用 | 正常写入与读回校验无回归；失败路径仍删除临时文件且不破坏原 `matum.lock` |
| SL-12 | P2 | `src/semver.c` / 测试矩阵 | `^0.0.0`、`^0.0.x`、`~0.0.x`、`=`、`||` 多分句交并及 `!=`/空格/逗号拒绝边界需系统化覆盖 | 补齐边界测试矩阵，并在 `semver.h` 注释中明确不支持的运算符（如 `!=`、部分版本、`+build`）与 ADR-0042 D1 对齐 | 新增边界用例全部通过，且在 `tests/resolve/` / `tests/depspec/` 可复现 |

---

## 2. 分阶段实施建议

| 阶段 | 包含条目 | 变更级别 | 说明 |
| --- | --- | --- | --- |
| **Phase 1：规范正确性与契约对齐** | SL-01、SL-02、SL-03、SL-04 | L1/L2（无新 ADR） | 修完 SemVer 比较/溢出/前导零 bug，补齐 ADR-0042 D8 要求的候选列表诊断，收敛双套 SemVer 校验器 |
| **Phase 2：预发布作用域定稿与求解稳健性** | SL-08（先修订 ADR-0042）、SL-05、SL-06、SL-07 | L2/L3 | 先升版 ADR-0042 冻结 npm/cargo 预发布匹配作用域，再实现 SL-08；同步修重复锁检测、单次解析与排序第三键 |
| **Phase 3：边界与持久化硬化** | SL-09、SL-10、SL-11、SL-12 | L1 | 统一路径缓冲、消除预发布长度退化、可选 `fsync`、补齐系统化边界测试 |

---

## 3. SL-08（对齐 npm/cargo 预发布作用域）精确规则

在 `semver_range_matches(const SemRange *r, const SemVer *v)` 中，对每个由 `||` 分隔的分句 `c`：

1. 若 `v` 是正式版（`v->prerelease == NULL`）：只需分句 `c` 中所有比较符都满足。
2. 若 `v` 是预发布版（`v->prerelease != NULL`）：分句 `c` 除了所有比较符都满足外，**还必须存在至少一个比较符 `cmp`** 同时满足：
   - `cmp->ver.prerelease != NULL`；
   - `cmp->ver.major == v->major && cmp->ver.minor == v->minor && cmp->ver.patch == v->patch`。
3. 正反例对照：
   - `>=1.2.3-alpha.1,<2.0.0`：
     - `1.2.3-alpha.2` → **匹配**（同元组 `1.2.3` 有预发布比较符）
     - `1.2.3-beta.1` → **匹配**（同元组 `1.2.3` 有预发布比较符）
     - `1.2.3` → **匹配**（正式版）
     - `1.2.4-alpha.1` → **不匹配**（元组 `1.2.4` 无预发布比较符）
     - `1.9.0-beta.1` → **不匹配**（元组 `1.9.0` 无预发布比较符）
   - `>=1.2.3-alpha.1,<2.0.0||>=1.9.0-alpha.1,<2.0.0`：
     - `1.9.0-beta.1` → **匹配**（由第二分句放行）

---

## 4. 风险与依赖

- **与 TC-0141（锁写入与 `--locked`/`--frozen`）协调**：SL-04、SL-07、SL-09、SL-11 都涉及 `src/lockfile.c`，若 TC-0141 正在并行改动 `lockfile.c`，应错开或合并在同一提交序列内，避免冲突。
- **测试基线**：每阶段完成后均须通过 `python tools/verify.py` 全量门禁（C11 + 文档门禁）。自举前端不参与 SemVer/锁求解（ADR-0042 C6）。

---

## 5. 执行状态（2026-12-25）

| 卡片 | 覆盖条目 | 状态 | 说明 |
| --- | --- | --- | --- |
| TC-0142 | SL-01、SL-02、SL-03、SL-04 | 已落地 | 混合段判定、前导零/溢出/回绕拒绝、D8 候选列表诊断、SemVer 校验器收敛到 `semver_parse()` |
| TC-0143 | SL-05、SL-06、SL-07 | 已落地 | 重复 `source` 锁口径统一、`CandidateList` 单次解析、`lock_pkg_cmp` 第三键 `source` |
| TC-0144 | SL-09、SL-10、SL-11、SL-12 | 已落地 | 路径缓冲统一 2048、切片比较消除 256 字节退化、`platform_file_sync()` + 锁校验前刷盘、边界测试矩阵与 `semver.h` 注释 |
| TC-0235 | SL-08 | 已落地 | ADR-0042 0.4（D2.1）获批后修改 `src/semver.c` `semver_range_matches` 为同 `||` 分句 + 同 `(M, m, p)` 预发布锚点；`resolve` R1～R5 与 `depverify` D1～D2 红→绿全过 |
| 另记 | BUG-046 | Fixed | `src/depclosure.c` `CL_VER_MAX=128` 曾静默截断超过 127 字节的合法版本；已由 TC-0145 将版本缓冲与 `CL_KEY_MAX` 对齐并在截断前诊断，同步修复 `src/resolve.c` 的 `out_version` 截断 |
