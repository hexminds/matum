---
card_id: TC-0348
title: 将许可由 MIT 切换为 Apache-2.0、新增 NOTICE/check_copyright.py 并补齐英文 SPDX 头（ADR-0078）
level: L3
status: Confirmed
owner: funnyddq
created: 2027-01-01T04:08:00+08:00
adr: ADR-0078
requirements: [NFR-08]
---

# TC-0348 — Apache-2.0 许可迁移与英文 SPDX 头治理

## 1. 任务目标

按 `.ai/inbox/2027-01-01-hexminds-governance-plan.md`（owner 批准的治理方案 D-02）与 [ADR-0078](../../docs/adr/0078-apache2-license-and-spdx.md)，将 `matum` 仓库许可由 MIT 切换为 Apache-2.0（统一权利人英文名 `Hexminds Technology Co., Ltd.`），新增根 `NOTICE`、新增 `tools/check_copyright.py` 并接入 `tools/verify.py`，为非 `tests/` 源码/脚本文件补齐英文两行 SPDX 头，并同步更新相关文档。

## 2. 五要素设计方案

### 2.1 改动点与白名单文件

- 根 `LICENSE`：替换为官方 Apache License 2.0 原文。
- 根 `NOTICE`：新增，采用 ASF 官方 `NOTICE` 模板。
- `tools/check_copyright.py`：新增（纯 Python 3 标准库），校验 `LICENSE`、`NOTICE` 及受检文件的 SPDX 头。
- `tools/verify.py`：接入 `check_copyright` 门禁。
- 源码/脚本文件批量补英文两行 SPDX 头（排除 `tests/`）：
  - `src/`、`compiler/`、`tools/`、`benchmarks/`、`examples/`、`docs/`、`CMakeLists.txt`、`matumc.mtm`、`matumc_linux.mtm`。
- 文档同步与升版：
  - `README.md`、`docs/01-charter.md`（+0.1）、`docs/03-requirements.md`（`NFR-08`，+0.1）、`docs/adr/0078-apache2-license-and-spdx.md`、`docs/adr/README.md`（+0.1）、`docs/00-index.md`（+0.1）。

### 2.2 技术取向

- `.c` / `.h` / `.cpp` / `.hpp` 使用三行块注释头（含两行版权与 SPDX）；`.mtm` 使用 `//` 两行头；`.py` / `.sh` / `CMakeLists.txt` 使用 `#` 两行头且 `.py`/`.sh` 若含 shebang 则置于 shebang 行之后。
- `tools/check_copyright.py` 通过 `git ls-files` 枚举受跟踪文件（回退到目录遍历），零外部依赖。

### 2.3 兼容性与影响面

- 仅添加顶部注释，不改变任何代码语义；但 `src/` 与 `compiler/*.mtm` 文件内容变化，需运行 `python tools/verify.py --bootstrap` 复验 C11 与 L2 自举固定点。
- `clang-format` 检查覆盖改动的 `src/**/*.{c,h}`，注释头格式需符合 `.clang-format`。

### 2.4 被否决方案及理由

- **方案 B（保留 MIT）**：与 owner 已批准的 D-02 多仓统一方案冲突。
- **方案 C（给 `tests/**` 也加 SPDX 头）**：`tests/` 下约 780 个文件多为编译/诊断夹具，顶部插入 2 行注释会偏移行号并破坏 `compile_error` 行号断言，故排除 `tests/`。

### 2.5 验证方式与期望值来源

- `python tools/check_copyright.py` → 退出码 0，0 错误。
- `python tools/verify.py --bootstrap` → 全门禁、C11 全量、L2 12 模块固定点及 L2 全量全部通过。
