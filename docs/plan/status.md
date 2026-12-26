---
title: Matum 当前状态
doc_id: STATUS
version: 0.157
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-26
source_of_truth: true
---

# 当前状态

本文件是**最新运行数字的唯一出处**（`01-charter.md` §6、RISK-07），体积上限 24 KB。历史实测与变更流水已归档至 [development-log.md](./development-log.md)（append-only）。

## 1. 最近一次实测（2026-12-26）

- **TC-0168 `extern let` S2 收口**（2026-12-26，`SESSION-20261226-41`，`NP-04`）：C11（`src/ast.h`、`src/parser.c`、`src/ir/ir.h`、`src/ir/irgen.c`、`src/module.c`）与 L2（`compiler/src/ast.mtm`、`parser.mtm`、`codegen_x64.mtm`）双前端锁步落地 `extern let immut name: Type;`（静态禁止写入，含经 `address()` 别名写透与 `volatile_*`/`atomic_*` 写）与 `#[linker_symbol] extern let name: Type;`（静态禁止直接读写符号值、只允许 `address()`），后端发射契约不变；`tests/extern_let/` 新增正/边/负 9 条，C11 与 L2 均 **23/23 PASS**。
- **C11 全量并发验证**（`python tools/verify.py --bootstrap`，基座 `4586f2d` + 工作区 TC-0168 改动，2026-12-26）：**725/725 PASS**（42 套件，6 路并发，`VERIFY OK`；全量 Wall 75.9s）。
- **L2 自举与全量复验**（同一次 `python tools/verify.py --bootstrap`）：`python tools/bootstrap.py --mode l2` **12 模块固定点一致**（`native L2 bootstrap OK`，`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`）；L2 全量复验（`-j 1`）**537/537 PASS, 0 Failed**，Wall 212.5s。
- **门禁全绿**：`check_docs` 0/0、`doc_version` 0、`gen_ai_index` OK、`check_context_budget` + `--boot` ok、`docs_site` 0 error、`format --check --staged` OK、`check_commit_msg` OK。
- **上一轮快照（TC-0164 S3，2026-12-26，`SESSION-20261226-40`）**：C11 716/716 PASS、L2 12 模块固定点一致、L2 528/528 PASS（0 Failed）；`python tools/doctor.py` `14 OK, 0 WARN, 0 FAIL`（含 `tatum_coff64_long_names`: `COFF64 long-symbol binary offset OK`）。
- **TC-0164 `i128`/`u128` S3 收口**（2026-12-26，`SESSION-20261226-40`）：S3a 算术/位运算/移位/一元负、S3b 全局/数组/指针解引用、S3c Win64/SysV 函数传参返回，C11 与 L2 双前端锁步；`tests/datatypes/` 新增 `test_i128_s3_arith`/`test_i128_s3_mem`/`test_i128_s3_abi`（`datatypes` 46/46）。
- **C11 全量并发验证**（`python tools/verify.py --bootstrap`，基座 `383f2c3` + 工作区 TC-0164 S2/S3 改动，2026-12-26）：**716/716 PASS**（42 套件，6 路并发，`VERIFY OK`；单独 `python tools/test.py -j 6` Wall 66.0s）。
- **L2 自举与全量复验**（同一次 `python tools/verify.py --bootstrap`，2026-12-26）：
  - `python tools/bootstrap.py --mode l2 --no-build`：**12 模块固定点一致 OK**（`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`，`native L2 bootstrap OK`）；
  - L2 全量复验（`-j 1`）：**528/528 PASS, 0 Failed**，Wall 214.5s；
  - 已知待修：`BUG-067`（L2 驱动层 6 路并发时临时文件路径竞态，`verify.py --bootstrap` 默认 `-j 1` 规避）。
- **门禁全绿**：`check_docs` 0/0、`doc_version` 0、`gen_ai_index` OK、`check_context_budget` + `--boot` ok、`format --check --staged` OK、`check_commit_msg` OK。

## 2. 未验证面

- Linux 全量语言套件尚未在 CI 上自动化跑通（见 [toolchain-capabilities.md](../reference/toolchain-capabilities.md)）；`TC-0164` 的 C11 SysV `i128`/`u128` 参数/返回路径已按 `LLD` §3 契约实现，但本机 Windows 宿主仅实跑 Win64 MASM 路径，SysV 路径待 Linux 宿主复验。
- macOS / Mach-O 后端不在承诺范围内（`01-charter.md` §1）。
- `tools/bootstrap.py` 的 Linux 分支需在 Linux 宿主环境复验。
- `TC-0168` 的 `#[linker_symbol]` 地址差值用例在本机通过外部汇编相邻 `PUBLIC` 符号模拟链接脚本边界符号；真实 GNU ld ELF 链接脚本场景待 Linux 宿主复验。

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
