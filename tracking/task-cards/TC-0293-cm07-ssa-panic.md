---
id: TC-0293
title: CM-07：补齐 lower_panic 的 SSA 双发射（panic_default / trap）
level: L2
status: Done
created: 2026-12-31T08:58:00+08:00
adr: ADR-0029
---

# TC-0293 — CM-07：补齐 `lower_panic` 的 SSA 双发射

## 1. 目标与边界

按 [docs/plan/compiler-maturity-plan.md](../../docs/plan/compiler-maturity-plan.md) §1 **CM-07**（剩余 11 处 `incomplete = 1`），本卡处理 `lower_panic`（原 `L4348`）：
- 将 `IRI_PANIC_DEFAULT`（`panic_default`）与 `IRI_TRAP`（`trap`）双发射到 `cx->ssa_cur`（`src/ir/ssa.c` 的 `ssa_intrinsic_id_from_name` 已原生支持这两个名字）。
- 仅在 `ssa_msg` 无效（或有自定义 `#[panic_handler]` 且 `lower_call` 自身置位）时保留 `incomplete = 1` 防御兜底。
- 不改动 `emit_bounds_panic`、`enum`、`?`、`match`、`sret` 或 L2 前端。

## 2. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：`lower_panic` 对 `IRI_PANIC_DEFAULT` 与 `IRI_TRAP` 双发射 `IR_INTRINSIC` 至 SSA，并同步 `cx->ssa_last = ssa_invalid()`。
   - `tests/ir_ssa/test_ssa_panic.mtm` & `tests/ir_ssa/test.py`：新增 `ir_ssa/test_ssa_panic`（`ssa_expect`）校验 `--ssa` 输出包含 `panic_default` 与 `trap`，并继续复用已有 `ir_ssa/test_ssa_codegen_panic_default` 做 `--ssa-codegen` 端到端校验（退出码 `101`，stdout `"before\n"`）。
   - `docs/plan/compiler-maturity-plan.md`：收口时同步进展并 `+0.1` 升版。
2. **技术取向**：
   - 零新增 IR 指令或运行时 helper，完全复用 `IR_INTRINSIC` + `ssa_intrinsic_id_from_name` 现有映射。
3. **兼容性与影响面**：
   - 仅影响 C11 前端的 SSA 双发射路径；
   - 不影响默认线性 IR 代码生成、不改动 `src/backend/` 或 L2 自举前端。
4. **被否决方案及理由**：
   - **否决同时在本卡处理 `emit_enum_variant_construct` / `match` / `?`**：保持每卡单主题、小步快跑，回归定位成本最低。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test_ssa_panic.mtm`：`--ssa` 输出包含 `@main`、`panic_default`、`trap`。
   - `ir_ssa/test_ssa_codegen_panic_default`：`--ssa-codegen` 端到端运行退出码 `101`、stdout `"before\n"`。
   - `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 退出码 `0`。

## 3. 验收标准

- [x] `lower_panic` 已对 `IRI_PANIC_DEFAULT` 与 `IRI_TRAP` 双发射 SSA，不再无条件置 `incomplete = 1`。
- [x] `tests/ir_ssa/test_ssa_panic.mtm` 通过 `ssa_expect`，`ir_ssa/test_ssa_codegen_panic_default` 通过 `--ssa-codegen` 端到端校验（`ir_ssa` 55/55）。
- [x] `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 退出码 `0`（60 suites | 1122/1122 passed | 0 failed，`Total time: 165.34s`）。
