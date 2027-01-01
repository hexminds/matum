---
task_id: TC-0237
title: 消费 TATUM-TC456 回执并移除 backend_darwin 的 BSS 并入 .data 临时规避
level: L2
status: Done
owner: funnyddq
created: 2026-12-29T22:13:00+08:00
related_ids:
  - RISK-28
  - ADR-0054
  - TC-0187
  - TC-0204
---

# TC-0237 — 消费 `TATUM-TC456` 回执并恢复 Darwin 真 zerofill `.bss` 段

## 1. 背景与目标

- 历史规避（`TC-0187` / `RISK-28` ①）：`tatum-link` 早期在 Mach-O 含非空 `__bss`（`S_ZEROFILL`）时，`__LINKEDIT.vmaddr` 只按 `__DATA.filesize` 推进，导致与 `__DATA` 虚拟地址重叠，内核以 SIGKILL（exit 137）拒绝加载产物。`src/backend/backend_gas.c` 中的 `darwin_bss_section()` 与 `darwin_file_trailer()` 因此临时把 BSS 并入 `.data`（文件内零填充）。
- 上游修复：`tatum` 已在 `e4981dae`（`TC-469`）修复该缺陷，回执见 `.ai/inbox/TATUM-TC456-receipt-macho-bss-linkedit-overlap.md`；`silverfox` 本机 `tatum`（`ab433137`）已包含 `e4981dae`。
- 目标：移除 `backend_darwin` 中的临时规避，恢复真 `section .bss`（zerofill），补齐 Mach-O `__DATA`/`__LINKEDIT`/`__bss` 布局断言，关闭 `RISK-28` ①，并删除已消费的回执。

## 2. 改动白名单

- `src/backend/backend_gas.c`
- `tests/hosted_smoke/test.py`
- `docs/plan/risks.md`（同步 `version` +0.1）
- `.ai/inbox/TATUM-TC456-receipt-macho-bss-linkedit-overlap.md`（删除）
- `.ai/task-cards/TC-0237-darwin-restore-zerofill-bss.md`
- `.ai/sessions/SESSION-20261229-27.md`（及 `gen_ai_index.py` 生成索引）

## 3. 五要素设计方案

1. **改动点与文件**：
   - `src/backend/backend_gas.c`：删除 `darwin_bss_section()`，`backend_darwin.emit_bss_section` 改指 `gas_bss_section`；在 `darwin_file_trailer()` 的 `__matum_brk_cur: resq 1` 前插入 `section .bss\n` 并移除旧规避注释。
   - `tests/hosted_smoke/test.py`：在 `macho64` 头部校验分支追加 load command 解析，验证：① 存在 `__DATA.__bss` 且 section type 为 `S_ZEROFILL (0x1)` 且 `size > 0`；② `__LINKEDIT.vmaddr >= __DATA.vmaddr + __DATA.vmsize` 且 `__LINKEDIT.fileoff == __DATA.fileoff + __DATA.filesize`。
   - `docs/plan/risks.md`：更新 `RISK-28` ① 状态为已关闭（保留 ②③ 历史与剩余说明），升版 `+0.1`。
   - 删除 `.ai/inbox/TATUM-TC456-receipt-macho-bss-linkedit-overlap.md`。
2. **技术取向**：直接复用既有 `gas_bss_section` 与 `section .bss`（与 `backend_gas` / L2 `codegen_x64.mtm` 一致），零新增抽象。
3. **兼容性与影响面**：仅影响 macOS Mach-O 产物布局（`.bss` 改为 `S_ZEROFILL`，显著减小 Mach-O 磁盘体积，避免 25+ KB 运行时缓冲区写入文件）；Windows MASM 与 Linux GAS 产物零改动。L2 `compiler/src/codegen_x64.mtm` 已使用 `section .bss`，无需改动。
4. **被否决方案及理由**：
   - *否决*：保留 `darwin_bss_section()` 仅切换 `darwin_file_trailer()`。理由：用户程序自己的未初始化全局变量仍会膨胀 `.data` 并掩盖潜在链接器回归。
   - *否决*：仅手工 `otool -l` 验证不加自动化断言。理由：缺少常驻回归守卫，无法防止后续工具链升级时再次出现 `__LINKEDIT` 重叠或 BSS 退回 `.data`。
5. **验证方式与期望值来源**：
   - **红阶段**：改前运行 `python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke`，预期新增的 Mach-O `__bss` `S_ZEROFILL` 断言失败（证明用例有效）。
   - **绿阶段**：重新构建 `build/debug/matumc` 并运行 `hosted_smoke` 全绿；再跑 `python3 tools/verify.py`（文档门禁 + 构建 + 全量并发测试）全部通过，`VERIFY OK`。
   - 期望值来源：Mach-O 64-bit 规范（`LC_SEGMENT_64 = 0x19`、`S_ZEROFILL = 0x1`）及 `TATUM-TC456` 回执第 4 节段不变量。

## 4. 未验证面

- Windows / Linux 宿主本轮未实机跑（改动仅限 `backend_darwin` 与 `tests/hosted_smoke/test.py` 的 `macho64` 分支）。
- `tatum` 仓为只读，未修改其任何文件。

## 5. 验收结果

- **红阶段**：`python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke` → **3/4**（`hosted_smoke/hello_executable_header_and_run` FAIL：`macho64: missing non-empty S_ZEROFILL __DATA.__bss section (got None)`）。
- **绿阶段**：`python3 tools/build.py && python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke` → **4/4 PASS**（3.5s）。
- **布局核验**（`otool -l` 对 `hello.mtm` 产物）：
  - `__DATA`：`vmaddr 0x100016000`、`vmsize 0x7000`、`fileoff 90112`、`filesize 4096`
  - `__DATA.__bss`：`addr 0x1000160c0`、`size 0x63b9`（25529 B）、`offset 0`、`flags 0x00000001`（`S_ZEROFILL`）
  - `__LINKEDIT`：`vmaddr 0x10001d000`（`== 0x100016000 + 0x7000`）、`fileoff 94208`（`== 90112 + 4096`）
  - 运行输出 `Hello, World!`，退出码 `0`。
- **全量验证**：`python3 tools/verify.py` → 49 套件 **872/872 PASS**（Wall 135.6s），`check_docs` / `doc_version` / `gen_ai_index` / `check_context_budget` / `docs_site` 均 0 error，`VERIFY OK`。
EOF
echo "CARD_CREATED"
