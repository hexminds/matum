---
id: TC-0238
title: 补齐 L2 自举前端 Darwin 运行时 .bss 节（修复 TC-0237 后 hosted_smoke 失败）
level: L2
status: Done
owner: funnyddq
created: 2026-12-29T22:43:00+08:00
related: [TC-0237, ADR-0054, I-05, RISK-28]
---

# TC-0238 — 补齐 L2 自举前端 Darwin 运行时 `.bss` 节

## 1. 需求复述

`TC-0237` 在 C11 后端（`src/backend/backend_gas.c`）移除了 Darwin `.bss` 并入 `.data` 的临时规避，并增强了 `tests/hosted_smoke/test.py` 对 `S_ZEROFILL __DATA.__bss` 的断言；但未同步 L2 自举前端（`compiler/src/codegen_x64.mtm`）。在 `silverfox`（macOS 11.7.11 x86_64）补跑 `python3 tools/verify.py --bootstrap` 时，L2 复验 `hosted_smoke/hello_executable_header_and_run` 失败：

```
got header macho64: missing non-empty S_ZEROFILL __DATA.__bss section (got None)
```

本卡对齐双前端契约（`I-05`），让 L2 Darwin 运行时将未初始化 `resq`/`resd`/`resb` 变量放入 `section .bss`。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `compiler/src/codegen_x64.mtm`（Darwin 运行时尾部，`__mtm_argc` 前与 `__mtm_dfind_fd` 前）：
     - 在 `__mtm_argc: resq 1\n` 前插入 `ab_str(ab, "section .bss\n");`；
     - 在 `__mtm_dfind_fd: times 16 dq 0\n` 前插入 `ab_str(ab, "section .data\n");`（保持 `times ... 0` 初始化指令留在 `.data`）。
2. **技术取向**：
   - 与同文件 Linux 分支（`section .bss` 存放 `__mtm_argc` ～ `__mtm_cmdline`）保持同构；仅 2 行改动，风险最小。
3. **兼容性与影响面**：
   - 仅影响 L2 自举前端的 Darwin（macOS x86_64）目标；Windows / Linux 分支零改动。
   - 上游 `tatum`（`ab433137`）已包含 `e4981dae`（`TC-469`）修复 Mach-O `__bss` 与 `__LINKEDIT` 重叠。
4. **被否决方案及理由**：
   - *否决方案 A*：同时把 `__mtm_dfind_fd` ～ `__mtm_dfind_buf`（`times ... 0`）改写为 `resq`/`resd`/`resb` 并并入 `.bss`。理由：本卡目标是最小范围修复双前端 `.bss` 契约不一致，改写目录枚举缓冲布局属于额外改动，可另开优化卡。
   - *否决方案 B*：在 `tests/hosted_smoke/test.py` 中对 L2 豁免 `S_ZEROFILL __DATA.__bss` 断言。理由：违反红线 2（不削弱测试）与不变量 `I-05`（双前端一致）。
5. **验证方式与期望值来源**：
   - 红阶段证据（改前实测）：`silverfox` 上 `python3 tools/verify.py --bootstrap` → C11 872/872 PASS，L2 固定点 OK，L2 复验 687/688 PASS（`hosted_smoke/hello_executable_header_and_run` FAIL）。
   - 绿阶段判据（改后实测）：`silverfox` 上 `python3 tools/verify.py --bootstrap` → 退出码 0，文档门禁全绿、C11 49/49 套件 0 Failed、L2 12 模块固定点一致、L2 全量复验 0 Failed（含 `hosted_smoke` 4/4）。

## 3. 授权白名单

- `compiler/src/codegen_x64.mtm`
- `tests/cfg/test.py`（重算 L2 POSIX 全文件汇编基线哈希 `hw` / `multi`，与 `BUG-102` 同口径）
- `.ai/task-cards/TC-0238-l2-darwin-zerofill-bss.md`
- `.ai/sessions/SESSION-20261229-28.md`
- 自动生成索引：`.ai/sessions/INDEX.md`、`.ai/task-cards/INDEX.md`、`.ai/STATUS.md`

## 4. 验收结果（`silverfox` macOS 11.7.11 x86_64 实测）

- **红阶段**（改动前）：`python3 tools/verify.py --bootstrap` → C11 872/872 PASS，L2 固定点 OK（`E05DC7C2...`），L2 复验 687/688 PASS（`hosted_smoke/hello_executable_header_and_run` FAIL: `missing non-empty S_ZEROFILL __DATA.__bss section (got None)`）。
- **中间轮**（仅改 `codegen_x64.mtm`）：`hosted_smoke` 转绿 **4/4 PASS**；触发 `cfg/noncfg_baseline_hw`、`cfg/noncfg_baseline_multi` 两条 L2 全文件汇编基线哈希更新。
- **绿阶段**（同步重算 `tests/cfg/test.py` POSIX L2 基线哈希后）：`python3 tools/verify.py --bootstrap` 退出码 **0**，`VERIFY OK`：
  - 文档门禁：`check_docs: 0 error`、`doc_version: 0 error`、`gen_ai_index: OK`、`context-budget: ok`、`docs_site: 0 error`
  - C11 全量：49 套件 **872/872 PASS**（Wall 110.5s，含 `hosted_smoke` 4/4、`cfg` 46/46）
  - L2 固定点：`l2_stage2` == `l2_stage3` SHA256 `E1D71FD248AC1B56C3049B997D6E706B1184BF6F098C3F9DB5C6E9BC4B494894`
  - L2 全量：49 套件 **688/688 PASS**（Wall 106.0s，含 `hosted_smoke` 4/4、`cfg` 46/46）
