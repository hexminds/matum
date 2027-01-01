---
title: CM-09 S3：为 --manifest 多模块编译路径接线 -O0/-O1 与 SSA 开关
task_id: TC-0300
status: Done
level: L2
created: 2026-12-31T10:15:00+08:00
whitelist:
  - src/main.c
  - src/ir/ssa.c
  - tests/ir_ssa/test.py
  - .ai/task-cards/TC-0300-cm09-s3-manifest-opt-level.md
---

# TC-0300 — CM-09 S3：为 `--manifest` 多模块编译路径接线 `-O0`/`-O1` 与 SSA 开关

## 1. 背景与目标

`TC-0298` 落地 `-O0` / `-O1` 后，`src/main.c` 仅在单文件编译路径（第 1839–1844 行）应用了 `opt_level >= 1` → `codegen_set_ssa_codegen(1)` + `codegen_set_ssa_regalloc_codegen(1)`。
`--manifest` 多模块编译路径（第 1697–1703 行）未调用这两个 setter，导致 `matumc -O1 --manifest ...`（包括 `multimod` 与 `compiler/matum.toml` L2 12 模块自举编译器）实际上仍按 `-O0` 编译（实测 `stage1_o0.exe` 与 `stage1_o1.exe` SHA-256 完全相同）。

本卡将 `-O1`（及显式 `--ssa-codegen` / `--ssa-regalloc-codegen`）接入 `--manifest` 多模块编译路径，并实测 `multimod/pkg_ok` 与 `compiler/matum.toml`。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `src/main.c`：`--manifest` 循环内调用 `codegen_generate` 前后设置/复位 `codegen_set_ssa_codegen` 与 `codegen_set_ssa_regalloc_codegen`（由 `ssa_codegen || opt_level >= 1`、`ssa_regalloc_codegen || opt_level >= 1` 驱动）。
   - `tests/ir_ssa/test.py`：新增 `--manifest -O1` 编译运行与 `-O0`/`-O1` 产物差异回归用例。
2. **技术取向**：复用单文件路径相同的 `codegen_set_ssa_codegen` / `codegen_set_ssa_regalloc_codegen` 开关，并在每单元调用后复位，不改变默认 `-O0` 行为，不引入额外全局状态。
3. **兼容性与影响面**：仅影响显式传递 `-O1` / `--ssa-codegen` / `--ssa-regalloc-codegen` 的 `--manifest` 多模块构建；默认 `-O0` 行为逐字节不变。
4. **被否决方案及理由**：
   - 否决「仅在 `codegen.c` 内部用全局 `opt_level` 默认值」：`main.c` 负责 CLI 入口聚合，保持 `codegen.c` 的显式 setter 模式与既有 20 处 `codegen_set_*` 一致。
5. **验证方式与期望值来源**：
   - `python tools/build.py` 构建通过；
   - `matumc -O1 --manifest tests/multimod/pkg_ok/matum.toml` 输出 `42`，且 `-O0`/`-O1` 生成汇编存在预期差异（证明 `-O1` 真实生效）；
   - `matumc -O1 --manifest compiler/matum.toml` 实测编译与运行验证；
   - `python tools/verify.py` 退出码 `0`。

## 3. 实测结果（2026-12-31）

- **`multimod/pkg_ok`**：
  - `-O0` 与 `-O1` 均编译链接成功并运行输出 `42`；
  - `app.asm`：`854,970` B → `410,375` B（-52%）；`core_mod.asm`：`2,412` B → `2,290` B。
- **跨模块 `LK005` 修复（`src/ir/ssa.c`）**：
  - 首次用 `-O1` 编译 `compiler/matum.toml` 时暴露 `tatum-link: error[LK005]: undefined symbol 'tokens__buf_eq_lit'`；
  - 根因：`ssa_lower_to_ir_with_meta` 仅在 `meta->funcs` 定义表中查找被调函数元信息，未命中的跨模块外部调用丢失了 `sym_is_user`/`sym_plain_extern`/`sym_export_name`/`call_abi`；
  - 新增 `ssa_apply_call_meta` 助手回查调用者原始 `IrFunc->code` 后，`stage1_o1.exe` 12 模块编译链接全部通过。
- **遗留问题（已留作后续任务）**：
  - `stage1_o1.exe` 体积膨胀（`2.88 MB` → `3.87 MB`），编译耗时从 `25.65s` 升至约 `129–160s`；
  - `stage1_o1.exe --help` 正常（`rc=0`），但 `stage1_o1.exe --tokens hello_ok.mtm` 在 5s 内超时（疑似 `driver`/`lexer`/`tokens` 中某函数在 `-O1` 下误编）。
- **`python tools/verify.py`**：`VERIFY OK`（60 suites | 1129/1129 passed | 0 failed，`Total time: 113.65s`）。
