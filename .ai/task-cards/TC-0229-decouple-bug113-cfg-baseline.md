---
card_id: TC-0229
title: 解耦 BUG-113（tests/cfg/test.py C11 基线不再耦合隐式加载的 sys_win.mtm）
level: L1
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-37, NFR-03]
related_adr: [ADR-0056]
related_task: [T-23]
---

## 目标

彻底解决 `BUG-113`：在 `tests/cfg/test.py` 的 `6b` 基线断言中，将 C11 侧的 `noncfg_baseline_hw` / `noncfg_baseline_multi` 从「整文件 `-S` 汇编 SHA-256（含隐式内联的一万多行 `sys_win.mtm`）」改为「用户函数 `PROC ... ENDP` 块拼接后的 SHA-256」，使后续 `std.sys` 扩展不再误报 `cfg` 基线漂移，同时保持对用户代码生成与 `#[cfg]` 行为的逐字节校验。L2 侧两个整文件 SHA-256 保持不变。

## 允许改动的文件（白名单）

- `tests/cfg/test.py`
- `.ai/bug-log.md`
- `.ai/task-cards/TC-0229-decouple-bug113-cfg-baseline.md`
- `.ai/sessions/SESSION-20261229-18.md`

## 设计方案（五要素）

1. **改动点**：`tests/cfg/test.py` 第 `6b` 段新增辅助函数提取 C11 汇编中目标用户函数 `PROC ... ENDP`（`hw`: `("main",)`；`multi`: `("matum_fn_noncfg_multi_helper__triple", "main")`），对其 UTF-8 字节做 SHA-256 比对；L2 分支原封不动。
2. **技术取向**：最小化测试解耦，不改编译器行为与 L2 基线，不弱化断言（仍为精确 SHA-256 逐字节相等）。
3. **兼容性与影响面**：仅影响 `tests/cfg/test.py` C11 两个基线用例的哈希采样范围，不触及任何源文件或受控契约。
4. **被否决方案**：否决直接删掉 `noncfg_baseline_*`（会削弱回归保护，违反 `AGENTS.md` 红线 2）；否决改用 `--target=x64-freestanding`（`HelloWorld.mtm` 与 `noncfg_multi_main.mtm` 本身就是 hosted `println` 夹具）。
5. **验证方式**：`python tools/test.py -c cfg`（C11 45/45）+ `python tools/verify.py`（C11 全量 890/890）。

## 验收

- [x] `tests/cfg/test.py` C11 `noncfg_baseline_hw` / `noncfg_baseline_multi` 仅采样用户 `PROC` 块并做精确 SHA-256。
- [x] L2 `base_hashes[True]` 保持原样未改动。
- [x] `.ai/bug-log.md` 中 `BUG-113` 标为 `Fixed`。
- [x] `python tools/verify.py` 全绿（C11 `890/890`，`Wall: 102.4s`）。
