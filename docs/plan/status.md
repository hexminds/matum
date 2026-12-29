---
title: Matum 当前状态
doc_id: STATUS
version: 0.195
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: true
---

# 当前状态

本文件是**最新运行数字的唯一出处**（`01-charter.md` §6、RISK-07），体积上限 24 KB。历史实测与变更流水已归档至 [development-log.md](./development-log.md)（append-only）。

## 1. 最近一次实测（2026-12-29～2026-12-30）

- **2026-12-30 内存模型规划与文档治理收口**（纯文档，零代码改动；`SESSION-20261230-01`）：新增 [plan/memory-model-plan.md](./memory-model-plan.md)、[design/philosophy-and-evolution.md](../design/philosophy-and-evolution.md)、[adr/0058-definite-init-and-errdefer.md](../adr/0058-definite-init-and-errdefer.md)（`Proposed`），同步刷新 `04-tech-selection.md`、`plan/roadmap.md`、`plan/next-phase-plan.md` 与本文件；`python tools/verify.py --docs-only` 全绿（`check_docs: 0 error`、`doc_version: 0 error`、`gen_ai_index: OK`、`context-budget: ok`、`docs_site: 0 error`）。
- **TC-0240（NP-09 / ADR-0057 S3：由 `TypeId` 携带 struct/enum 名义身份并收敛旁路 `struct_name`）**（2026-12-29，L3，提交 `374e9ae`；`SESSION-20261229-30`）：
  - **`silverfox`（macOS 11.7.11 x86_64）`python3 tools/verify.py --bootstrap --force` 退出码 0（`VERIFY OK`）**：C11 全量 49 套件 **873/873 PASS**（Wall 113.8s）；L2 12 模块固定点 `l2_stage2 == l2_stage3` Mach-O SHA-256 `02AC436014DD0BE961911A1D5DA48E1CB94DAE84F159AE5B888638DAA626DD38`；L2 全量 49 套件 **689/689 PASS**（Wall 107.8s）。
  - **Windows 本地 `python tools/verify.py --force`**：49 套件 **904/906 PASS**（Wall 105.5s；47/49 套件全绿，含 `abi 48/48`、`datatypes 49/49`、`generics 51/51`、`memory 15/15`、`std_sys 17/17`、`limits 9/9`、`rom8086 17/17`、`x64_os 16/16`）；存在 2 条待单独排查失败：`sys_exec/exec_and_io` 与 `compiler_pkg/self_compile_fixed_point`（macOS 侧均 PASS）。
- **TC-0235～TC-0239 收口摘要**（2026-12-29，均已合入 `master`）：
  - `TC-0239`（`T-24`，`75e283b`）：`std.sys` 子进程捕获真超时控制（`SysError::TIMEOUT=9`、`read_pipe_timeout`、`wait_process_timeout` 三平台实现），macOS 双前端全量与固定点通过。
  - `TC-0237` / `TC-0238`（`09e0582` / `a82cd32`）：消费 `tatum` `TC-469` 回执，C11 与 L2 双前端恢复 Darwin 真 zerofill `.bss` 节，移除 BSS 并入 `.data` 临时规避。
  - `TC-0236`（`ADR-0057` S1+S2，`dadb7fa`）：interned `TypeTable`/`TypeId` 内核并替换全部 32 位 `VarType` 位掩码，macOS 双前端全量与固定点通过。
  - `TC-0235`（`SL-08` / `ADR-0042` 0.4，`0d6dadf`）：SemVer 预发布匹配作用域对齐 npm/cargo，`resolve`/`depspec`/`depverify` 107/107 PASS。
  - `TC-0232`～`TC-0234`（`b73343f`～`98c3adf`）：清零全部历史 `Open` 缺陷（`BUG-087/088/093/097/099/102/106`），当前 `.ai/bug-log.md` `Open` 为 **0**。
- *更早轮次（`TC-0231` 及以前，含 `TC-0214` `#[cfg]`、`TC-0211`/`0212` `std.sys`、`MAC-01`～`14` 等）已归档至 [development-log.md](./development-log.md)。*

## 2. 当前真实未验证面与已知待查项

- **Linux 宿主全量语言套件（`RISK-02` / `NP-13`）**：Linux 侧已验证 C11/Tatum 普通目标与 `x64-freestanding` ELF64（TC-0129），但全量 49 套件尚未在 Linux CI/宿主自动化跑通；`sys_linux.mtm`（ADR-0055）、`i128/u128` SysV ABI、Linux `panic`/`#[cfg]` 目标分支、`platform_linux.c` 与真实 GNU ld ELF 链接脚本场景均待 Linux 宿主实跑复验。
- **Windows 本地 2 条待查失败（`TC-0240` 实测暴露）**：`sys_exec/exec_and_io` 与 `compiler_pkg/self_compile_fixed_point`（macOS 侧均通过），以及 `TC-0239`（`T-24`）Windows 侧超时实跑待复核。
- **L2 Linux 目标默认 ABI 偏差（ADR-0053 决策 11）**：L2 前端 `--target=linux-x64` 默认 ABI 仍为 Win64（经 `convert_masm_to_linux` 垫片），L2 原生 SysV 运行时与默认切换待另立 ADR 切片。
- **UEFI 目标（`NP-07` / ADR-0031）与内存模型（`T-25` / ADR-0058）**：均处于已规划/未实现阶段；`#[cfg(target_os = "uefi")]` 在目标落地前恒不匹配。
- **云端 macOS CI runner 实跑（`T-10` / `MAC-13`）**：`.github/workflows/ci.yml` 的 `build-macos` job 已就位，本机 macOS 11.7.11 多次实跑全绿，远端 GitHub runner 实跑待 push 后验证。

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