---
id: TC-0333
title: CM-09：修复 SSA 双发射中 IR_STRUCT_COPY 字节尺寸写死 0（BUG-156）与 match 绑定无负载枚举误绑栈地址（BUG-157）
level: L2
status: Done
created: 2026-12-31T21:55:00+08:00
adr: ADR-0029
---

# TC-0333 — CM-09：修复 `-O1` 差分验证捕获的两处 SSA 双发射缺陷

## 1. 背景与现象

`CM-07` 收官（`TC-0329`～`TC-0332`）后，对全仓可运行单文件用例（405 扫描 / 299 可运行）执行 `-O0` vs `-O1` 差分验证，实测 **292 passed / 7 failed / 106 skipped**：
1. `memory/test_core_option.mtm`：`-O0` 输出 `42\n-1\n5000000000\n-99\n3065\n-7\n430\n-123\n`（rc=0），`-O1` 输出 `0\n0\n0\n0\n` 并 AV 崩溃（rc=3221225477）。
2. `std_sys/sys_bad_utf8.mtm`、`sys_env.mtm`、`sys_errno.mtm`、`sys_meta.mtm`、`sys_proc_args.mtm`、`sys_timeout.mtm`：`-O1` 中 `to_number(e)` 返回 `1441308` 等栈地址而非枚举判别值（如 `6`/`5`/`1`）。

## 2. 根因

1. **BUG-156（`src/ir/irgen.c:6549`、`src/ir/irgen.c:6747`）**：两处 `ssa_block_add_instr(..., IR_STRUCT_COPY, ...)` 将字节尺寸 `imm` 硬编码为 `0`（而非 `sz`），导致 SSA 降级后发射 0 字节拷贝，带负载枚举与结构体局部/字段赋值丢失数据。
2. **BUG-157（`src/ir/irgen.c:6326-6329`）**：`lower_match_expr` 中对 `match_type_is_aggregate(pt)` 的无负载（tagless）枚举绑定（如 `SysError`）发射 `IR_STRUCT_COPY` 后调用 `ssa_env_set(cx, hname, ssa_laddr)`，把隐藏槽栈地址绑定为该标识符的 SSA 值；随后 `to_number(e)` 通过 `lower_ident` 取到栈地址而非判别位整数。

## 3. 五要素设计方案

1. **改动点与文件白名单**：
   - `src/ir/irgen.c`：
     - `L6550`（带负载枚举拷贝初始化）与 `L6748`（结构体字段赋值拷贝）：将 `imm` 参数由 `0` 改为 `sz`。
     - `L6329`（`lower_match_expr` 绑定）：保留 `IR_STRUCT_COPY` 填充本地槽，仅在 `payload_type_is_block(pt, ps)` 时绑定 `ssa_laddr`；对无负载枚举（`!payload_type_is_block(pt, ps)`）额外发射 `IR_LOAD_IND` 读取判别位整数并调用 `ssa_env_set(cx, hname, ssa_tag_val)`。
   - `tests/ir_ssa/test.py`：新增 `ir_ssa/test_opt_o1_core_option` 与 `ir_ssa/test_opt_o1_match_unit_enum` 两条 `-O1` 回归用例。
   - `.ai/bug-log.md`：登记并关闭 `BUG-156`、`BUG-157`。
2. **技术取向**：
   - 最小根因修复，不改变线性 IR、不新增 IR 指令或运行时 helper。
3. **兼容性与影响面**：
   - 仅影响 C11 前端 SSA 双发射路径（`-O1` / `--ssa-codegen` / `--ssa-regalloc-codegen`）；默认 `-O0` 零行为变化。
4. **被否决方案及理由**：
   - **否决在 `lower_match_expr` 里对无负载枚举去掉 `IR_STRUCT_COPY`**：若后续代码对绑定取地址，`IR_STRUCT_COPY` 可保证本地槽内容完整；同时补发射 `IR_LOAD_IND` 给 SSA 环境即可让 `to_number` 与取地址两条路径都正确。
5. **验证方式与期望值来源**：
   - `tests/ir_ssa/test.py` 新增两条 `-O1` 回归断言；
   - 重跑 299 条 `-O0` vs `-O1` 差分脚本，期望 `failed=0`；
   - `python tools/format.py --check src/ir/irgen.c` 与 `python tools/verify.py` 复验。

## 4. 验收标准

- [x] `memory/test_core_option.mtm` 在 `-O1` 下退出码 `0` 且输出与 `-O0` 完全一致。
- [x] 6 条 `std_sys/*` 在 `-O1` 下输出与 `-O0` 完全一致。
- [x] 全量 `-O0` vs `-O1` 差分脚本 `failed=0`（299/299）。
- [x] `tests/ir_ssa/test.py` 新增回归用例通过，C11 格式化检查与门禁通过。
