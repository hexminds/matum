---
id: TC-0346
title: CM-14 S2：硬件打包位域读/写降级、符号扩展与双前端端到端验证（ADR-0076）
status: Done
level: L2
created: 2027-01-01T01:30:00+08:00
adr: ADR-0076
---

# TC-0346 — CM-14 S2：硬件打包位域读/写降级

## 1. 背景与目标

接续 `TC-0345`（CM-14 S1，已实现语法解析、LSB-first 布局校验、7 条诊断与取址禁止），按 `ADR-0076` §3 在双前端（C11 `src/` 与 L2 `compiler/src/`）完成打包位域的运行期读/写降级：

1. **位域读取（`s.field`）**：
   - 按结构体 `total_size`（1/2/4/8 字节）零扩展读取底层无符号整数 `raw`；
   - 计算 `bits = (raw >> off) & raw_mask`；
   - 无符号类型与 `bool` 直接返回 `bits`（零扩展 / `bool` 为 0 或 1）；
   - 有符号类型（`i8`/`i16`/`i32`/`i64`）从 `bit_width - 1` 位执行算术符号扩展：`shift = 64 - w; ((i64)(bits << shift)) >> shift`。
2. **位域写入（`s.field = v`）**：
   - 读取底层整数 `old`，清零目标位掩码 `~(raw_mask << off)`，写入 `((u64)v & raw_mask) << off`，按底层宽度（1/2/4/8 字节）写回。
3. **匿名填充字段 `_` 与确定性初始化（DI）**：
   - 双前端 DI 在为含 `_` 填充位的 bitfield 结构体建立 `field_mask` 时预先置位 `_` 字段，确保用户给所有具名字段赋值后即通过初始化检查。
   - 对未带显式初值的 bitfield 局部结构体声明，在 C11 侧对底层槽位清零（与 L2 栈槽清零对齐），保证 `_` 保留位确定性为 `0`（`I-08`）。
4. **注**：Matum 语法无 `Struct { ... }` 结构体字面量，故本次 S2 覆盖 `let s: T;` + `s.field = v;` 写入、RMW 覆写、`s.field` 读取、全局 bitfield 读写及 `mut ref(T)` 读写。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**：
   - C11：`src/ir/irgen.c`
     - `lower_field_access`：识别 `obj_def && obj_def->is_bitfield`，按底层宽度 `IR_LOAD_IND` + 位移/掩码/可选符号扩展降级（SSA 路径标 `incomplete = 1` 回退旧路径，保证 `-O1` 与 `-O0` 语义一致）。
     - `lower_field_assign`：识别 `obj_def && obj_def->is_bitfield`，按底层宽度 RMW（`IR_LOAD_IND` → `IR_AND`/`IR_OR`/`IR_SHL` → `IR_STORE_IND`）降级（SSA 路径标 `incomplete = 1`）。
     - `di_push`：为 `sd->is_bitfield` 的 `"_"` 填充字段预设 `field_mask` 位。
     - `lower_var_decl`（无初值）：对 bitfield 结构体清零底层槽位。
   - L2：`compiler/src/codegen_x64.mtm`、`compiler/src/sema_mem.mtm`
     - `codegen_x64.mtm`：新增 `emit_bitfield_read` / `emit_bitfield_write` 助手并在 `AST_FIELD()` 读与 `AST_ASSIGN()` 写中分派。
     - `sema_mem.mtm`：`di_push_m` 中为 bitfield 结构体的 `"_"` 字段预设 `fmask` 位。
   - 测试：`tests/layout/bitfield_rw_ok.mtm`、`tests/layout/test.py`
   - 文档：`.ai/sessions/SESSION-20270101-06.md`（收口时）
2. **技术取向**：
   - 纯前端 / IR 生成期使用普通整数移位、掩码与按底层字节宽度的 load/store，**不引入新 IR 指令或平台方言**（符合 `I-01`、`I-02`、`I-08`）。
   - 64 位位宽特例：`w == 64` 时 `raw_mask = ~0ULL`（避免 `1ULL << 64` 未定义行为）。
   - `shift = 64 - w` 符号扩展直接使用带符号 `IR_SHR`（C11 后端为 `sar`） / L2 `sar rax, cl`，避免分支。
   - C11 SSA 路径暂标 `cx->ssa_func->incomplete = 1`（与 `str.len` 一致），确保默认 `-O1` 下 100% 正确。
3. **兼容性与影响面**：
   - 普通结构体与非位域 `#[packed]` 结构体完全不受影响（`is_bitfield == 0` 走原路径）。
   - 不改动 IR 契约、后端、CLI 或不变量 `I-01`～`I-12`。
4. **被否决方案及理由**：
   - 新增 `IR_BITFIELD_LOAD` / `IR_BITFIELD_STORE` 专用 IR 指令：违反最小改动与 ADR-0076 §3「pure shift/mask lowering」决策，会增加 C11 多个后端与 SSA 通道的复杂度。
   - 在 S2 顺便发明结构体字面量语法 `PageEntry { ... }`：超出 `ADR-0076` 与 `TC-0346` 范围，属于新语言语法设计，应另立 ADR。
5. **验证方式与期望值来源**：
   - 新增 `tests/layout/bitfield_rw_ok.mtm`（`run` 用例），覆盖 8/16/32/64 位底宽、`bool`、无符号、有符号负数符号扩展（`-3`、`-8`、`7`）、`_` 填充忽略、64 位 `pfn` 高位值、`no_exec` bit 63、RMW 不干扰相邻字段、全局结构体与 `mut ref` 读写。
   - 分别跑 C11 与 L2 `layout` 套件，收口跑 `python tools/verify.py --bootstrap`。

## 3. 验收标准

- [x] `tests/layout/bitfield_rw_ok.mtm` 在 C11（`-O1` 默认）与 L2（`l2_stage3.exe`）下均编译运行通过并逐行匹配预期输出。
- [x] `tests/layout/` 全量通过（C11 `40/40 PASS`，L2 `40/40 PASS`）。
- [x] `python tools/verify.py --bootstrap` 已执行：7 项文档与格式门禁全 `[PASS]`、C11 release 构建通过、L2 28 模块固定点一致（`SHA256: 394BBC352339E293ED56F44786B5DF88F4FA475A48C2BFF283D30117B9FEA51B`）、`layout 40/40`、`compiler_pkg 43/43`；全量 `59/60` 套件通过（`1157/1164 passed | 7 failed`，唯一失败为既有 MSYS2 环境限制 `git 1/8`）。
