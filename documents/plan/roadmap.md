---
title: Matum 路线图
doc_id: ROADMAP
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-16
source_of_truth: true
---

# 路线图

本文件是**阶段、任务组与门禁**的唯一出处。运行数字（用例数、通过率）在 `plan/status.md`，不在此重复。

## 1. 阶段划分

| 阶段 | 主题 | 目标 | 状态 |
| --- | --- | --- | --- |
| M0 | 语言内核与自举 | 宿主前端可编译完整语言子集；自举前端可用；固定点一致 | 完成（截至 `b156b2a`） |
| M1 | 代码生成提纯 | AST → TAC → 汇编三层；后端 vtable；IR 可 dump | 基本完成，收口项见 T-05 |
| M2 | 治理与文档框架 | 受控文档、ADR、流程、运行时记录、门禁全链路可用 | 本批（T-01～T-04） |
| M3 | 可移植性与健壮性 | GAS 路径运行时验证；诊断质量；规模上限；环境自检 | 未开始 |
| M4 | 语言扩展 | 模块 `require`、`i128/u128`、浮点显式转换、IR 优化遍 | 未开始（每项需 ADR） |

## 2. 任务组

| ID | 任务 | 范围 | 依赖 | 状态 |
| --- | --- | --- | --- | --- |
| T-01 | 建立文档框架骨架 | `documents/00-index`～`09`、`adr/`、`plan/`、`process/`、`reference/` | — | 本批完成 |
| T-02 | 改造既有设计文档 | 补 frontmatter、索引登记、HTML 降级为历史副本 | T-01 | 本批完成 |
| T-03 | 建立运行时记录 | `.ai/`（任务卡、会话交接、缺陷台账） | T-01 | 本批完成 |
| T-04 | 门禁与验证入口 | `tools/check_docs.py`、`doc_version.py`、`gen_docs_site.py`、`notify.py`、`verify.ps1`、`.githooks/pre-commit` | T-01 | 本批完成 |
| T-05 | M1 收口：IR/后端改造入库 | 提交 `src/ir/`、`src/backend/x64_ir.*` 与文档同步 | — | 完成（`dac17c6`，2026-11-15） |
| T-06 | GAS 路径运行时验证 | 在 Linux 或 WSL/MinGW 跑通 `bootstrap` 之外的套件，或明确降级声明 | T-05 | 待办 |
| T-07 | 诊断质量提升 | 统一错误格式（文件:行: 原因），补齐缺失的行号定位 | — | 待办 |
| T-08 | 规模上限与内存审计 | `limits` 套件扩容；自举前端固定数组上限登记 | T-05 | 待办 |
| T-09 | 模块系统 `require` / 按符号 import | 需 ADR（L2）；涉及模块加载策略 | T-05 | 待办 |
| T-10 | CI 与远端 | 需 ADR；触发条件见 `09-operations.md` §5 | — | 未启动 |
| T-11 | 文档站点与索引增强 | 生成站点导航/搜索（当前仅目录） | T-04 | 待办（非阻塞） |
| T-12 | 里程碑文档审计 | 按 `process/ai-workflow.md` §9 逐项核对 | 每阶段末 | 周期任务 |

## 3. 执行顺序与范围边界

```
M2（T-01 → T-02 → T-03 → T-04）──▶ Gate G1
        │
        ▼
M1 收口（T-05）──▶ M3（T-06 / T-07 / T-08）──▶ Gate G2 ──▶ M4（T-09 …）
```

- **T-01～T-04 不改任何编译器代码**：只新增文档与工具；`build.ps1`/`test.ps1` 的可用性不得变化（`-Clean` 的目录保护属安全性修复，单独登记缺陷）。
- **T-05 只做"入库与文档同步"**：不顺手改语义。IR 改造的等价性由既有全量用例（数字见 `plan/status.md` §3）+ 固定点保证。
- **T-06 之前不得声称"跨平台支持"**：当前只能写"Windows 实测 + Linux 编译期验证"（RISK-02）。
- **T-09 之前不得在文档里把 `require` 写成可用**：`design/模块设计.md` 是草案（ADR-0005）。

## 4. 门禁

### G1：治理框架可用（M2）

- [x] `python tools/check_docs.py` 0 error，且 `--selftest` 通过（2026-11-15）
- [x] `python tools/doc_version.py --check` 无"未升版/连升两级"（2026-11-15；新增文件只校验初始 0.1，真实周期待首次提交后生效）
- [ ] `.\verify.ps1 -DocsOnly` 通过 —— 该入口要求工作区无代码改动；T-05 入库后不再受阻，但仍需在干净工作区上跑一次才算核对。受控文档门禁可拆成四条命令单独验证（`check_docs`／`--selftest`／`doc_version`／`gen_docs_site`），历次结果见 `plan/status.md` §4
- [x] 全量测试全绿（`.\test.ps1`，最近一次数字见 `plan/status.md` §3——用例数只在该文件写，避免过期）
- [x] 固定点一致（根 `bootstrap.ps1`，stage1/stage2 汇编 SHA256 相等，2026-11-15T14:25:11+08:00）
- [x] 所有既有文档已在 `00-index.md` 登记，无未登记文件
- [x] `AGENTS.md` 与 `process/` 无相互矛盾条目

### G2：可移植性与健壮性（M3）

- [ ] GAS 路径至少一套运行时用例通过（或明确写下"不支持"并更新 FR-20）
- [ ] `compile_error` 用例全部带行号断言
- [x] `limits` 套件覆盖到 5000 符号 / 5000 字面量（TC-0011，2026-11-16）：5000 结构体 / 枚举常量 / 全局变量 / 函数与 5000+5000 字面量成为常驻用例，由 `tests/limits/gen_scale.py` 生成；做规模探针时先撞上的是 BUG-011（大栈帧 AV），已由 TC-0010 修复
- [ ] 诊断格式统一（文件:行: 原因）

## 5. 风险与后续

风险登记见 `plan/risks.md`。任何新增任务必须先在本文件登记（含依赖与范围边界），再开任务卡；**未登记的任务不进入实现**（`process/ai-workflow.md` §3）。
