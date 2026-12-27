---
card_id: TC-0195
title: 统一 Python 最低版本门槛（hook 版本过滤 + doctor 假阳性 + 文档矛盾 + 分平台环境表）
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
completed: 2026-12-28
related_adr: [ADR-0010]
related_task: [TC-0194]
---

# TC-0195 Python 最低版本门槛统一

## 目标

消除「Python 最低版本」在四处文档/脚本互相矛盾、且 `doctor.py` 给出假阳性的现状，建立单一事实源：**构建、测试、自举、文档门禁统一要求 Python ≥ 3.10**。根因事件：2026-12-28 提交 TC-0194 时 `.githooks/pre-commit` 选中本机 `python`=2.7.17（Homebrew python@2）跑含中文脚本，SyntaxError 崩溃；排查中发现全量测试 `test.py` 用了 PEP 604 `X | None`（3.10+），而 `doctor.py` 仍按 `>=3.8` 判绿。

## 依据（原文引用）

- `.githooks/pre-commit:18-28` 与 `.githooks/commit-msg:16-26`：候选 `python python3 py`，探测仅 `python -c 'import sys'`——py2.7 也能过 `import sys`，无版本门槛。
- `tools/doctor.py:79`：`py_ok = sys.version_info >= (3, 8)`——实证 3.8 跑 `test.py` import 即 `TypeError: unsupported operand type(s) for |: 'type' and 'NoneType'`（2026-12-28 本机 3.8.12 实测）。
- `docs/04-tech-selection.md:48`：「Python ≥ 3.8（本机 3.13）…文档门禁与站点生成 | **构建与测试不受影响**」——两处错误：①门槛 3.8 实证不成立；②「构建与测试不受影响」假（`tools/test.py`/`verify.py`/`bootstrap.py`/`build.py` 全是 Python，且含 3.10 语法）。
- `docs/09-operations.md:27`：「Python ≥ 3.10（构建、测试、自举与文档门禁统一使用纯 Python 3 标准库）」——这条是对的，作为单一事实源基准。
- `AGENTS.md:176`：「要求：MSVC 14.51…、CMake 4.3.1、Ninja、Python 3.13」——3.13 是 Windows 本机实测值，被误写成要求；无 macOS/Linux 行。
- `tatum/.githooks/pre-commit:20`：同一候选列表（三仓治理基线 Wave A/C/E 同步物），同病；按 S-02 经 `.ai/inbox/` 五段单同步，不在本仓直改。
- 实测矩阵（2026-12-28 本机）：py2.7.17=SyntaxError、3.7.3=CLT 自带、3.8.12=doctor 绿但 test.py import 炸、3.9.8=门禁过但全量未验证、3.10.0=全量唯一通过版本。

## 变更级别与理由

**L1+ 治理卡**（判不准取高一级）：改动集中在门禁脚本门槛与文档版本表，不改产品行为、不改测试断言、不改 CLI。但触及三仓强制一致物（§3.3 hook 落位）与「门禁契约语义」（拒绝 py2/py3.8/3.9），且需经 inbox 跨仓同步，故按 L1+ 走任务卡而非无卡直改。不触及架构决策、不换工具链，无需 ADR。

## 加载的上下文

- [x] `.githooks/pre-commit`、`.githooks/commit-msg`
- [x] `tools/doctor.py`（Python 体检段 77-85）
- [x] `docs/04-tech-selection.md` §依赖表（42-54）
- [x] `docs/09-operations.md`（20-27 环境表）
- [x] `AGENTS.md` §8.1 环境（167-176）
- [x] `docs/plan/tri-repo-governance-baseline.md` S-02 / §3.3

## 允许改动的文件（白名单）

- **新建 `docs/process/build-environment-requirements.md`**（各平台编译环境最低版本矩阵单一事实源；平台×组件表，本次只填实 Python 行，其余组件先沿用 09-operations 占位）
- `docs/00-index.md` §3.3（新文档加一行链接；version +0.1）
- `.githooks/pre-commit`、`.githooks/commit-msg`（候选加 `>= (3,10)` 版本过滤）
- `tools/doctor.py`（`>= (3,8)` -> `>= (3,10)`，报错文案同步）
- `docs/04-tech-selection.md`（≥3.8 -> ≥3.10；删「构建与测试不受影响」错误论断；指向新文档；version +0.1）
- `docs/09-operations.md`（Python 行指向新文档、补分平台最低；version +0.1）
- `AGENTS.md` §8.1（3.13 注明为本机实测、最低 ≥3.10、指向新文档；version +0.1）
- `.ai/handoff-practices.md`（登记 py2.7 PATH 坑 + 3.8 假阳性坑）
- `.ai/inbox/` 五段单（发 tatum，不同步直改）
- 本卡、`.ai/task-cards/INDEX.md`、`.ai/sessions/SESSION-20261228-07.md`、`.ai/sessions/INDEX.md`
- `docs/site/`（生成物）

## 明确禁止

- 不改 `src/**`、不改 `compiler/src/**`、不改 `tests/**`、不改 `tools/test.py`/`verify.py`/`bootstrap.py`/`build.py` 的语法（3.10 语法是既成事实，门槛迁就代码而非反之）。
- 不直改 `tatum`/`atalanta` 仓（仅发 inbox 单）。
- 不删 py2.7、不改用户 `~/.zshrc`（方案①③已被用户否决）。
- 不改候选顺序 `python python3 py`（避免正常机器探测结果漂移），仅加版本过滤。
- 不新增任何 skip、不削弱 doctor 既有其它检查项。

## 设计方案（五要素）

1. **改动点与文件**
   - `.githooks/pre-commit`（18-28）与 `.githooks/commit-msg`（16-26）：探测循环改为
     `if "$candidate" -c 'import sys; raise SystemExit(0 if sys.version_info >= (3, 10) else 1)' >/dev/null 2>&1; then`；找不到时报错文案「未找到 Python 3.10+」（原 3.8+ 文案同步改）。保持候选顺序不变。
   - `tools/doctor.py:79`：`(3, 8)` -> `(3, 10)`；85 行报错文案 `Install Python 3.8+` -> `Install Python 3.10+`。
   - `docs/04-tech-selection.md:48`：行改为「Python ≥ 3.10（构建/测试/自举/文档门禁统一；本机 3.13 Win / 3.10.0 macOS）」，删「构建与测试不受影响」半句，补一句「tools/*.py 用 PEP 604 联合类型，<3.10 import 即崩」。
   - `AGENTS.md:176`：「Python 3.13」->「Python ≥ 3.10（本机实测 Win 3.13 / macOS 3.10.0）」。
   - `docs/09-operations.md` 环境表：现有 Python 行已是 ≥3.10，补一列分平台最低（Win ≥3.10、Linux ≥3.10、macOS ≥3.10），并注明 3.8/3.9 会被 doctor 拒。
   - `.ai/handoff-practices.md`：+2 行（①本机 `/usr/local/bin/python` 是 py2.7.17，hook 须靠版本过滤而非命令名；②doctor 门槛曾错设 3.8 致假阳性，门槛须与 test.py 语法下限对齐）。
   - `.ai/inbox/TATUM-TC0195-receipt-python-min-version.md`：五段单，请求 tatum 同步其 `.githooks/pre-commit` 同改动。

2. **技术取向**
   - 门槛迁就**代码既成事实**（`X | None` = 3.10+），而非改代码降级语法--因为 12 个 tools 已普遍使用，降级面大且无收益。
   - 用「版本过滤」而非「换命令名」：保持候选顺序，py2 的 `python` 自然落选，正常机器（`python3`=3.11）行为不变。
   - 单一事实源落在 `docs/09-operations.md`（已正确），其余文档向它对齐；inbox 单保证三仓不漂移。

3. **兼容性与影响面**
   - 正常开发者（python3≥3.10）：探测行为逐字节不变（仍选到第一个 3.10+ 的候选）。
   - py2.7 环境：hook 从「SyntaxError 崩溃」变为「清晰报『未找到 Python 3.10+』并退出 1」--可理解、可操作。
   - 3.8/3.9 环境：doctor 从「假绿」变「明确 FAIL 提示装 3.10+」--提前于测试崩溃暴露。
   - Windows（3.13）/Linux：门槛 ≥3.10 与既有实测一致，不收紧也不放宽。

4. **被否决方案与理由**
   - **否决 A：改 tools/*.py 语法降级到 3.8（加 `from __future__ import annotations`）。** 12 个文件普遍用 PEP 604，降级面大、收益仅为迁就一个 EOL 边缘版本；门槛迁就代码更省。
   - **否决 B：换候选顺序为 `python3 python py`。** 会改变正常机器探测结果（`python`=3.11 的机器原本选 python，换序后选 python3），引入不必要漂移；加版本过滤即可。
   - **否决 C：直改 tatum/atalanta 的 hook。** 违反 S-02「跨仓经 inbox 同步」；且本仓无写权限验证，仅发单。
   - **否决 D：在 hook 里硬编码 `/usr/local/opt/python@3.10/bin/python3.10`。** 绑死单机路径，损害可移植性，违背 hook 通用探测设计。

5. **验证方式与期望值来源**
   - 红（改前）：①`PATH=/tmp/py2shim:$PATH git commit` -> hook 选到 py2 -> SyntaxError；②`/usr/local/opt/python@3.8/bin/python3.8 tools/doctor.py` -> python 项绿（FAIL 应 FAIL）。
   - 绿（改后）：①py2 垫片 PATH 下 `git commit` -> hook 报「未找到 Python 3.10+」并退出（不 SyntaxError）；②3.8 跑 `doctor.py` -> python 项 FAIL「Install Python 3.10+」；③3.10 跑全部门禁 + `doctor.py` -> 全绿；④`grep '>= (3, 8)' tools/doctor.py .githooks/*` -> 0 命中；⑤五项文档门禁全绿。
   - 期望值来源：本机 2026-12-28 实测矩阵；PEP 604 官方 3.10 引入。

## 测试计划（先于实现填写）

- 修改的用例：本卡不改 `tests/**`；以 hook 探针命令与 `doctor.py` 输出作为验证。
- 红命令：`mkdir -p /tmp/py2shim && ln -sf /usr/bin/true /tmp/py2shim/python`（造假 py2 占位）观察 hook 行为；`/usr/local/opt/python@3.8/bin/python3.8 tools/doctor.py`。
- 绿命令：改后重跑上述红命令对照；`/usr/local/opt/python@3.10/bin/python3.10 tools/doctor.py`；五项门禁。
- 不可本机验证：tatum/atalanta 仓同步（仅发 inbox 单，对方仓验证）。

## 验收

- [x] 红阶段证据记录（py2 垫片崩溃、3.8 doctor 假绿）
- [x] 新建 `docs/process/build-environment-requirements.md`（平台×组件矩阵，Python 行填实）并在 `docs/00-index.md` §3.3 登记链接
- [x] hook 在 py2 垫片下报「未找到 Python 3.10+」而非 SyntaxError
- [x] `tools/doctor.py` 门槛 ≥3.10，3.8 跑明确 FAIL
- [x] `docs/04-tech-selection.md` 删 ≥3.8 与「构建与测试不受影响」、改 ≥3.10 并升版
- [x] `AGENTS.md`/`docs/09-operations.md` 版本号对齐 ≥3.10 并升版、指向新文档
- [x] `.ai/inbox/` 五段单发 tatum
- [x] 五项文档门禁全绿

## 范围外

- 改 tools/*.py 语法降级 -> 否决 A，不做。
- 用户 shell 环境（`~/.zshrc`）-> 用户已否决。
- 卸载 py2.7 -> 用户已否决。
- tatum/atalanta 仓直改 -> 仅 inbox 单。