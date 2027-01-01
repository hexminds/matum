---
card_id: TC-0242
title: NP-11 / ADR-0029 S1b：补齐 SsaValue 元数据与无损 Lowering 值还原
level: L3
status: Done
created: 2026-12-30T01:32:00+08:00
owner: funnyddq
adr: ADR-0029
---

# TC-0242 — NP-11 / ADR-0029 S1b：补齐 `SsaValue` 元数据与无损 Lowering 值还原

## 1. 目标与背景

承接 `TC-0241`（S1 校验器与基础 Lowering），本卡继续推进 `NP-11`（Block-Argument SSA）：

当前 `SsaValue` 仅保存 `{ id, type, name }`，字面量（整数/浮点/字符串/`null`/短路 `1`/`0`）全部丢失 `IrVarKind`、`imm`、`imm_hi`、`lit_index`，导致 `ssa_lower_to_ir()` 无法无损还原操作数种类（所有值均退化为 `IRV_TEMP`）。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**
   - `src/ir/ssa.h` / `src/ir/ssa.c`：
     - `SsaValue` 新增元数据字段：`kind`（`IrVarKind`）、`imm`、`imm_hi`、`lit_index`、`is_array`、`is_param`、`is_string`；
     - 新增构造器：`ssa_value_imm()`、`ssa_value_str()`、`ssa_value_float()`；
     - 更新 `ssa_value_new()` 默认将 `kind` 置为 `IRV_TEMP`；
     - 更新 `ssa_val_to_ir()` 按 `v.kind` 无损还原 `IRV_IMM`/`IRV_STR`/`IRV_FLOAT`/`IRV_GLOBAL`/`IRV_LOCAL`/`IRV_FUNC`/`IRV_TEMP`（含 `imm`/`imm_hi`/`lit_index`/`is_*`）。
   - `src/ir/irgen.c`：将整数字面量、枚举变体 tag、`null`、字符串字面量、浮点字面量、短路 `1`/`0` 及默认零值初始化改用新构造器发射（保持 `--ssa` 打印文本逐字节不变）。
   - `src/codegen.c`：`codegen_dump_ssa()` 在校验通过后额外执行一次 `ssa_lower_to_ir()` + `ir_free_program()` 无损降级烟雾校验（不改变 stdout，若返回 NULL 置错）。
   - `.ai/task-cards/TC-0242-*.md`、`.ai/sessions/`、`.ai/STATUS.md`。

2. **技术取向**
   - 保持 `--ssa` 打印格式零变更，确保既有 15 条 `tests/ir_ssa` 文本断言全部原样兼容；
   - `SsaValue` 元数据与 `IrOperand` 同构，消除后续 `S2`（常量折叠）重新解析字符串字面量的成本（常量折叠可直接读 `v.kind == IRV_IMM` 与 `v.imm`！）。

3. **兼容性与影响面**
   - 默认编译路径零变化、零性能影响；
   - 不改 `compiler/src/`（L2 暂不实现 `--ssa`），固定点不受影响；
   - `I-02` 完全合规（无寄存器名、汇编助记符、平台宏）。

4. **被否决方案及理由**
   - **否决**：在 `S2` 常量折叠时从 `v.name` 字符串反解析整数/浮点字面量。
     - **理由**：脆弱、重复解析、且无法区分 `IRV_IMM` 与名为数字的展示名；直接携带 `kind` + `imm` 才是一次性语义解析（`I-03`）。

5. **验证方式与期望值来源**
   - `python tools/build.py -c release && python tools/test.py -c ir_ssa` → 15/15 PASS（全部经过 `ssa_validate_program` + `ssa_lower_to_ir` round-trip）；
   - `python tools/gen_ai_index.py && python tools/verify.py --gates-only` → `VERIFY OK（gates-only）`。

## 3. 验收标准

- [x] `SsaValue` 携带完整 `IrVarKind`/`imm`/`imm_hi`/`lit_index`/`is_*` 元数据；
- [x] `ssa_value_imm()`、`ssa_value_str()`、`ssa_value_float()` 已实现并接入 `irgen.c` 字面量发射；
- [x] `ssa_val_to_ir()` 无损还原全部 `IrVarKind`；
- [x] `tests/ir_ssa` 15/15 PASS（含 `ssa_validate_program` + `ssa_lower_to_ir` 校验）。

## 4. 变更记录

- 2026-12-30：建卡并完成五要素设计方案。
- 2026-12-30：完成实现与验证，`tests/ir_ssa` 15/15 PASS（`3.7s`）。
