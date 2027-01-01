---
id: TC-0308
title: CM-17 L2 自举编译器接入 -O0 / -O1 优化档位开关与 pi 基准对比行
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T12:22:00+08:00
related: [CM-17, CM-09, TC-0298, ADR-0024]
---

# TC-0308 — CM-17 L2 接入 `-O0` / `-O1` 优化档位开关与基准护栏

## 1. 背景与目标

`docs/plan/compiler-maturity-plan.md` 新增 `P2-L2` 路线，要求在 L2 自举编译器（`compiler/`）独立接入 `-O0` / `-O1` 优化档位开关（默认 `-O0`，保持既有固定点基线与向后兼容），并将 `l2_stage3 -O1` 纳入 `benchmarks/pi/run.py` 对比基线，为后续 `CM-18`（窥孔/强度削减/宽拷贝）与 `CM-19`（标量寄存器缓存）提供统一入口。

> 注：计划文档中提及 `compiler/src/driver.mtm`，仓库实际驱动文件为 `compiler/src/main.mtm`（其 `namespace` 为 `compiler::driver`）。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `compiler/src/codegen_x64.mtm`：新增 `let g_opt_level: i32 = 0;` 与 `public unsafe function set_opt_level(level: i32): void`。
   - `compiler/src/main.mtm`：新增 `let g_opt_level: i32 = 0;`；`print_usage()` 增加 `-O0` / `-O1` 说明；CLI 循环解析 `-O0` / `-O1` 并调用 `codegen_x64::set_opt_level(g_opt_level)`；其余 `-O*`（含 `-O`、`-O2` 等）向 stderr 输出 `error: unknown optimization level '<arg>' (supported: -O0, -O1)\n` 并返回 `1`（与 C11 `TC-0298` / `src/main.c` 逐字一致）。
   - `benchmarks/pi/run.py`：`bootstrap/l2_stage3` 存在时增加 `-O0` 与 `-O1` 两个对比行。
   - `tests/compiler_pkg/test.py`：在 CLI 检查段新增 `-O0`、`-O1`、`-O2`、`-O` 用例及 `cli_help` 断言，并在 `else` 跳过分支同步登记。
2. **技术取向**：复用 `g_linux_x64` / `set_linux_x64` 现有模块间配置模式，最小改动面接入 `g_opt_level`，不在本卡引入任何代码生成行为变化（`-O1` 优化 pass 归 `CM-18`/`CM-19`）。
3. **兼容性与影响面**：默认 `-O0` 行为完全不变，不影响现有 L2 12 模块固定点与存量 CLI 调用；非法 `-O*` 从原先的 `unknown option: ...` 精确收敛为与 C11 一致的 `error: unknown optimization level ...`。
4. **被否决方案及理由**：
   - 方案 B：在 `compiler/src/main.mtm` 仅静默忽略 `-O1` 而不建立 `codegen_x64::set_opt_level` 接口——否决，后续 `CM-18`/`CM-19` 仍需改写接口且缺少统一状态传递。
   - 方案 C：顺带在 `CM-17` 实现窥孔优化——否决，违反任务卡不扩大范围原则（`CM-18` 单独承载）。
5. **验证方式与期望值来源**：
   - `python tools/verify.py --bootstrap`：退出码 `0`（含文档门禁、C11 全量、L2 12 模块固定点、L2 全量含 `compiler_pkg`）。
   - `python benchmarks/pi/run.py --runs 3 --warmup 1`：正常输出 `l2_stage3` 默认、`-O0`、`-O1` 对比行且 `Pi` 为 `3.141592653590 (OK)`。

## 3. 文件白名单

- `.ai/task-cards/TC-0308-cm17-l2-opt-level-o0-o1.md`
- `compiler/src/codegen_x64.mtm`
- `compiler/src/main.mtm`
- `benchmarks/pi/run.py`
- `tests/compiler_pkg/test.py`
- `docs/plan/compiler-maturity-plan.md`
- `.ai/sessions/SESSION-20261231-19.md`（收口交接）

## 4. 验收标准

- [x] `compiler/src/main.mtm` 支持 `-O0` 与 `-O1`（默认 `-O0`），非法 `-O*` 输出 `error: unknown optimization level '<arg>' (supported: -O0, -O1)` 并返回非 0。
- [x] `compiler/src/codegen_x64.mtm` 暴露 `set_opt_level(level: i32)` 供后续 `CM-18`/`CM-19` 消费。
- [x] `benchmarks/pi/run.py` 在 `bootstrap/l2_stage3` 存在时纳入 `-O0` / `-O1` 对比行。
- [x] `tests/compiler_pkg/test.py` 覆盖 `-O0`、`-O1`、`-O2`、`-O` 与 `--help`。
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（`VERIFY OK`，`200.35s`：C11 release `1136/1136`、L2 `876/876`、13 模块固定点 `19EA758BD488F3F1509C942576A3A8E303ACC87B6DFC5F167D0CEE71E1429344`）。
- [x] `python benchmarks/pi/run.py --runs 3 --warmup 1` 退出码 `0`（`l2_stage3` 默认 `1392.79ms` / `-O0` `1403.71ms` / `-O1` `1396.57ms`，均 `3.141592653590 (OK)`）。
