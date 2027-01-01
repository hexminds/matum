---
title: Matum 当前状态
doc_id: STATUS
version: 0.198
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 当前状态

> 本文件为 [`docs/development-status.md`](../development-status.md) 的中文译文镜像；英文文档为唯一事实源，只改本镜像无需升级版本号。

本文件是**最新运行数字的唯一出处**（`charter.md` §6、RISK-07），体积上限 24 KB。历史实测与变更流水已归档至 [development-log.md](../../tracking/development-log.md)（append-only）。

## 1. 最近一次实测（2026-12-31）

- **2026-12-31 Windows 本机全量基线复核（`f1d0392` + P0 核验）**：
  - `python tools/verify.py --bootstrap` **退出码 0（`VERIFY OK`，163.39s）**：
    - 门禁：`check_docs` 0 error / 0 warning、`doc_version` 0 error（125 locked docs）、`gen_ai_index` 3 ok、`check_context_budget` ok、`docs_site` 0 error。
    - C11 Release 全量：**60 套件 | 1115/1115 passed | 0 failed**（wall 45.3s；此前 `TC-0240` 暴露的 `sys_exec/exec_and_io` 与 `compiler_pkg/self_compile_fixed_point` 均已通过）。
    - L2 13 模块二进制固定点：`l2_stage2.exe == l2_stage3.exe` SHA256 `9E367DEA56B93322EE2E83D2F95BA396C5DA0D8105D4BEAC514D80EA6D64F4A7`（bootstrap total 56.40s）。
    - L2 全量：**60 套件 | 872/872 passed | 0 failed**（wall 50.0s）。
- **2026-12-30～2026-12-31 里程碑摘要（`TC-0284`～`TC-0289`）**：
  - `TC-0289`（`f1d0392`）：ADR-0070 路线 A S2 全链路 TinyCC `0.9.28rc`（`matumc` + `tatum c8302c62` + `tatum-link`）闭环验证，与 GCC 15.2 产出 SHA256 一致（`75e0bb40...`）。`tatum` `TC-503` 已修 2 条 TinyCC 告警，回执待 Linux 端复验。
  - `TC-0288`（`de70957`）：TinyCC `0.9.28rc` 编译 `matum` stage0（33/33 零报错零告警）与双宿主交叉固定点验证。
  - `TC-0284`～`TC-0287`：`--target=uefi`（`NP-07`）、`never`（`ADR-0067`）、非标签 `union`（`ADR-0068`）、`Range(T)`/`RangeInclusive(T)`（`ADR-0069`）双前端落地。
- **TC-0240（NP-09 / ADR-0057 S3）**（2026-12-29，macOS 基线 `374e9ae`）：`silverfox` macOS 11.7.11 x86_64 49 套件 C11 873/873、L2 689/689 全绿。
- *更早轮次（`TC-0239` 及以前）已归档至 [development-log.md](../../tracking/development-log.md)。*

## 2. 当前真实未验证面与已知待查项

- **Linux 宿主全量语言套件（`RISK-02` / `NP-13`）**：Linux 侧已验证 C11/Tatum 普通目标、`x64-freestanding` ELF64（TC-0129）与 ADR-0070 TinyCC 全链路自举（TC-0288/0289），但全量 60 套件尚未在 Linux CI/宿主自动化跑通；`sys_linux.mtm`、`i128/u128` SysV ABI、Linux `panic`/`#[cfg]` 目标分支待复验。
- **`tatum` `TC-503` TinyCC 零告警复验**：回执 `.ai/inbox/2026-12-31-tatum-to-matum-tinycc-s2-receipt.md` 待 `tatum` 提交同步后在 Ubuntu `tcc 0.9.28rc` 下复验 109/109 0 报错 0 告警。
- **L2 Linux 目标默认 ABI 偏差（ADR-0053 决策 11）**：L2 前端 `--target=linux-x64` 默认 ABI 仍为 Win64（经 `convert_masm_to_linux` 垫片），L2 原生 SysV 运行时与默认切换待另立 ADR 切片。
- **SSA 后端默认化与寄存器分配（P1）**：`src/ir/irgen.c` 仍有 39 处 `ssa_func->incomplete = 1`；`src/backend/x64_ir.c` 尚未接入 `ssa_regalloc`。
- **云端 macOS CI runner 实跑（`T-10` / `MAC-13`）**：`.github/workflows/ci.yml` 的 `build-macos` job 已就位，远端 GitHub runner 实跑待 push 后验证。

## 3. 复现命令

```sh
python tools/doctor.py               # 环境体检与上游 tatum 能力探针
python tools/verify.py --docs-only   # T0：文档与协作门禁
python tools/verify.py --fast        # T2：快速回归
python tools/verify.py               # T3：C11 全量并发验证
python tools/verify.py --bootstrap   # T4：C11 全量 + L2 12 模块固定点 + L2 0-Fail 复验
```

## 4. 维护规则

1. 本文件只保留最近 1~3 轮有效实测快照（≤ 24 KB）；旧记录归档至 [development-log.md](../../tracking/development-log.md)。
2. 所有运行数字必须来自真实命令实测并注明日期，禁止凭记忆填写。
