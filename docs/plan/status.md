---
title: Matum 当前状态
doc_id: STATUS
version: 0.155
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-26
source_of_truth: true
---

# 当前状态

本文件是**最新运行数字的唯一出处**（`01-charter.md` §6、RISK-07），体积上限 24 KB。历史实测与变更流水已归档至 [development-log.md](./development-log.md)（append-only）。

## 1. 最近一次实测（2026-12-26）

- **环境体检**（`python tools/doctor.py`）：`14 OK, 0 WARN, 0 FAIL`（含 `tatum_coff64_long_names`: `COFF64 long-symbol binary offset OK`）。
- **C11 全量并发验证**（`python tools/verify.py --bootstrap`，基座 `383f2c3` + 工作区 TC-0164 S2 改动，2026-12-26）：**713/713 PASS**（42 套件，6 路并发，Wall 72.8s，`VERIFY OK`）。
- **L2 自举与全量复验**（同一次 `python tools/verify.py --bootstrap`，2026-12-26）：
  - `python tools/bootstrap.py --mode l2 --toolchain tatum --no-build`：**12 模块固定点一致 OK**（`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`）；
  - L2 全量复验（`-j 1`）：**525/525 PASS, 0 Failed**，Wall 213.5s；
  - 已知待修：`BUG-067`（L2 驱动层 6 路并发时临时文件路径竞态，`verify.py --bootstrap` 默认 `-j 1` 规避）。
- **门禁全绿**：`check_docs` 0/0、`doc_version` 0、`gen_ai_index` OK、`check_context_budget` + `--boot` ok、`format --check --staged` OK、`check_commit_msg` OK。

## 2. 未验证面

- Linux 全量语言套件尚未在 CI 上自动化跑通（见 [toolchain-capabilities.md](../reference/toolchain-capabilities.md)）。
- macOS / Mach-O 后端不在承诺范围内（`01-charter.md` §1）。
- `tools/bootstrap.py` 的 Linux 分支需在 Linux 宿主环境复验。

## 3. 复现命令

```sh
python tools/doctor.py               # 环境体检与上游 tatum 能力探针
python tools/verify.py --docs-only   # T0：文档与协作门禁
python tools/verify.py --fast        # T2：快速回归
python tools/verify.py               # T3：C11 全量并发验证
python tools/verify.py --bootstrap   # T4：C11 全量 + L2 12 模块固定点 + L2 0-Fail 复验
```

## 4. 维护规则

1. 本文件只保留最近 1~3 轮有效实测快照（≤ 24 KB）；旧记录归档至 [development-log.md](./development-log.md)。
2. 所有运行数字必须来自真实命令实测并注明日期，禁止凭记忆填写。
